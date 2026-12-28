#pragma once

#include "Renderer/Pipeline/RenderGraph/IRenderPass.h"
#include <functional>
#include <string>
#include <utility>

namespace Irufemi {

/**
 * @class LambdaRenderPass
 * @brief ラムダ式で Setup と Execute をインライン記述できる軽量 RenderPass
 * @details Unreal Engine RDG の AddPass と同様の柔軟なパス定義を実現します。
 */
class LambdaRenderPass : public IRenderPass {
public:
    using SetupFunc = std::function<void(RenderGraphBuilder&, const RenderContext&)>;
    using ExecuteFunc = std::function<void(const RenderContext&)>;

    /**
     * @brief コンストラクタ
     * @param[in] name パス名
     * @param[in] setup セットアップ処理ラムダ
     * @param[in] execute 実行処理ラムダ
     */
    LambdaRenderPass(std::string name, SetupFunc setup, ExecuteFunc execute)
        : name_(std::move(name)), setup_(std::move(setup)), execute_(std::move(execute)) {}

    /// @brief デストラクタ
    ~LambdaRenderPass() override = default;

    /// @brief パスのセットアップ処理を実行する
    /// @param[in,out] builder リソース使用状態を記録するビルダー
    /// @param[in] rc 描画コンテキスト
    void Setup(RenderGraphBuilder& builder, const RenderContext& rc) override {
        if (setup_) {
            setup_(builder, rc);
        }
    }

    /// @brief パスの描画処理を実行する
    /// @param[in] rc 描画コンテキスト
    void Execute(const RenderContext& rc) override {
        if (execute_) {
            execute_(rc);
        }
    }

    /// @brief パス名を取得する
    /// @return パス名文字列への参照
    const std::string& GetName() const {
        return name_;
    }

    /// @brief プロファイラ・デバッグ表示用のパス名を取得する
    /// @return パス名（ヌル終端文字列）
    const char* GetPassName() const override {
        return name_.c_str();
    }

private:
    std::string name_;
    SetupFunc setup_;
    ExecuteFunc execute_;
};

} // namespace Irufemi
