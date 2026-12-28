#pragma once

#include "Renderer/Pipeline/RenderGraph/IRenderPass.h"

namespace Irufemi {

/**
 * @class FogPass
 * @brief 不透明オブジェクト描画後に大気・距離フォグを合成する独立レンダーパス
 * @details 深度バッファを参照し、全画面三角形のピクセルシェーダー（Fog.PS.hlsl）で
 *          シーン深度に応じたフォグカラーをメインレンダーターゲットにアルファ合成します。
 */
class FogPass : public IRenderPass {
public:
    /// @brief コンストラクタ・デストラクタ
    FogPass() = default;
    ~FogPass() override = default;

    /**
     * @brief パスのセットアップ処理（深度SRVおよびメインRTのステート登録）
     * @param[in,out] builder リソース使用状態を記録するビルダー
     * @param[in] rc 描画コンテキスト
     */
    void Setup(RenderGraphBuilder& builder, const RenderContext& rc) override;
    /**
     * @brief パスの実行処理（大気・距離フォグの全画面合成）
     * @param[in] rc 描画コンテキスト
     */
    void Execute(const RenderContext& rc) override;
};

} // namespace Irufemi
