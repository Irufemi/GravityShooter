#include "Core/Profiler/GpuProfiler.h"
#include "Core/Profiler/CpuProfiler.h"
#include "Core/Utility/ErrorUtility.h"
#include "RHI/DirectX12/DirectXCommon.h"

#pragma comment(lib, "d3d12.lib")

namespace Irufemi {

void GpuProfiler::Initialize(DirectXCommon* dxCommon) {
    if (!dxCommon || !dxCommon->GetDevice() || !dxCommon->GetCommandQueue()) {
        return;
    }
    dxCommon_ = dxCommon;

    auto device = dxCommon_->GetDevice();
    auto commandQueue = dxCommon_->GetCommandQueue();

    // GPU のタイマー周波数を取得
    HRESULT hr = commandQueue->GetTimestampFrequency(&gpuFrequency_);
    IRUFEMI_ASSERT(SUCCEEDED(hr));

    // クエリヒープの作成
    // 3フレーム(kMaxFramesInFlight) x 128クエリ(64スコープ) + アップロード専用2クエリ = 386
    D3D12_QUERY_HEAP_DESC queryHeapDesc = {};
    queryHeapDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    queryHeapDesc.Count = kTotalQueryCount;
    queryHeapDesc.NodeMask = 0;

    hr = device->CreateQueryHeap(&queryHeapDesc, IID_PPV_ARGS(&queryHeap_));
    IRUFEMI_ASSERT(SUCCEEDED(hr));

    // クエリ結果格納用のリードバックバッファを作成
    D3D12_HEAP_PROPERTIES heapProps = {};
    heapProps.Type = D3D12_HEAP_TYPE_READBACK;
    heapProps.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
    heapProps.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
    heapProps.CreationNodeMask = 1;
    heapProps.VisibleNodeMask = 1;

    D3D12_RESOURCE_DESC bufferDesc = {};
    bufferDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    bufferDesc.Width = sizeof(uint64_t) * kTotalQueryCount;
    bufferDesc.Height = 1;
    bufferDesc.DepthOrArraySize = 1;
    bufferDesc.MipLevels = 1;
    bufferDesc.Format = DXGI_FORMAT_UNKNOWN;
    bufferDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    bufferDesc.SampleDesc.Count = 1;
    bufferDesc.Flags = D3D12_RESOURCE_FLAG_NONE;

    hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_COPY_DEST,
                                         nullptr, IID_PPV_ARGS(&queryResultBuffer_));
    IRUFEMI_ASSERT(SUCCEEDED(hr));

    // リードバックバッファを永続マップ (Persistent Mapping) して CPU ポインタをキャッシュ
    D3D12_RANGE readRange = {0, sizeof(uint64_t) * kTotalQueryCount};
    hr = queryResultBuffer_->Map(0, &readRange, reinterpret_cast<void**>(&mappedData_));
    IRUFEMI_ASSERT(SUCCEEDED(hr));

    frameScopeCounts_.fill(0);
    frameRecordedInSession_.fill(false);

    isInitialized_ = true;
    CalibrateClock();
}

GpuProfiler::~GpuProfiler() {
    Finalize();
}

void GpuProfiler::Finalize() {
    if (queryResultBuffer_ && mappedData_) {
        D3D12_RANGE writeRange = {0, 0};
        queryResultBuffer_->Unmap(0, &writeRange);
        mappedData_ = nullptr;
    }
    queryResultBuffer_.Reset();
    queryHeap_.Reset();
    dxCommon_ = nullptr;
    hasCalibration_ = false;
    isInitialized_ = false;
}

void GpuProfiler::CalibrateClock() {
    if (!isInitialized_ || !dxCommon_) {
        return;
    }
    auto* commandQueue = dxCommon_->GetCommandQueue();
    if (!commandQueue) {
        return;
    }

    UINT64 gpuTs = 0;
    UINT64 cpuTs = 0;
    if (SUCCEEDED(commandQueue->GetClockCalibration(&gpuTs, &cpuTs))) {
        std::lock_guard<std::mutex> lock(calibrationMutex_);
        calibratedGpuTimestamp_ = gpuTs;
        calibratedCpuQpc_ = static_cast<int64_t>(cpuTs);
        hasCalibration_ = true;
    }
}

