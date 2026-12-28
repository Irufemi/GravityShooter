#include "Resource/Model/VoxelSerializer.h"
#include "Core/Utility/StringUtility.h"

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <type_traits>

namespace Irufemi {

static_assert(std::is_trivially_copyable_v<Voxel>, "Voxel must be trivially copyable for binary cache I/O");

bool VoxelSerializer::Serialize(const std::string& filepath, const VoxelizedModel& model,
                                uint64_t sourceLastWriteTime) {
    try {
        // 出力先ディレクトリを必要に応じて作成する
        std::filesystem::path targetPath(filepath);
        if (targetPath.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(targetPath.parent_path(), ec);
        }

        // 並列書き込み・強制終了による破損を防ぐため、スレッドID付き一時ファイルへ書き出してから置換する
        const std::string tmpPathStr = filepath + ".tmp." + std::to_string(::GetCurrentThreadId());

        std::ofstream ofs(tmpPathStr, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open()) {
            return false;
        }

        // ヘッダ情報とボクセル配列を一括でバイナリ書き出しする
        Header header{};
        header.magic = kMagicNumber;
        header.version = kVersion;
        header.sourceLastWriteTime = sourceLastWriteTime;
        header.resolution = model.resolution;
        header.aabbMin = model.aabbMin;
        header.aabbMax = model.aabbMax;
        header.voxelCount = static_cast<uint32_t>(model.voxels.size());

        ofs.write(reinterpret_cast<const char*>(&header), sizeof(Header));
        if (!model.voxels.empty()) {
            ofs.write(reinterpret_cast<const char*>(model.voxels.data()),
                      static_cast<std::streamsize>(model.voxels.size() * sizeof(Voxel)));
        }
        ofs.flush();
        const bool writeOk = ofs.good();
        ofs.close();

        if (!writeOk) {
            std::error_code ec;
            std::filesystem::remove(tmpPathStr, ec);
            return false;
        }

        // 書き込み成功後に一時ファイルを本来のキャッシュパスへアトミックに置換する
        const std::wstring tmpW = ConvertString(tmpPathStr);
        const std::wstring dstW = ConvertString(filepath);
        if (!::MoveFileExW(tmpW.c_str(), dstW.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            std::error_code ec;
            std::filesystem::remove(tmpPathStr, ec);
            return false;
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool VoxelSerializer::Deserialize(const std::string& filepath, const Vector3Int& expectedResolution,
                                  uint64_t expectedSourceLwt, VoxelizedModel& outModel) {
    try {
        std::ifstream ifs(filepath, std::ios::binary);
        if (!ifs.is_open()) {
            return false;
        }

        // ヘッダを読み込み、マジック番号・バージョン・解像度・元ファイル更新日時の一致を検証する
        Header header{};
        ifs.read(reinterpret_cast<char*>(&header), sizeof(Header));
        if (!ifs.good()) {
            return false;
        }

        if (header.magic != kMagicNumber || header.version != kVersion) {
            return false;
        }
        if (header.resolution.x != expectedResolution.x || header.resolution.y != expectedResolution.y ||
            header.resolution.z != expectedResolution.z) {
            return false;
        }
        if (expectedSourceLwt != 0 && header.sourceLastWriteTime != expectedSourceLwt) {
            return false;
        }
        // 異常値ガード（破損ファイルからの巨大メモリ確保防止）
        constexpr uint32_t kMaxReasonableVoxels = 10'000'000;
        if (header.voxelCount > kMaxReasonableVoxels) {
            return false;
        }

        // 検証済みヘッダからモデルメタデータとボクセル配列を復元する
        outModel.resolution = header.resolution;
        outModel.aabbMin = header.aabbMin;
        outModel.aabbMax = header.aabbMax;
        outModel.voxels.resize(header.voxelCount);

        if (header.voxelCount > 0) {
            ifs.read(reinterpret_cast<char*>(outModel.voxels.data()),
                     static_cast<std::streamsize>(static_cast<size_t>(header.voxelCount) * sizeof(Voxel)));
            if (!ifs.good()) {
                outModel.voxels.clear();
                return false;
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace Irufemi
