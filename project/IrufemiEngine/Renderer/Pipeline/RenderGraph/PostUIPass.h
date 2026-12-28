#pragma once
#include "Renderer/Pipeline/RenderGraph/IRenderPass.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"

namespace Irufemi {

/**
 * @class PostUIPass
 * @brief UI描画後のポストプロセス処理（画面遷移暗転フェード等のオーバーレイ）を実行するパス
 */
class PostUIPass : public IRenderPass {
public:
    /// @brief コンストラクタ・デストラクタ
    PostUIPass() = default;
    ~PostUIPass() override = default;

    /**
     * @brief パスのセットアップ処理
     * @param[in,out] builder リソースの使用状態を記録するビルダー
     * @param[in] rc 描画コンテキスト
     */
    void Setup(RenderGraphBuilder& builder, const RenderContext& rc) override;

    /**
     * @brief パスの実行処理（画面遷移フェード等の描画）
     * @param[in] rc 描画コンテキスト
     */
    void Execute(const RenderContext& rc) override;
};

} // namespace Irufemi
