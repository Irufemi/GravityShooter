#include "Core/Profiler/CpuProfiler.h"
#include "Core/Utility/ErrorUtility.h"
#include <cstdint>
#include "Renderer/Pipeline/PSOManager.h"
#include <dxcapi.h>
#include <cstring>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>
#include "Core/System/ThreadPool.h"
#include "Core/System/TaskGroup.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/JsonUtility.h"
#include <iostream>

namespace Irufemi {

static const std::string kCacheDirectory = "generated/cache/pso/";

// 軽量ハッシュ(キャッシュキー用)
static uint64_t FNV1a(const void* p, size_t n, uint64_t h = 1469598103934665603ull) {
    const uint8_t* b = (const uint8_t*)p;
    while (n--) {
        h ^= *b++;
        h *= 1099511628211ull;
    }
    return h;
}

PSOManager::~PSOManager() {
    SaveManifest();
}

void PSOManager::Initialize(ID3D12Device* device, ID3D12RootSignature* rootSig,
                            const D3D12_INPUT_LAYOUT_DESC& inputLayout, DXGI_FORMAT rtvFormat, DXGI_FORMAT dsvFormat,
                            D3D12_PRIMITIVE_TOPOLOGY_TYPE topology) {
    device_ = device;
    rootSig_ = rootSig;
    // ディープコピー: 要素配列を所有し、inputLayout_ には自前のポインタを設定
    inputElements_.assign(inputLayout.pInputElementDescs, inputLayout.pInputElementDescs + inputLayout.NumElements);

    // SemanticName の文字列実体もコピーして保持する必要がある
    semanticNames_.clear();
    semanticNames_.reserve(inputElements_.size());
    for (auto& elem : inputElements_) {
        // C文字列をコピーして保持
        semanticNames_.push_back(std::string(elem.SemanticName));
        // コピーした文字列のポインタをおきかえる
        elem.SemanticName = semanticNames_.back().c_str();
    }

    inputLayout_.pInputElementDescs = inputElements_.data();
    inputLayout_.NumElements = static_cast<UINT>(inputElements_.size());
    rtvFormat_ = rtvFormat; // 既存の RTV 形式
    dsvFormat_ = dsvFormat; // 既存の DSV 形式
    topology_ = topology;   // 三角形トポロジ固定(既存)

    shaderRegistry_.clear();
    cache_.clear();
    cacheKeysByName_.clear();
}

namespace {
constexpr uint32_t MakeFourCC(char a, char b, char c, char d) {
    return static_cast<uint32_t>(static_cast<uint8_t>(a)) | (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 8) |
           (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 16) |
           (static_cast<uint32_t>(static_cast<uint8_t>(d)) << 24);
}

/**
 * @brief DXIL / DXBC バイナリコンテナの Input Signature チャンク (ISG1 / ISGN) を直接解析し、
 *        通常の頂点バッファ入力（POSITION, TEXCOORD 等）が必要かを判定する。
 * @details dxcompiler.dll へ一切依存しない純粋 C++ パーサーのため、Debug / Release 共通で動作し、
 *          Release ビルドへ dxcompiler.dll 依存を持ち込まない。
 * @return 通常の頂点属性を要求する場合は true。SV_VertexID のみ等で頂点バッファ不要な場合は false
 */
bool CheckShaderNeedsInputLayout(IDxcBlob* vsBlob) {
    if (!vsBlob) {
        return false;
    }

    const auto* bytes = static_cast<const uint8_t*>(vsBlob->GetBufferPointer());
    const size_t size = vsBlob->GetBufferSize();

    // DxilContainerHeader (32 bytes): FourCC(4) + Hash(16) + Version(4) + TotalSize(4) + PartCount(4)
    constexpr size_t kContainerHeaderSize = 32;
    if (!bytes || size < kContainerHeaderSize) {
        return true;
    }

    auto readU32 = [bytes](size_t offset) -> uint32_t {
        uint32_t val = 0;
        std::memcpy(&val, bytes + offset, sizeof(uint32_t));
        return val;
    };

    if (readU32(0) != MakeFourCC('D', 'X', 'B', 'C')) {
        return true;
    }

    const uint32_t partCount = readU32(28);
    const size_t partOffsetTableEnd = kContainerHeaderSize + static_cast<size_t>(partCount) * sizeof(uint32_t);
    if (partOffsetTableEnd > size) {
        return true;
    }

    constexpr uint32_t kFourCC_ISG1 = MakeFourCC('I', 'S', 'G', '1');
    constexpr uint32_t kFourCC_ISGN = MakeFourCC('I', 'S', 'G', 'N');

    for (uint32_t p = 0; p < partCount; ++p) {
        const size_t partOffset = readU32(kContainerHeaderSize + static_cast<size_t>(p) * sizeof(uint32_t));
        if (partOffset + 8 > size) {
            continue;
        }

        const uint32_t partFourCC = readU32(partOffset);
        const uint32_t partSize = readU32(partOffset + 4);
        if (partFourCC != kFourCC_ISG1 && partFourCC != kFourCC_ISGN) {
            continue;
        }

        const size_t payloadStart = partOffset + 8;
        if (payloadStart + partSize > size || partSize < 8) {
            return true;
        }

        // DxilProgramSignature: ParamCount(4) + ParamOffset(4)
        const uint32_t paramCount = readU32(payloadStart);
        const uint32_t paramOffset = readU32(payloadStart + 4);

        // ISG1: DxilProgramSignatureElement (32 bytes, SystemValue @ +12)
        // ISGN: D3D11/DXBC SignatureElement (24 bytes, SystemValue @ +8)
        const size_t elemSize = (partFourCC == kFourCC_ISG1) ? 32 : 24;
        const size_t sysValFieldOffset = (partFourCC == kFourCC_ISG1) ? 12 : 8;
        const size_t elemArrayStart = payloadStart + paramOffset;

        if (elemArrayStart + static_cast<size_t>(paramCount) * elemSize > payloadStart + partSize) {
            return true;
        }

        for (uint32_t i = 0; i < paramCount; ++i) {
            const uint32_t systemValueType =
                readU32(elemArrayStart + static_cast<size_t>(i) * elemSize + sysValFieldOffset);
            // SystemValue == 0 (D3D_NAME_UNDEFINED) は POSITION / TEXCOORD 等の通常頂点入力
            if (systemValueType == 0) {
                return true;
            }
        }

        return false; // 頂点バッファ入力レイアウト不要（SV_VertexID のみ等）
    }

    return true;
}
} // namespace

void PSOManager::RegisterShader(const std::string& name, const PipelineStateDesc& desc) {
    std::unique_lock<std::shared_mutex> lock(psoMutex_);

    // 同じ名前のシェーダーが上書き登録された場合、関連するキャッシュを安全退避して削除する（ホットリロード対応）
    bool invalidated = false;
    auto it = cacheKeysByName_.find(name);
    if (it != cacheKeysByName_.end()) {
        for (const auto& key : it->second) {
            auto cit = cache_.find(key);
            if (cit != cache_.end()) {
                RetirePSO(std::move(cit->second));
                cache_.erase(cit);
                invalidated = true;
            }
        }
        cacheKeysByName_.erase(it);
    }

    PipelineStateDesc resolvedDesc = desc;
    // 一線級エンジン標準: シェーダーリフレクションによるInputLayout自動判定
    // 頂点シェーダーが通常の頂点属性を要求しない場合（全画面パス等）、自動で useNullInputLayout を有効化
    if (resolvedDesc.shaders.vsBlob && !resolvedDesc.useNullInputLayout) {
        if (!CheckShaderNeedsInputLayout(resolvedDesc.shaders.vsBlob.Get())) {
            resolvedDesc.useNullInputLayout = true;
        }
    }

    const bool replacedExisting = (shaderRegistry_.find(name) != shaderRegistry_.end());
    shaderRegistry_[name] = resolvedDesc;

    if (invalidated || replacedExisting) {
        cacheRevision_.fetch_add(1, std::memory_order_release);
    }
}

bool PSOManager::RegisterShaderWithPSOverride(const std::string& name, const std::string& baseShaderName,
                                              const Microsoft::WRL::ComPtr<IDxcBlob>& psBlob) {
    if (!psBlob) {
        Log::OutPutLog(std::cerr,
                       "[PSOManager] RegisterShaderWithPSOverride failed: psBlob is null for '" + name + "'\n");
        return false;
    }

    PipelineStateDesc derivedDesc{};
    {
        std::shared_lock<std::shared_mutex> readLock(psoMutex_);
        auto it = shaderRegistry_.find(baseShaderName);
        if (it == shaderRegistry_.end()) {
            Log::OutPutLog(std::cerr, "[PSOManager] RegisterShaderWithPSOverride failed: base shader '" +
                                          baseShaderName + "' is not registered (target: '" + name + "')\n");
            return false;
        }
        derivedDesc = it->second;
    }

    derivedDesc.shaders.psBlob = psBlob;
    RegisterShader(name, derivedDesc);
    return true;
}

ID3D12PipelineState* PSOManager::GetPSO(const std::string& name, Irufemi::BlendMode blend, DepthWrite depth,
                                        CullMode cull) {
    Key key{Hash(name, blend, depth, cull)};
    PipelineStateDesc psoDesc;
    {
        std::shared_lock<std::shared_mutex> readLock(psoMutex_);
        if (auto cit = cache_.find(key); cit != cache_.end()) {
            {
                std::lock_guard<std::mutex> lock(manifestMutex_);
                recordedGraphicsPSOs_.insert({name, blend, depth, cull});
            }
            return cit->second.Get();
        }
        auto it = shaderRegistry_.find(name);
        if (it == shaderRegistry_.end()) {
            return nullptr;
        }
        psoDesc = it->second;
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = rootSig_.Get();
    if (psoDesc.useNullInputLayout) {
        desc.InputLayout = {nullptr, 0};
    } else {
        desc.InputLayout = inputLayout_;
    }
    desc.VS = {psoDesc.shaders.vsBlob ? psoDesc.shaders.vsBlob->GetBufferPointer() : nullptr,
               psoDesc.shaders.vsBlob ? psoDesc.shaders.vsBlob->GetBufferSize() : 0};
    desc.PS = {psoDesc.shaders.psBlob ? psoDesc.shaders.psBlob->GetBufferPointer() : nullptr,
               psoDesc.shaders.psBlob ? psoDesc.shaders.psBlob->GetBufferSize() : 0};
    if (psoDesc.shaders.gsBlob) {
        desc.GS = {psoDesc.shaders.gsBlob->GetBufferPointer(), psoDesc.shaders.gsBlob->GetBufferSize()};
    }

    if (psoDesc.maskWriteOnly) {
        D3D12_BLEND_DESC maskBlend{};
        maskBlend.AlphaToCoverageEnable = FALSE;
        maskBlend.IndependentBlendEnable = TRUE;
        for (int32_t i = 0; i < 8; ++i) {
            maskBlend.RenderTarget[i].BlendEnable = FALSE;
            maskBlend.RenderTarget[i].RenderTargetWriteMask = 0;
        }
        // SV_TARGET1 (gMaskTexture) のみ書き込み許可（Color/Normal/Material/Velocity を一切汚染しない）
        maskBlend.RenderTarget[1].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        desc.BlendState = maskBlend;
    } else {
        desc.BlendState = MakeBlend(blend);
    }

    D3D12_RASTERIZER_DESC rast{};
    rast.FillMode =
        (psoDesc.topology == D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE) ? D3D12_FILL_MODE_WIREFRAME : D3D12_FILL_MODE_SOLID;
    switch (cull) {
    case CullMode::Back:
        rast.CullMode = D3D12_CULL_MODE_BACK;
        break;
    case CullMode::Front:
        rast.CullMode = D3D12_CULL_MODE_FRONT;
        break;
    case CullMode::None:
    default:
        rast.CullMode = D3D12_CULL_MODE_NONE;
        break;
    }
    rast.FrontCounterClockwise = FALSE;

    // シャドウマップ特有のラスタライザ設定
    if (psoDesc.isDepthOnly) {
        rast.DepthBias = 3000;
        rast.SlopeScaledDepthBias = 1.0f;
    } else {
        rast.DepthBias = D3D12_DEFAULT_DEPTH_BIAS;
        rast.SlopeScaledDepthBias = D3D12_DEFAULT_SLOPE_SCALED_DEPTH_BIAS;
    }
    rast.DepthBiasClamp = D3D12_DEFAULT_DEPTH_BIAS_CLAMP;
    rast.DepthClipEnable = TRUE;
    rast.MultisampleEnable = FALSE;
    rast.AntialiasedLineEnable = FALSE;
    rast.ForcedSampleCount = 0;
    rast.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
    desc.RasterizerState = rast;

    if (psoDesc.disableDepthTest) {
        desc.DepthStencilState = MakeDepth(DepthWrite::Off);
    } else {
        desc.DepthStencilState = MakeDepth(depth);
    }

    if (psoDesc.noDSV) {
        desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
    } else {
        desc.DSVFormat = psoDesc.dsvFormat != DXGI_FORMAT_UNKNOWN ? psoDesc.dsvFormat : dsvFormat_;
    }

    if (psoDesc.isDepthOnly) {
        desc.NumRenderTargets = 0;
    } else {
        desc.NumRenderTargets = psoDesc.numRenderTargets;
        desc.RTVFormats[0] = psoDesc.rtvFormat != DXGI_FORMAT_UNKNOWN ? psoDesc.rtvFormat : rtvFormat_;
        if (psoDesc.numRenderTargets > 1) {
            desc.RTVFormats[1] = psoDesc.rtvFormat1;
        }
        if (psoDesc.numRenderTargets > 2) {
            desc.RTVFormats[2] = psoDesc.rtvFormat2;
        }
        if (psoDesc.numRenderTargets > 3) {
            desc.RTVFormats[3] = psoDesc.rtvFormat3;
        }
        if (psoDesc.numRenderTargets > 4) {
            desc.RTVFormats[4] = psoDesc.rtvFormat4;
        }
    }

    desc.PrimitiveTopologyType = psoDesc.topology;
    desc.SampleDesc.Count = 1;
    desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

    std::string cacheFileName = std::to_string(key.hash) + ".pso";
    std::vector<uint8_t> cachedData = LoadCachedBlob(cacheFileName);
    if (!cachedData.empty()) {
        desc.CachedPSO.pCachedBlob = cachedData.data();
        desc.CachedPSO.CachedBlobSizeInBytes = cachedData.size();
    } else {
        desc.CachedPSO.pCachedBlob = nullptr;
        desc.CachedPSO.CachedBlobSizeInBytes = 0;
    }

    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
    HRESULT hr = device_->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));

