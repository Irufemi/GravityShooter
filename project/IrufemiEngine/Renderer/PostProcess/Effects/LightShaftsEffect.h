#pragma once

#include "Renderer/PostProcess/Effects/IPostProcessEffect.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"
#include "Renderer/PostProcess/PostProcessParams.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include <d3d12.h>
#include <wrl/client.h>

namespace Irufemi {

class DirectXCommon;

/**
 * @class LightShaftsEffect
 * @brief ゴッドレイ（光の筋）エフェクト（抽出 ➔ ラジアルブラー ➔ 加算合成）
 * @details 自身の定数バッファおよび専用パイプラインステートを自己管理する自律型エフェクト
 */
class LightShaftsEffect : public IPostProcessEffect {
public:
    /// @brief コンストラクタ・デストラクタ
    LightShaftsEffect() = default;
    ~LightShaftsEffect() override = default;

    /// @brief 対応するポストプロセスモードを取得する
    /// @return PostProcessMode::LightShafts
    PostProcessMode GetMode() const {
        return PostProcessMode::LightShafts;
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

    /// @brief 抽出・ラジアルブラー用一時リソースを RenderGraphBuilder へ申告する
    void DeclareResources(RenderGraphBuilder& builder, const D3D12_RESOURCE_DESC& baseDesc) override;
    /// @brief RenderGraph から確保済み一時リソースを解決する
    void ResolveResources(RenderGraph* renderGraph) override;
    /// @brief ライトシャフトパラメータを初期値へリセットする
    void Reset() override {
        SetParams(LightShaftsParams{});
    }
    /// @brief ライトシャフトエフェクトの描画コマンドを発行する
    void Render(const PostProcessRenderContext& context) override;
    /// @brief ライトシャフトの各サブパスを RenderGraph へ登録する
    void PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager, TransientResourceHandle inputHandle,
                        TransientResourceHandle outputHandle, bool writeToScreen) override;

    /// @brief ライトシャフトパラメータの取得・編集・設定を行う
    LightShaftsParams& EditParams() {
        return params_;
    }
    const LightShaftsParams& GetParams() const {
        return params_;
    }
    void SetParams(const LightShaftsParams& params);

    /// @brief 高輝度抽出用PSOを取得する
    ID3D12PipelineState* GetExtractPSO() const {
        return extractPSO_.Get();
    }
    /// @brief ラジアルブラー用PSOを取得する
    ID3D12PipelineState* GetRadialBlurPSO() const {
        return radialBlurPSO_.Get();
    }
    /// @brief 中間合成用PSOを取得する
    ID3D12PipelineState* GetCombinePSO() const {
        return combinePSO_.Get();
    }
    /// @brief 最終画面出力合成用PSOを取得する
    ID3D12PipelineState* GetFinalCombinePSO() const {
        return finalCombinePSO_.Get();
    }
    /// @brief 現在フレームの定数バッファGPU仮想アドレスを取得する
    /// @return GPU仮想アドレス（未初期化時は0）
    D3D12_GPU_VIRTUAL_ADDRESS GetConstantBufferAddress() const {
        if (!dxCommon_ || !constantBuffer_.IsInitialized()) {
            return 0;
        }
        return constantBuffer_.GetGPUVirtualAddress(dxCommon_->GetFrameIndex());
    }

private:
    DirectXCommon* dxCommon_ = nullptr;
    LightShaftsParams params_{};
    ConstantBuffer<LightShaftsParams> constantBuffer_;

    Microsoft::WRL::ComPtr<ID3D12PipelineState> extractPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> radialBlurPSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> combinePSO_;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> finalCombinePSO_;

    TransientResourceHandle lsExtractHandle_ = kInvalidHandle;
    TransientResourceHandle lsBlurHandle_ = kInvalidHandle;
    RenderTexture* lsExtract_ = nullptr;
    RenderTexture* lsBlur_ = nullptr;
};

} // namespace Irufemi
