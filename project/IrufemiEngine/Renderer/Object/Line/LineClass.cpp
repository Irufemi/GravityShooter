#include "Renderer/Object/Line/LineClass.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/DrawManager.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/DescriptorPool.h"
#include "Core/Math/Math.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/ErrorUtility.h"

namespace Irufemi {

DirectXCommon* Line3DBatch::dx_ = nullptr;
DrawManager* Line3DBatch::drawManager_ = nullptr;
DescriptorPool* Line3DBatch::srvAllocator_ = nullptr;
IrufemiEngine* Line3DBatch::engine_ = nullptr;

Line3DBatch::~Line3DBatch() {
    // 各フレーム分のインスタンシング用 SRV を GPU 完了後に遅延解放する
    if (srvAllocator_ && dx_) {
        for (uint32_t& idx : instancingSrvIndex_) {
            if (idx != UINT32_MAX) {
                srvAllocator_->FreeAfterFence(idx, dx_->GetCurrentFrameFenceValue());
                idx = UINT32_MAX;
            }
        }
    }
}

void Line3DBatch::Initialize() {
    instances_.clear();
    instances_.reserve(256);
    activeCount_ = 0;

    // 共有の単位線分リソースを生成・マップする
    baseLineResource_ = std::make_unique<LineResource>();
    baseLineResource_->CreateResource();
    baseLineResource_->Map();

    // 基準となる線の頂点データ (0,0,0) -> (1,0,0) を設定し、シェーダー側で各インスタンスの始点・終点へ補間する
    if (auto* vData = baseLineResource_->GetVertexData()) {
        vData[0] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
        vData[1] = {{1.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}};
    }

    if (auto* iData = baseLineResource_->GetIndexData()) {
        iData[0] = 0;
        iData[1] = 1;
    }
}

void Line3DBatch::Update() {
    // 非アクティブな線分を詰めてアクティブなインスタンス配列をコンパクションする
    activeCount_ = 0;
    for (size_t i = 0; i < instances_.size(); ++i) {
        if (instances_[i].active) {
            if (activeCount_ < i) {
                instances_[activeCount_] = instances_[i];
            }
            activeCount_++;
        }
    }
    instances_.resize(activeCount_);
}

void Line3DBatch::AddInstance(const Irufemi::Vector3& start, const Irufemi::Vector3& end, const Irufemi::Vector4& color,
                              float life) {
    if (instances_.size() < maxInstances_) {
        LineInstance instance{};
        instance.start = start;
        instance.end = end;
        instance.color = color;
        instance.life = life;
        instance.age = 0.0f;
        instance.active = true;
        instances_.push_back(instance);
        activeCount_ = instances_.size();
    }
}

void Line3DBatch::ClearInstances() {
    instances_.clear();
    activeCount_ = 0;
}

void Line3DBatch::BuildInstanceBuffer(bool force) {
    if (activeCount_ == 0 && !force) {
        return;
    }

    CreateOrResizeInstanceBuffer(static_cast<uint32_t>(activeCount_));
    uint32_t frameIndex = dx_->GetFrameIndex();
    lastUpdateFrameIndex_ = frameIndex;
    if (!instanceBuffer_[frameIndex] || !instanceData_[frameIndex] || !engine_) {
        return;
    }

    // 現在フレームのインスタンスバッファへ各線分の始点・終点・色を書き込む
    for (size_t i = 0; i < activeCount_; ++i) {
        const auto& inst = instances_[i];
        instanceData_[frameIndex][i].start = {inst.start.x, inst.start.y, inst.start.z, 1.0f};
        instanceData_[frameIndex][i].end = {inst.end.x, inst.end.y, inst.end.z, 1.0f};
        instanceData_[frameIndex][i].color = inst.color;
    }
}

void Line3DBatch::SyncBeforeDraw() {
    if (isDirty_) {
        BuildInstanceBuffer();
    }
}

void Line3DBatch::Draw() {
    if (activeCount_ == 0) {
        return;
    }
    // GPU インスタンスバッファと定数バッファを最新化し、インスタンシング描画を要求する
    BuildInstanceBuffer();
    baseLineResource_->SyncBeforeDraw();
    drawManager_->SubmitLineInstanced(baseLineResource_.get(), GetInstancingSrvHandleGPU(), GetInstanceCountU32(),
                                      depthWrite_);
}

void Line3DBatch::CreateOrResizeInstanceBuffer(uint32_t instanceCount) {
    if (instanceCount == 0) {
        return;
    }
    uint32_t frameIndex = dx_->GetFrameIndex();

    // 容量不足時はアップロードヒープ上の構造化バッファを再確保し、永続マップと SRV を更新する
    if (instanceCount > instanceCapacity_[frameIndex]) {
        if (instanceBuffer_[frameIndex]) {
            instanceBuffer_[frameIndex]->Unmap(0, nullptr);
            instanceData_[frameIndex] = nullptr;
            instanceBuffer_[frameIndex].Reset();
        }
        instanceCapacity_[frameIndex] = instanceCount;

        D3D12_HEAP_PROPERTIES heapProps{};
        heapProps.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC resDesc{};
        resDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        resDesc.Width = sizeof(InstanceData) * instanceCapacity_[frameIndex];
        resDesc.Height = 1;
        resDesc.DepthOrArraySize = 1;
        resDesc.MipLevels = 1;
        resDesc.SampleDesc.Count = 1;
        resDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

        HRESULT hr = dx_->GetDevice()->CreateCommittedResource(
            &heapProps, D3D12_HEAP_FLAG_NONE, &resDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
            IID_PPV_ARGS(instanceBuffer_[frameIndex].ReleaseAndGetAddressOf()));
        if (FAILED(hr)) {
            instanceBuffer_[frameIndex].Reset();
            instanceCapacity_[frameIndex] = 0;
            return;
        }

        hr = instanceBuffer_[frameIndex]->Map(0, nullptr, reinterpret_cast<void**>(&instanceData_[frameIndex]));
        if (!IRUFEMI_CHECK_HR(hr, "Line3DBatch: Failed to map instanceBuffer_")) {
            instanceData_[frameIndex] = nullptr;
            instanceBuffer_[frameIndex].Reset();
            instanceCapacity_[frameIndex] = 0;
            return;
        }
        EnsureInstancingSRV();
    }
}

void Line3DBatch::EnsureInstancingSRV() {
    if (!dx_ || !srvAllocator_) {
        return;
    }
    uint32_t frameIndex = dx_->GetFrameIndex();
    lastUpdateFrameIndex_ = frameIndex;
    if (!instanceBuffer_[frameIndex]) {
        return;
    }

    // 未確保なら SRV スロットを確保し、現在のバッファ容量で構造化バッファ SRV を作成する
    if (instancingSrvIndex_[frameIndex] == UINT32_MAX) {
        const uint32_t allocated = srvAllocator_->Allocate();
        if (allocated == DescriptorPool::kInvalid) {
            return;
        }
        instancingSrvIndex_[frameIndex] = allocated;
        instancingSrvCPU_[frameIndex] = srvAllocator_->GetCPUHandle(instancingSrvIndex_[frameIndex]);
        instancingSrvGPU_[frameIndex] = srvAllocator_->GetGPUHandle(instancingSrvIndex_[frameIndex]);
    }

    D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = DXGI_FORMAT_UNKNOWN;
    srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
    srvDesc.Buffer.FirstElement = 0;
    srvDesc.Buffer.NumElements = instanceCapacity_[frameIndex];
    srvDesc.Buffer.StructureByteStride = sizeof(InstanceData);
    srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;

    dx_->GetDevice()->CreateShaderResourceView(instanceBuffer_[frameIndex].Get(), &srvDesc,
                                               instancingSrvCPU_[frameIndex]);
}

} // namespace Irufemi