    // キャッシュが古くて生成に失敗した場合は、キャッシュ無しで再試行
    bool usedFallback = false;
    if (FAILED(hr) && !cachedData.empty()) {
        desc.CachedPSO.pCachedBlob = nullptr;
        desc.CachedPSO.CachedBlobSizeInBytes = 0;
        hr = device_->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
        usedFallback = true;
    }

    ASSERT_IF_FAILED(hr);
    if (FAILED(hr)) {
        return nullptr;
    }

    // 新規コンパイルした場合はキャッシュを保存
    if (cachedData.empty() || usedFallback) {
        SaveCachedBlob(cacheFileName, pso.Get());
    }

    {
        std::unique_lock<std::shared_mutex> writeLock(psoMutex_);
        if (auto cit = cache_.find(key); cit != cache_.end()) {
            {
                std::lock_guard<std::mutex> lock(manifestMutex_);
                recordedGraphicsPSOs_.insert({name, blend, depth, cull});
            }
            return cit->second.Get(); // 別スレッドで先行して登録されていればそれを返す
        }
        cache_[key] = pso;
        cacheKeysByName_[name].push_back(key);
        {
            std::lock_guard<std::mutex> lock(manifestMutex_);
            recordedGraphicsPSOs_.insert({name, blend, depth, cull});
        }
        return pso.Get();
    }
}

