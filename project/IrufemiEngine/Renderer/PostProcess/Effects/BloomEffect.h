#pragma once

#include "Renderer/PostProcess/Effects/IPostProcessEffect.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"
#include "Renderer/PostProcess/PostProcessParams.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include <array>
#include <d3d12.h>
#include <wrl/client.h>

namespace Irufemi {

class DirectXCommon;

/**
 * @class BloomEffect
 * @brief ブルームエフェクト（高輝度抽出 ➔ ガウスブラー水平/垂直 ➔ 加算合成）
 * @details 自身の定数バッファおよび専用パイプラインステートを自己管理する自律型エフェクト
 */
class BloomEffect : public IPostProcessEffect {
public:
    BloomEffect() = default;
    ~BloomEffect() override = default;

    PostProcessMode GetMode() const {
        return PostProcessMode::Bloom;
    }

    bool RequiresSeparatePass() const override {
        return true;
    }

    /**
     * @brief 専用パイプラインステートおよび定数バッファの初期化
     */
    void Initialize(ID3D12Device* device, DirectXCommon* dxCommon, ID3D12RootSignature* rootSig,
                    D3D12_SHADER_BYTECODE vsBytecode, DXGI_FORMAT rtvFormat);

    void DeclareResources(RenderGraphBuilder& builder, const D3D12_RESOURCE_DESC& baseDesc) override;
    void ResolveResources(RenderGraph* renderGraph) override;
    void Reset() override {
        SetParams(BloomParams{});
    }
    void Render(const PostProcessRenderContext& context) override;
    void PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager, TransientResourceHandle inputHandle,
                        TransientResourceHandle outputHandle, bool writeToScreen) override;

    BloomParams& EditParams() {
        return params_;
    }
    const BloomParams& GetParams() const {
        return params_;
    }
    void SetParams(const BloomParams& params);

    ID3D12PipelineState* GetExtractPSO() const {
        return extractPSO_.Get();
    }
    ID3D12PipelineState* GetBlurPSO() const {
        return blurPSO_.Get();
    }
    ID3D12PipelineState* GetBlurHPSO() const {
        return blurPSO_.Get();
    }
    ID3D12PipelineState* GetBlurVPSO() const {
        return blurPSO_.Get();
    }
    ID3D12PipelineState* GetCombinePSO() const {
        return combinePSO_.Get();
    }
    ID3D12PipelineState* GetFinalCombinePSO() const {
        return finalCombinePSO_.Get();
    }
    D3D12_GPU_VIRTUAL_ADDRESS GetConstantBufferAddress(size_t slot = 0) const {
        if (!dxCommon_ || slot >= constantBuffers_.size() || !constantBuffers_[slot].IsInitialized()) {
            return 0;
        }
        return constantBuffers_[slot].GetGPUVirtualAddress(dxCommon_->GetFrameIndex());
    }

private:
    void SyncConstantBuffersForFrame(uint32_t frameIndex);

    DirectXCommon* dxCommon_ = nullptr;
    BloomParams params_{};
    // 0: Extract / Combine, 1: BlurH (水平), 2: BlurV (垂直)
    std::array<ConstantBuffer<BloomParams>, 3> constantBuffers_;

    Microsoft::WRL::ComPtr<ID3D12PipelineState> extractPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> blurPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> combinePSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> finalCombinePSO_;

    TransientResourceHandle extractHandle_ = kInvalidHandle;
    TransientResourceHandle blurHandle_ = kInvalidHandle;
    RenderTexture* extractTex_ = nullptr;
    RenderTexture* blurTex_ = nullptr;
};

} // namespace Irufemi
