#include "Resource/AssetCooker.h"
#include "Core/Utility/Log.h"

#if IRUFEMI_WITH_ASSET_COOKER
#include "Core/Utility/StringUtility.h"
#include "Resource/Texture/TextureUtility.h"
#include "../../../externals/DirectXTex/DirectXTex.h"

#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <iostream>
#include <vector>

namespace Irufemi {

namespace {

bool IsCookableImageExt(const std::string& ext) {
    static const char* kExts[] = {".png", ".jpg", ".jpeg", ".bmp", ".tga"};
    for (const char* e : kExts) {
        if (_stricmp(ext.c_str(), e) == 0) {
            return true;
        }
    }
    return false;
}

bool ShouldTreatAsSRGB(const std::string& filePath) {
    std::string lower = filePath;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (lower.find("_n") != std::string::npos || lower.find("normal") != std::string::npos ||
        lower.find("_ao") != std::string::npos || lower.find("_m") != std::string::npos ||
        lower.find("metallic") != std::string::npos || lower.find("_r") != std::string::npos ||
        lower.find("roughness") != std::string::npos) {
        return false;
    }
    return true;
}

} // namespace

AssetCookStats AssetCooker::CookTextures(const std::string& rootFolder, bool forceRecook) {
    using namespace DirectX;

    AssetCookStats stats{};
    const auto tStart = std::chrono::steady_clock::now();

    // WIC 利用のため COM を初期化（既に初期化済みでも RPC_E_CHANGED_MODE は許容）
    const HRESULT comHr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldUninitCom = SUCCEEDED(comHr);

    std::error_code ec;
    if (!std::filesystem::exists(rootFolder, ec) || ec) {
        Log::OutPutLog(std::cerr, "[AssetCooker] Folder not found: " + rootFolder + "\n");
        if (shouldUninitCom) {
            ::CoUninitialize();
        }
        return stats;
    }

    std::vector<std::string> targets;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(rootFolder, ec)) {
        if (ec || !entry.is_regular_file()) {
            continue;
        }
        const std::string ext = entry.path().extension().string();
        if (IsCookableImageExt(ext)) {
            targets.push_back(entry.path().generic_string());
        }
    }

    stats.totalScanned = static_cast<uint32_t>(targets.size());
    Log::OutPutLog(std::cout, std::format("[AssetCooker] Start cooking {} textures under '{}' (force={})\n",
                                          stats.totalScanned, rootFolder, forceRecook ? "true" : "false"));