ID3D12PipelineState* PSOManager::GetCopyImage() {
    if (!copyImageShaders_.vsBlob || !copyImageShaders_.psBlob) {
        return nullptr;
    }

    // キャッシュキー
    constexpr uint64_t kCopyTag = 0x434F5059494D47ull;
    Key key{static_cast<uint64_t>(
        Hash("CopyImage", Irufemi::BlendMode::kBlendModeNone, DepthWrite::Off, CullMode::None) ^ kCopyTag)};

    {
        std::shared_lock<std::shared_mutex> readLock(psoMutex_);
        if (auto it = cache_.find(key); it != cache_.end()) {
            return it->second.Get();
        }
    }

    std::unique_lock<std::shared_mutex> writeLock(psoMutex_);
    if (auto it = cache_.find(key); it != cache_.end()) {
        return it->second.Get();
    }

    // 直接作成 (デバッグ・確実性の理由)
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = rootSig_.Get();
    desc.InputLayout = {nullptr, 0}; // 頂点バッファなし(SV_VertexID)
    desc.VS = {copyImageShaders_.vsBlob->GetBufferPointer(), copyImageShaders_.vsBlob->GetBufferSize()};
    desc.PS = {copyImageShaders_.psBlob->GetBufferPointer(), copyImageShaders_.psBlob->GetBufferSize()};
    desc.BlendState = MakeBlend(Irufemi::BlendMode::kBlendModeNone);
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.DepthStencilState = MakeDepth(DepthWrite::Off);
    desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = rtvFormat_;
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    desc.SampleDesc.Count = 1;
    desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

    std::string cacheFileName = std::to_string(key.hash) + "_copy.pso";
    std::vector<uint8_t> cachedData = LoadCachedBlob(cacheFileName);
    if (!cachedData.empty()) {
        desc.CachedPSO.pCachedBlob = cachedData.data();
        desc.CachedPSO.CachedBlobSizeInBytes = cachedData.size();
    } else {
        desc.CachedPSO.pCachedBlob = nullptr;
        desc.CachedPSO.CachedBlobSizeInBytes = 0;
    }

    Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
    HRESULT hr = device_->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));

    bool usedFallback = false;
    if (FAILED(hr) && !cachedData.empty()) {
        desc.CachedPSO.pCachedBlob = nullptr;
        desc.CachedPSO.CachedBlobSizeInBytes = 0;
        hr = device_->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
        usedFallback = true;
    }

    IRUFEMI_ASSERT(SUCCEEDED(hr) && "Direct CreateGraphicsPipelineState failed for CopyImage");

    if (SUCCEEDED(hr)) {
        if (cachedData.empty() || usedFallback) {
            SaveCachedBlob(cacheFileName, pso.Get());
        }
        cache_[key] = pso;
        return pso.Get();
    }
    return nullptr;
}

