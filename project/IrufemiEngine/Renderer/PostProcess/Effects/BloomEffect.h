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
    /// @brief コンストラクタ・デストラクタ
    BloomEffect() = default;
    ~BloomEffect() override = default;

    /// @brief 対応するポストプロセスモードを取得する
    /// @return PostProcessMode::Bloom
    PostProcessMode GetMode() const {
        return PostProcessMode::Bloom;
    }

    /// @brief 独立パス要求の有無を返す
    /// @return 常に true
    bool RequiresSeparatePass() const override {
        return true;
    }

    /**
     * @brief 専用パイプラインステートおよび定数バッファの初期化
     */
    void Initialize(ID3D12Device* device, DirectXCommon* dxCommon, ID3D12RootSignature* rootSig,
                    D3D12_SHADER_BYTECODE vsBytecode, DXGI_FORMAT rtvFormat);

    /// @brief 抽出・ブラー用の一時リソースを RenderGraphBuilder へ申告する
    void DeclareResources(RenderGraphBuilder& builder, const D3D12_RESOURCE_DESC& baseDesc) override;
    /// @brief RenderGraph から確保済み一時リソースを解決する
    void ResolveResources(RenderGraph* renderGraph) override;
    /// @brief ブルームパラメータを初期値へリセットする
    void Reset() override {
        SetParams(BloomParams{});
    }
    /// @brief ブルームエフェクトの描画コマンドを発行する
    void Render(const PostProcessRenderContext& context) override;
    /// @brief ブルームの各サブパスを RenderGraph へ登録する
    void PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager, TransientResourceHandle inputHandle,
                        TransientResourceHandle outputHandle, bool writeToScreen) override;

    /// @brief ブルームパラメータの取得・編集・設定を行う
    BloomParams& EditParams() {
        return params_;
    }
    const BloomParams& GetParams() const {
        return params_;
    }
    void SetParams(const BloomParams& params);

    /// @brief 高輝度抽出用PSOを取得する
    ID3D12PipelineState* GetExtractPSO() const {
        return extractPSO_.Get();
    }
    /// @brief ブラー用PSO（水平・垂直）を取得する
    ID3D12PipelineState* GetBlurPSO() const {
        return blurPSO_.Get();
    }
    ID3D12PipelineState* GetBlurHPSO() const {
        return blurPSO_.Get();
    }
    ID3D12PipelineState* GetBlurVPSO() const {
        return blurPSO_.Get();
    }
    /// @brief 中間合成用PSOを取得する
    ID3D12PipelineState* GetCombinePSO() const {
        return combinePSO_.Get();
    }
    /// @brief 最終画面出力合成用PSOを取得する
    ID3D12PipelineState* GetFinalCombinePSO() const {
        return finalCombinePSO_.Get();
    }
    /// @brief 指定スロットの定数バッファGPU仮想アドレスを取得する
    /// @param[in] slot スロット番号（0: Extract/Combine, 1: BlurH, 2: BlurV）
    /// @return GPU仮想アドレス（未初期化時は0）
    D3D12_GPU_VIRTUAL_ADDRESS GetConstantBufferAddress(size_t slot = 0) const {
        if (!dxCommon_ || slot >= constantBuffers_.size() || !constantBuffers_[slot].IsInitialized()) {
            return 0;
        }
        return constantBuffers_[slot].GetGPUVirtualAddress(dxCommon_->GetFrameIndex());
    }

private:
    /// @brief 指定フレームインデックス用の定数バッファ群を同期する
    /// @param[in] frameIndex フレームインデックス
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