    for (const std::string& srcPath : targets) {
        const std::string cachePath = StringUtility::GetCacheFilePath(srcPath, "texture", ".mip.dds");
        if (cachePath.empty() || cachePath == srcPath) {
            ++stats.skipped;
            continue;
        }

        // 鮮度チェック（forceRecook=false の場合、既存キャッシュが新しくかつ BC7 対象なら BC7 済みの場合のみスキップ）
        if (!forceRecook && std::filesystem::exists(cachePath, ec) && !ec) {
            std::error_code ec1, ec2;
            const auto srcTime = std::filesystem::last_write_time(srcPath, ec1);
            const auto cacheTime = std::filesystem::last_write_time(cachePath, ec2);
            if (!ec1 && !ec2 && cacheTime >= srcTime) {
                TexMetadata existingMeta{};
                const std::wstring cachePathW = ConvertString(cachePath);
                if (SUCCEEDED(GetMetadataFromDDSFile(cachePathW.c_str(), DDS_FLAGS_NONE, existingMeta))) {
                    const bool isBc7Eligible = (existingMeta.width >= 512 && existingMeta.height >= 512 &&
                                                (existingMeta.width % 4 == 0) && (existingMeta.height % 4 == 0));
                    if (!isBc7Eligible || IsCompressed(existingMeta.format)) {
                        ++stats.skipped;
                        continue;
                    }
                }
            }
        }

        const bool isSRGB = ShouldTreatAsSRGB(srcPath);
        const std::wstring srcPathW = ConvertString(srcPath);
        const auto fileType = TextureUtility::GetTextureFileType(srcPathW);

        ScratchImage srcImage{};
        HRESULT hr = E_FAIL;
        if (fileType == TextureUtility::TextureFileType::TGA) {
            hr = LoadFromTGAFile(srcPathW.c_str(), TGA_FLAGS_NONE, nullptr, srcImage);
            if (SUCCEEDED(hr) && isSRGB) {
                const auto& meta = srcImage.GetMetadata();
                if (FormatDataType(meta.format) != FORMAT_TYPE_FLOAT) {
                    srcImage.OverrideFormat(MakeSRGB(meta.format));
                }
            }
        } else {
            const WIC_FLAGS wicFlags = isSRGB ? WIC_FLAGS_FORCE_SRGB : WIC_FLAGS_NONE;
            hr = LoadFromWICFile(srcPathW.c_str(), wicFlags, nullptr, srcImage);
        }

        if (FAILED(hr) || srcImage.GetImageCount() == 0) {
            Log::OutPutLog(std::cerr, "[AssetCooker] Failed to load source image: " + srcPath + "\n");
            ++stats.failed;
            continue;
        }

        // ミップチェーン生成（2 のべき乗のみ高速 BOX フィルタ、それ以外は DEFAULT）
        ScratchImage mipChain{};
        const auto& srcMeta = srcImage.GetMetadata();
        const bool isPow2 = (srcMeta.width > 0 && (srcMeta.width & (srcMeta.width - 1)) == 0) &&
                            (srcMeta.height > 0 && (srcMeta.height & (srcMeta.height - 1)) == 0);
        const TEX_FILTER_FLAGS baseFilter = isPow2 ? TEX_FILTER_BOX : TEX_FILTER_DEFAULT;
        const TEX_FILTER_FLAGS filter = isSRGB ? (baseFilter | TEX_FILTER_SRGB) : baseFilter;
        hr = GenerateMipMaps(srcImage.GetImages(), srcImage.GetImageCount(), srcMeta, filter, 0, mipChain);
        if (FAILED(hr)) {
            mipChain = std::move(srcImage);
        }

        // 512px 以上かつ 4 の倍数のテクスチャは BC7 圧縮（CPU マルチスレッド並列圧縮）で VRAM 1/4 化
        // 元画像の色空間（IsSRGB）と完全一致する BC7 フォーマットを選択する
        const auto& mipMeta = mipChain.GetMetadata();
        const bool canCompressBC7 = (mipMeta.width >= 512 && mipMeta.height >= 512 && (mipMeta.width % 4 == 0) &&
                                     (mipMeta.height % 4 == 0) && !IsCompressed(mipMeta.format));

        ScratchImage finalImage{};
        bool compressedToBC7 = false;
        if (canCompressBC7) {
            const DXGI_FORMAT targetFmt =
                DirectX::IsSRGB(mipMeta.format) ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM;
            const TEX_COMPRESS_FLAGS compFlags =
                static_cast<TEX_COMPRESS_FLAGS>(TEX_COMPRESS_BC7_QUICK | TEX_COMPRESS_PARALLEL);
            hr = Compress(mipChain.GetImages(), mipChain.GetImageCount(), mipMeta, targetFmt, compFlags,
                          TEX_THRESHOLD_DEFAULT, finalImage);
            if (SUCCEEDED(hr)) {
                compressedToBC7 = true;
            } else {
                finalImage = std::move(mipChain);
            }
        } else {
            finalImage = std::move(mipChain);
        }

        // アトミック書き込み（.tmp.<tid> -> MoveFileExW）
        // DDS_FLAGS_FORCE_DX10_EXT により DXGI_FORMAT（UNORM / SRGB）を欠落なく保持する
        std::filesystem::path cacheFsPath(cachePath);
        if (cacheFsPath.has_parent_path()) {
            std::filesystem::create_directories(cacheFsPath.parent_path(), ec);
        }
        const std::string tmpPath = cachePath + ".tmp." + std::to_string(::GetCurrentThreadId());
        const std::wstring tmpPathW = ConvertString(tmpPath);
        const std::wstring dstPathW = ConvertString(cachePath);

        hr = SaveToDDSFile(finalImage.GetImages(), finalImage.GetImageCount(), finalImage.GetMetadata(),
                           DDS_FLAGS_FORCE_DX10_EXT, tmpPathW.c_str());
        if (SUCCEEDED(hr) && ::MoveFileExW(tmpPathW.c_str(), dstPathW.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            if (compressedToBC7) {
                ++stats.cookedBC7;
            } else {
                ++stats.cookedRaw;
            }
            Log::OutPutLog(std::cout, std::format("[AssetCooker] Cooked ({}) : {} -> {}\n",
                                                  compressedToBC7 ? "BC7" : "RawMip", srcPath, cachePath));
        } else {
            std::filesystem::remove(tmpPath, ec);
            Log::OutPutLog(std::cerr, "[AssetCooker] Failed to save DDS cache: " + cachePath + "\n");
            ++stats.failed;
        }
    }

    stats.elapsedSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count();
    Log::OutPutLog(std::cout,
                   std::format("[AssetCooker] Completed in {:.2f}s (BC7: {}, RawMip: {}, Skipped: {}, Failed: {})\n",
                               stats.elapsedSec, stats.cookedBC7, stats.cookedRaw, stats.skipped, stats.failed));

    if (shouldUninitCom) {
        ::CoUninitialize();
    }
    return stats;
}

} // namespace Irufemi
#else
#include <iostream>

namespace Irufemi {

AssetCookStats AssetCooker::CookTextures(const std::string& /*rootFolder*/, bool /*forceRecook*/) {
    Log::OutPutLog(std::cerr,
                   "[AssetCooker] Asset cooking is disabled in Release (Shipping) builds. "
                   "Use Editor or Development configuration to cook assets.\n");
    return AssetCookStats{};
}

} // namespace Irufemi
#endif