void PSOManager::RegisterComputeShader(const std::string& name, const Microsoft::WRL::ComPtr<IDxcBlob>& csBlob,
                                       ID3D12RootSignature* computeRootSig) {
    if (!csBlob || !computeRootSig) {
        return;
    }
    std::unique_lock<std::shared_mutex> lock(psoMutex_);
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = computeRootSig;
    desc.CS = {csBlob->GetBufferPointer(), csBlob->GetBufferSize()};

    uint64_t hash = FNV1a(name.c_str(), name.length());
    std::string cacheFileName = std::to_string(hash) + "_cs.pso";
    std::vector<uint8_t> cachedData = LoadCachedBlob(cacheFileName);
    if (!cachedData.empty()) {
        desc.CachedPSO.pCachedBlob = cachedData.data();
        desc.CachedPSO.CachedBlobSizeInBytes = cachedData.size();
    } else {
        desc.CachedPSO.pCachedBlob = nullptr;
        desc.CachedPSO.CachedBlobSizeInBytes = 0;
    }

    ComPtr pso;
    HRESULT hr = device_->CreateComputePipelineState(&desc, IID_PPV_ARGS(pso.GetAddressOf()));

    bool usedFallback = false;
    if (FAILED(hr) && !cachedData.empty()) {
        desc.CachedPSO.pCachedBlob = nullptr;
        desc.CachedPSO.CachedBlobSizeInBytes = 0;
        hr = device_->CreateComputePipelineState(&desc, IID_PPV_ARGS(pso.GetAddressOf()));
        usedFallback = true;
    }

    ASSERT_IF_FAILED(hr);
    if (SUCCEEDED(hr)) {
        if (cachedData.empty() || usedFallback) {
            SaveCachedBlob(cacheFileName, pso.Get());
        }
        computeCache_[name] = pso;
    }
}