uint64_t GpuProfiler::ConvertGpuTickToSessionUs(uint64_t gpuTick) const {
    if (gpuFrequency_ == 0) {
        return 0ULL;
    }

    uint64_t calibGpu = 0;
    int64_t calibCpu = 0;
    bool valid = false;
    {
        std::lock_guard<std::mutex> lock(calibrationMutex_);
        calibGpu = calibratedGpuTimestamp_;
        calibCpu = calibratedCpuQpc_;
        valid = hasCalibration_;
    }

    if (!valid) {
        return CpuProfiler::GetInstance().GetCurrentTimestampUs();
    }

    const int64_t qpcFreq = CpuProfiler::GetInstance().GetQpcFrequency();
    const int64_t gpuDelta = static_cast<int64_t>(gpuTick) - static_cast<int64_t>(calibGpu);
    const double deltaSec = static_cast<double>(gpuDelta) / static_cast<double>(gpuFrequency_);
    const int64_t estimatedQpc = calibCpu + static_cast<int64_t>(deltaSec * static_cast<double>(qpcFreq));
    return CpuProfiler::GetInstance().ConvertQpcToSessionUs(estimatedQpc);
}

void GpuProfiler::StartFrame(ID3D12GraphicsCommandList* commandList) {
    if (!isInitialized_ || !commandList) {
        return;
    }

    const uint32_t frameIndex = dxCommon_->GetFrameIndex() % kMaxFramesInFlight;
    const uint32_t baseQueryIndex = frameIndex * kQueriesPerFrame;

    // 動的クロック変動 (DVFS) によるドリフトを抑えるため、セッション中のみフレーム境界で再キャリブレーション
    const bool sessionActive = CpuProfiler::GetInstance().IsSessionActive();
    if (sessionActive) {
        CalibrateClock();
    }

    // ストールを防ぐため、現在のフェンスで待機完了済みの同一スロット（3フレーム前）の結果をリードバックする
    if (mappedData_ && gpuFrequency_ > 0) {
        const uint64_t frameStartTs = mappedData_[baseQueryIndex];
        const uint64_t frameEndTs = mappedData_[baseQueryIndex + 1];

        if (frameEndTs > frameStartTs && frameStartTs > 0) {
            const uint64_t delta = frameEndTs - frameStartTs;
            lastGpuTimeMs_ = (static_cast<float>(delta) / static_cast<float>(gpuFrequency_)) * 1000.0f;

            // セッション中に記録されたフレームであれば CpuProfiler の GPU トラックへ統合送信
            if (sessionActive && frameRecordedInSession_[frameIndex]) {
                const uint64_t startUs = ConvertGpuTickToSessionUs(frameStartTs);
                const uint64_t durUs =
                    static_cast<uint64_t>((static_cast<double>(delta) / static_cast<double>(gpuFrequency_)) * 1e6);
                CpuProfiler::GetInstance().RecordGpuEvent("GPU_Frame", "GPU::Frame", startUs, durUs,
                                                          CpuProfiler::kGpuDirectQueueTrackId);

                const uint32_t scopeCount = frameScopeCounts_[frameIndex];
                for (uint32_t i = 1; i < scopeCount; ++i) {
                    const auto& entry = frameScopes_[frameIndex][i];
                    if (!entry.closed) {
                        continue;
                    }
                    const uint64_t sTs = mappedData_[baseQueryIndex + i * 2];
                    const uint64_t eTs = mappedData_[baseQueryIndex + i * 2 + 1];
                    if (eTs > sTs && sTs > 0) {
                        const uint64_t sUs = ConvertGpuTickToSessionUs(sTs);
                        const uint64_t dUs = static_cast<uint64_t>(
                            (static_cast<double>(eTs - sTs) / static_cast<double>(gpuFrequency_)) * 1e6);
                        CpuProfiler::GetInstance().RecordGpuEvent("GPU_Pass", entry.name, sUs, dUs,
                                                                  CpuProfiler::kGpuDirectQueueTrackId);
                    }
                }
            }
        }
    }

    // 今フレーム用のスコープ管理をリセット（スロット 0 はフレーム全体予約）
    frameScopeCounts_[frameIndex] = 1;
    frameRecordedInSession_[frameIndex] = sessionActive;

    // 現在のフレームの開始タイムスタンプを記録
    commandList->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, baseQueryIndex);
}

