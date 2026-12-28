#pragma once

#include "Renderer/Pipeline/RenderGraph/IRenderPass.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"

namespace Irufemi {

/**
 * @class PostProcessCopyPass
 * @brief メインレンダーテクスチャをポストプロセス入力用の一時テクスチャへ安全に複製するパス
 * @details RenderGraph のステート自動追跡により、COPY_SOURCE / COPY_DEST のバリアを手動発行なしで実行します。
 */
class PostProcessCopyPass : public IRenderPass {
public:
    /**
     * @brief コンストラクタ
     * @param[in] targetName 複製先一時テクスチャの識別名
     * @param[in] dstHandle 既存の複製先ハンドル（未指定時はSetup内で確保）
     */
    explicit PostProcessCopyPass(const std::string& targetName = "PP_Src",
                                 TransientResourceHandle dstHandle = kInvalidHandle);
    /// @brief デストラクタ
    ~PostProcessCopyPass() override = default;

    /**
     * @brief パスのセットアップ処理（コピー元・コピー先のステート登録）
     * @param[in,out] builder リソース使用状態を記録するビルダー
     * @param[in] rc 描画コンテキスト
     */
    void Setup(RenderGraphBuilder& builder, const RenderContext& rc) override;
    /**
     * @brief パスの実行処理（レンダーテクスチャのコピー発行）
     * @param[in] rc 描画コンテキスト
     */
    void Execute(const RenderContext& rc) override;

    /// @brief 出力先一時リソースのハンドルを取得する
    /// @return 複製先一時テクスチャのハンドル
    TransientResourceHandle GetOutputHandle() const {
        return dstHandle_;
    }

private:
    std::string targetName_;
    TransientResourceHandle dstHandle_ = kInvalidHandle;
};

} // namespace Irufemi