ID3D12PipelineState* PSOManager::GetComputePSO(const std::string& name) {
    {
        std::lock_guard<std::mutex> lock(manifestMutex_);
        recordedComputePSOs_.insert(name);
    }
    std::shared_lock<std::shared_mutex> lock(psoMutex_);
    auto it = computeCache_.find(name);
    return (it != computeCache_.end()) ? it->second.Get() : nullptr;
}

void PSOManager::ClearCache() {
    std::unique_lock<std::shared_mutex> lock(psoMutex_);
    // 古いPSOを直ちに破棄せず、GPUフェンス完了待ち遅延解放へ送る（Deferred Release）
    // これにより、ホットリロード直後に古いポインタが一時的に参照されてもクラッシュやGPU参照中解放を起こさない
    for (auto& [k, pso] : cache_) {
        RetirePSO(std::move(pso));
    }
    for (auto& [k, pso] : computeCache_) {
        RetirePSO(std::move(pso));
    }
    cache_.clear();
    cacheKeysByName_.clear();
    computeCache_.clear();
    cacheRevision_.fetch_add(1, std::memory_order_release);

    // ホットリロード等で強制クリアされた場合、古いディスクキャッシュも破棄する
    std::filesystem::path cacheDir = kCacheDirectory;
    if (std::filesystem::exists(cacheDir)) {
        for (const auto& entry : std::filesystem::directory_iterator(cacheDir)) {
            if (entry.path().extension() == ".pso") {
                std::error_code ec;
                std::filesystem::remove(entry.path(), ec);
            }
        }
    }
}