void GpuProfiler::EndFrame(ID3D12GraphicsCommandList* commandList) {
    if (!isInitialized_ || !commandList) {
        return;
    }

    const uint32_t frameIndex = dxCommon_->GetFrameIndex() % kMaxFramesInFlight;
    const uint32_t baseQueryIndex = frameIndex * kQueriesPerFrame;

    // 終了タイムスタンプを記録（スロット 0 の終了側 = baseQueryIndex + 1）
    commandList->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, baseQueryIndex + 1);

    // このフレームで使用したクエリ数分を一括 Resolve
    const uint32_t usedScopes = (frameScopeCounts_[frameIndex] > 0) ? frameScopeCounts_[frameIndex] : 1;
    const uint32_t queryCount = usedScopes * 2;
    commandList->ResolveQueryData(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, baseQueryIndex, queryCount,
                                  queryResultBuffer_.Get(), baseQueryIndex * sizeof(uint64_t));
}

uint32_t GpuProfiler::BeginScope(ID3D12GraphicsCommandList* commandList, const char* name) {
    if (!isInitialized_ || !commandList || !CpuProfiler::GetInstance().IsSessionActive()) {
        return kInvalidScopeId;
    }

    const uint32_t frameIndex = dxCommon_->GetFrameIndex() % kMaxFramesInFlight;
    const uint32_t scopeIndex = frameScopeCounts_[frameIndex];
    if (scopeIndex >= kMaxScopesPerFrame) {
        return kInvalidScopeId;
    }

    frameScopeCounts_[frameIndex] = scopeIndex + 1;
    auto& entry = frameScopes_[frameIndex][scopeIndex];
    entry.name = name ? name : "GPU::Scope";
    entry.closed = false;

    const uint32_t queryIndex = frameIndex * kQueriesPerFrame + scopeIndex * 2;
    commandList->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, queryIndex);
    return scopeIndex;
}

void GpuProfiler::EndScope(ID3D12GraphicsCommandList* commandList, uint32_t scopeId) {
    if (!isInitialized_ || !commandList || scopeId == kInvalidScopeId || scopeId >= kMaxScopesPerFrame) {
        return;
    }

    const uint32_t frameIndex = dxCommon_->GetFrameIndex() % kMaxFramesInFlight;
    if (scopeId >= frameScopeCounts_[frameIndex]) {
        return;
    }

    frameScopes_[frameIndex][scopeId].closed = true;
    const uint32_t queryIndex = frameIndex * kQueriesPerFrame + scopeId * 2 + 1;
    commandList->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, queryIndex);
}

bool GpuProfiler::BeginUploadScope(ID3D12GraphicsCommandList* commandList) {
    if (!isInitialized_ || !commandList || !CpuProfiler::GetInstance().IsSessionActive()) {
        return false;
    }

    commandList->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, kUploadStartQueryIndex);
    return true;
}

void GpuProfiler::EndUploadScope(ID3D12GraphicsCommandList* commandList) {
    if (!isInitialized_ || !commandList) {
        return;
    }

    commandList->EndQuery(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, kUploadEndQueryIndex);
    commandList->ResolveQueryData(queryHeap_.Get(), D3D12_QUERY_TYPE_TIMESTAMP, kUploadStartQueryIndex, 2,
                                  queryResultBuffer_.Get(), kUploadStartQueryIndex * sizeof(uint64_t));
}

void GpuProfiler::ResolveUploadScope(const char* label) {
    if (!isInitialized_ || !mappedData_ || gpuFrequency_ == 0 || !CpuProfiler::GetInstance().IsSessionActive()) {
        return;
    }

    const uint64_t startTs = mappedData_[kUploadStartQueryIndex];
    const uint64_t endTs = mappedData_[kUploadEndQueryIndex];
    if (endTs > startTs && startTs > 0) {
        const uint64_t startUs = ConvertGpuTickToSessionUs(startTs);
        const uint64_t durUs =
            static_cast<uint64_t>((static_cast<double>(endTs - startTs) / static_cast<double>(gpuFrequency_)) * 1e6);
        CpuProfiler::GetInstance().RecordGpuEvent("GPU_Upload", label ? label : "GPU::Upload", startUs, durUs,
                                                  CpuProfiler::kGpuUploadTrackId);
    }
}

} // namespace Irufemi
