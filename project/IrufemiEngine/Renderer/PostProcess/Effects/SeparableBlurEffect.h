#pragma once

#include "Renderer/PostProcess/Effects/IPostProcessEffect.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"

namespace Irufemi {

/**
 * @class SeparableBlurEffect
 * @brief 分離可能ブラーエフェクト（平滑化およびガウスぼかしの水平/垂直2パス処理）
 */
class SeparableBlurEffect : public IPostProcessEffect {
public:
    /// @brief コンストラクタ・デストラクタ
    /// @param[in] mode 適用するブラーモード（Smoothing または GaussianFilter）
    explicit SeparableBlurEffect(PostProcessManager::Mode mode);
    ~SeparableBlurEffect() override = default;

    /// @brief 独立パス要求の有無を返す
    /// @return 常に true
    bool RequiresSeparatePass() const override {
        return true;
    }
    /// @brief 中間ブラー用一時リソースを RenderGraphBuilder へ申告する
    void DeclareResources(RenderGraphBuilder& builder, const D3D12_RESOURCE_DESC& baseDesc) override;
    /// @brief RenderGraph から確保済み一時リソースを解決する
    void ResolveResources(RenderGraph* renderGraph) override;
    /// @brief 水平・垂直2パスブラーの描画コマンドを発行する
    void Render(const PostProcessRenderContext& context) override;
    /// @brief 水平・垂直ブラーの各サブパスを RenderGraph へ登録する
    void PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager, TransientResourceHandle inputHandle,
                        TransientResourceHandle outputHandle, bool writeToScreen) override;

private:
    PostProcessManager::Mode mode_;
    TransientResourceHandle blurIntermediateHandle_ = kInvalidHandle;
    RenderTexture* blurIntermediateTex_ = nullptr;
};

} // namespace Irufemi