void PSOManager::SaveManifest(const std::string& manifestPath) const {
    if (isManifestCorrupted_) {
        Log::OutPutLog(std::cout,
                       "[PSOManager] Warning: Skipped saving manifest because loaded manifest was corrupted.\n");
        return;
    }

    std::vector<std::string> targetPaths;
    if (!manifestPath.empty()) {
        targetPaths.push_back(manifestPath);
    } else {
        targetPaths.push_back(kCacheDirectory + "pso_manifest.json");
#ifdef _DEBUG
        // 開発環境（Debug）では、配布マスター（resources/pso_manifest.json）も自動更新
        if (std::filesystem::exists("resources/pso_manifest.json")) {
            targetPaths.push_back("resources/pso_manifest.json");
        }
#endif
    }

    std::unordered_set<GraphicsPSORecord, GraphicsPSORecordHash> mergedGraphics;
    std::unordered_set<std::string> mergedCompute;
    {
        std::lock_guard<std::mutex> lock(manifestMutex_);
        mergedGraphics = recordedGraphicsPSOs_;
        mergedCompute = recordedComputePSOs_;
    }

    // 既存のマスターマニフェストが存在すればマージ。
    // ただし、現在 shaderRegistry_ に実在しないシェーダー名は強制除外（Dead Shader Pruning）
    std::string masterPath = "resources/pso_manifest.json";
    if (std::filesystem::exists(masterPath)) {
        nlohmann::json existingJson;
        if (Irufemi::JsonUtility::LoadFromFile(masterPath, existingJson)) {
            std::shared_lock<std::shared_mutex> readLock(psoMutex_);
            if (existingJson.contains("graphics") && existingJson["graphics"].is_array()) {
                for (const auto& item : existingJson["graphics"]) {
                    std::string name = item.value("name", "");
                    if (name.empty() || shaderRegistry_.find(name) == shaderRegistry_.end()) {
                        // 削除・リネームされたシェーダーはマージ対象から除外（自動パージ）
                        continue;
                    }
                    GraphicsPSORecord rec{name, static_cast<Irufemi::BlendMode>(item.value("blend", 0)),
                                          static_cast<DepthWrite>(item.value("depth", 0)),
                                          static_cast<CullMode>(item.value("cull", 0))};
                    mergedGraphics.insert(rec);
                }
            }
            if (existingJson.contains("compute") && existingJson["compute"].is_array()) {
                for (const auto& item : existingJson["compute"]) {
                    std::string name = item.get<std::string>();
                    if (!name.empty() && computeCache_.find(name) != computeCache_.end()) {
                        mergedCompute.insert(name);
                    }
                }
            }
        }
    }

    if (mergedGraphics.empty() && mergedCompute.empty()) {
        return;
    }

    nlohmann::json j;
    j["version"] = 1;
    nlohmann::json gArray = nlohmann::json::array();
    for (const auto& item : mergedGraphics) {
        nlohmann::json obj;
        obj["name"] = item.name;
        obj["blend"] = static_cast<int32_t>(item.blend);
        obj["depth"] = static_cast<int32_t>(item.depth);
        obj["cull"] = static_cast<int32_t>(item.cull);
        gArray.push_back(obj);
    }
    j["graphics"] = gArray;
    j["compute"] = std::vector<std::string>(mergedCompute.begin(), mergedCompute.end());

    for (const auto& path : targetPaths) {
        std::error_code ec;
        std::filesystem::path p(path);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path(), ec);
        }

        // アトミック保存（.tmp に書き込んでから置換）
        std::string tempPath = path + ".tmp";
        std::ofstream file(tempPath);
        if (!file.is_open()) {
            Log::OutPutLog(std::cerr, "[PSOManager] Failed to open manifest file for writing: " + tempPath + "\n");
            continue;
        }

        file << j.dump(4);
        file.flush();
        if (!file) {
            file.close();
            std::filesystem::remove(tempPath, ec);
            Log::OutPutLog(std::cerr, "[PSOManager] Failed to write manifest data to: " + tempPath + "\n");
            continue;
        }
        file.close();

        std::filesystem::rename(tempPath, path, ec);
        if (ec) {
            std::error_code removeEc;
            std::filesystem::remove(path, removeEc);
            ec.clear();
            std::filesystem::rename(tempPath, path, ec);
        }
        if (ec) {
            Log::OutPutLog(std::cerr,
                           "[PSOManager] Failed to replace manifest file '" + path + "': " + ec.message() + "\n");
            continue;
        }
        Log::OutPutLog(std::cout, std::format("[PSOManager] Saved PSO manifest (Graphics: {}, Compute: {}) to {}\n",
                                              mergedGraphics.size(), mergedCompute.size(), path));
    }
}

bool PSOManager::LoadAndPreWarmManifest(ThreadPool* threadPool, const std::string& manifestPath) {
    std::string path;
    if (!manifestPath.empty()) {
        path = manifestPath;
    } else {
        // ローカルキャッシュ → 配布同梱アセットの順にフォールバック探索
        const std::vector<std::string> searchPaths = {
            kCacheDirectory + "pso_manifest.json", "resources/cache/pso_manifest.json", "resources/pso_manifest.json"};

        for (const auto& sp : searchPaths) {
            if (std::filesystem::exists(sp)) {
                path = sp;
                break;
            }
        }
    }

    if (path.empty() || !std::filesystem::exists(path)) {
        return false;
    }

    nlohmann::json j;
    if (!Irufemi::JsonUtility::LoadFromFile(path, j)) {
        isManifestCorrupted_ = true;
        Log::OutPutLog(std::cout,
                       "[PSOManager] Error: Failed to parse PSO manifest (corrupted or invalid JSON): " + path + "\n");
        return false;
    }

    Log::OutPutLog(std::cout, "[PSOManager] Loading and pre-warming PSO manifest from: " + path + "\n");

    std::shared_ptr<TaskGroup> taskGroup;
    if (threadPool) {
        taskGroup = std::make_shared<TaskGroup>();
    }

    size_t graphicsCount = 0;
    if (j.contains("graphics") && j["graphics"].is_array()) {
        for (const auto& item : j["graphics"]) {
            std::string name = item.value("name", "");
            if (name.empty()) {
                continue;
            }

            // 実在チェック: 削除された古いシェーダーはロードをスキップ
            {
                std::shared_lock<std::shared_mutex> readLock(psoMutex_);
                if (shaderRegistry_.find(name) == shaderRegistry_.end()) {
                    continue;
                }
            }

            auto blend = static_cast<Irufemi::BlendMode>(item.value("blend", 0));
            auto depth = static_cast<DepthWrite>(item.value("depth", 0));
            auto cull = static_cast<CullMode>(item.value("cull", 0));

            if (threadPool && taskGroup) {
                threadPool->Enqueue(taskGroup,
                                    [this, name, blend, depth, cull]() { GetPSO(name, blend, depth, cull); });
            } else {
                GetPSO(name, blend, depth, cull);
            }
            ++graphicsCount;
        }
    }

    size_t computeCount = 0;
    if (j.contains("compute") && j["compute"].is_array()) {
        for (const auto& item : j["compute"]) {
            std::string name = item.get<std::string>();
            if (name.empty()) {
                continue;
            }
            if (threadPool && taskGroup) {
                threadPool->Enqueue(taskGroup, [this, name]() { GetComputePSO(name); });
            } else {
                GetComputePSO(name);
            }
            ++computeCount;
        }
    }

    if (taskGroup) {
        taskGroup->Wait();
    }

    Log::OutPutLog(std::cout,
                   std::format("[PSOManager] Pre-warmed {} Graphics PSOs and {} Compute PSOs from manifest: {}\n",
                               graphicsCount, computeCount, path));
    return (graphicsCount > 0 || computeCount > 0);
}

void PSOManager::PreWarmCommonPSOs(ThreadPool* threadPool) {
    IRUFEMI_PROFILE_CATEGORY("Load", "PSOManager::PreWarmCommonPSOs");
    // 1. データ駆動: マニフェスト（pso_manifest.json）から全PSOを一括プリウォーム
    if (LoadAndPreWarmManifest(threadPool)) {
        GetCopyImage();
        return;
    }

    Log::OutPutLog(std::cout, "[PSOManager] Warning: No PSO manifest found to pre-warm.\n");
    GetCopyImage();
}

void PSOManager::PreWarmRegisteredShaders(ThreadPool* threadPool) {
    // ロック保持時間を最小化するため、登録済みシェーダー情報をローカルへスナップショットコピー
    std::unordered_map<std::string, PipelineStateDesc> registered;
    {
        std::shared_lock<std::shared_mutex> readLock(psoMutex_);
        registered = shaderRegistry_;
    }

    if (registered.empty()) {
        return;
    }

    std::shared_ptr<TaskGroup> taskGroup;
    if (threadPool) {
        taskGroup = std::make_shared<TaskGroup>();
    }

    // シェーダーごとに想定されるBlend/Depth/Cull組み合わせのPSOを並列事前生成
    size_t count = 0;
    for (const auto& [name, desc] : registered) {
        if (desc.isDepthOnly) {
            auto blend = Irufemi::BlendMode::kBlendModeNone;
            auto depth = DepthWrite::Enable;
            auto cull = CullMode::Back;
            if (threadPool && taskGroup) {
                threadPool->Enqueue(taskGroup,
                                    [this, name, blend, depth, cull]() { GetPSO(name, blend, depth, cull); });
            } else {
                GetPSO(name, blend, depth, cull);
            }
            ++count;
            continue;
        }

        const std::vector<Irufemi::BlendMode> blendModes = {Irufemi::BlendMode::kBlendModeNormal,
                                                            Irufemi::BlendMode::kBlendModeAdd,
                                                            Irufemi::BlendMode::kBlendModeNone};

        const std::vector<CullMode> cullModes = {CullMode::Back, CullMode::None};

        std::vector<DepthWrite> depthModes;
        if (desc.disableDepthTest) {
            depthModes = {DepthWrite::Off};
        } else {
            depthModes = {DepthWrite::Enable, DepthWrite::Disable};
        }

        for (auto b : blendModes) {
            for (auto d : depthModes) {
                for (auto c : cullModes) {
                    if (threadPool && taskGroup) {
                        threadPool->Enqueue(taskGroup, [this, name, b, d, c]() { GetPSO(name, b, d, c); });
                    } else {
                        GetPSO(name, b, d, c);
                    }
                    ++count;
                }
            }
        }
    }

    // 並列プリウォームタスクの完了を待機して集計ログを出力
    if (taskGroup) {
        taskGroup->Wait();
    }

    Log::OutPutLog(std::cout, std::format("[PSOManager] Pre-warmed {} state combinations for {} registered shaders.\n",
                                          count, registered.size()));
}

// Multiply : out = src * dst
// Screen : out = src * (1 - dst) + dst * 1
D3D12_BLEND_DESC PSOManager::MakeBlend(Irufemi::BlendMode m) {
    D3D12_BLEND_DESC d{};
    for (int32_t i = 0; i < 8; ++i) {
        d.RenderTarget[i].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; // すべての色要素を書き込む
    }
    auto& rt = d.RenderTarget[0];

    switch (m) {
    case Irufemi::BlendMode::kBlendModeNone:
        // BlendEnable = FALSE(ブレンドなし)
        break;

    case Irufemi::BlendMode::kBlendModeNormal: // Normal
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE; // αの設定
        rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        break;

    case Irufemi::BlendMode::kBlendModeAdd: // Add
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
        rt.DestBlend = D3D12_BLEND_ONE;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_ONE;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        break;

    case Irufemi::BlendMode::kBlendModeSubtract: // Subtract(RGBは REV_SUBTRACT)
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D12_BLEND_ONE; // RGB: 1 - 1 の係数で REV_SUBTRACT
        rt.DestBlend = D3D12_BLEND_ONE;
        rt.BlendOp = D3D12_BLEND_OP_REV_SUBTRACT; // dst - src
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_ONE;
        rt.BlendOpAlpha = D3D12_BLEND_OP_REV_SUBTRACT;
        break;

    case Irufemi::BlendMode::kBlendModeMultiply: // Multiply(src * dst)
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D12_BLEND_DEST_COLOR;
        rt.DestBlend = D3D12_BLEND_ZERO;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_ZERO;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        break;

    case Irufemi::BlendMode::kBlendModeScreen: // Screen(src*(1-dst)+dst)
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D12_BLEND_INV_DEST_COLOR;
        rt.DestBlend = D3D12_BLEND_ONE;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_ONE;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        break;
    case Irufemi::BlendMode::kBlendModePremultiplied: // Premultiplied Alpha (src*1 + dst*(1-srcA))
        rt.BlendEnable = TRUE;
        rt.SrcBlend = D3D12_BLEND_ONE;
        rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOp = D3D12_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D12_BLEND_ONE;
        rt.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
        rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
        break;

    default:
        break;
    }
    return d;
}

D3D12_DEPTH_STENCIL_DESC PSOManager::MakeDepth(DepthWrite w) {
    D3D12_DEPTH_STENCIL_DESC d{};
    if (w == DepthWrite::Off) {
        d.DepthEnable = FALSE;
        d.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        d.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
    } else {
        d.DepthEnable = TRUE;
        d.DepthWriteMask = (w == DepthWrite::Enable) ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        d.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
    }
    return d;
}

uint64_t PSOManager::Hash(const std::string& name, Irufemi::BlendMode b, DepthWrite d, CullMode c) {
    uint64_t h = FNV1a(name.c_str(), name.length());
    h = FNV1a(&b, sizeof(b), h);
    h = FNV1a(&d, sizeof(d), h);
    h = FNV1a(&c, sizeof(c), h);
    return h;
}

std::vector<uint8_t> PSOManager::LoadCachedBlob(const std::string& cacheFileName) const {
    std::string path = kCacheDirectory + cacheFileName;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        return {};
    }

    std::streampos pos = file.tellg();
    if (pos <= 0) {
        return {};
    }

    size_t size = static_cast<size_t>(pos);
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> buffer(size);
    if (file.read(reinterpret_cast<char*>(buffer.data()), size)) {
        return buffer;
    }
    return {};
}

void PSOManager::SaveCachedBlob(const std::string& cacheFileName, ID3D12PipelineState* pso) const {
    if (!pso) {
        return;
    }

    Microsoft::WRL::ComPtr<ID3DBlob> blob;
    HRESULT hr = pso->GetCachedBlob(&blob);
    if (FAILED(hr) || !blob) {
        static std::atomic<bool> hasWarnedCachedBlob{false};
        if (!hasWarnedCachedBlob.exchange(true, std::memory_order_relaxed)) {
            Log::OutPutLog(std::cout,
                           "[PSOManager] Note: GPU driver does not support ID3D12PipelineState::GetCachedBlob (HR: " +
                               std::to_string(hr) + "). Manifest-based auto-prewarming is active.\n");
        }
        return;
    }

    std::error_code ec;
    std::filesystem::create_directories(kCacheDirectory, ec);

    const std::string path = kCacheDirectory + cacheFileName;
    const size_t tidHash = std::hash<std::thread::id>{}(std::this_thread::get_id());
    const std::string tempPath = path + "." + std::to_string(tidHash) + ".tmp";

    {
        std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) {
            return;
        }
        file.write(reinterpret_cast<const char*>(blob->GetBufferPointer()), blob->GetBufferSize());
        file.flush();
        if (!file) {
            file.close();
            std::filesystem::remove(tempPath, ec);
            return;
        }
    }

    std::filesystem::rename(tempPath, path, ec);
    if (ec) {
        std::filesystem::remove(tempPath, ec);
    }
}

void PSOManager::RetirePSO(ComPtr&& pso) {
    if (!pso) {
        return;
    }
    if (deferredReleaseCallback_) {
        deferredReleaseCallback_(std::move(pso));
    } else {
        retiredPSOs_.push_back(std::move(pso));
        if (retiredPSOs_.size() > 256) {
            retiredPSOs_.erase(retiredPSOs_.begin(), retiredPSOs_.begin() + 64);
        }
    }
}

void PSOManager::ClearCacheByName(const std::string& name) {
    std::unique_lock<std::shared_mutex> lock(psoMutex_);
    bool invalidated = false;
    auto it = cacheKeysByName_.find(name);
    if (it != cacheKeysByName_.end()) {
        for (const auto& key : it->second) {
            auto cit = cache_.find(key);
            if (cit != cache_.end()) {
                RetirePSO(std::move(cit->second));
                cache_.erase(cit);
                invalidated = true;
            }
        }
        it->second.clear(); // ベクターをクリア
    }
    if (invalidated) {
        cacheRevision_.fetch_add(1, std::memory_order_release);
    }
}

} // namespace Irufemi
