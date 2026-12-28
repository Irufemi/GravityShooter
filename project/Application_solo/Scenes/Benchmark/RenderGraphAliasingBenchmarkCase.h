#pragma once

#include "Core/Profiler/IBenchmarkCase.h"
#include "Renderer/PostProcess/PostProcessHandle.h"
#include "Scenes/Benchmark/GpuDrivenVirtualEntityBenchmarkCase.h"
#include <memory>
#include <vector>

/**
 * @class RenderGraphAliasingBenchmarkCase
 * @brief RenderGraph の多重重力ポストプロセス実行時の VRAM
 * エイリアシング削減率および動的パスカリング効果を計測するケース
 * @details 既存の PostProcessManager::ActivateScoped（RAII）を用いて重力歪み・Bloom・DoF・ToneMapping を
 *          安全に有効化・復元し、OFF vs ON でのパス数・バリア数・一時リソースVRAM削減率を計測します。
 */
class RenderGraphAliasingBenchmarkCase : public Irufemi::IBenchmarkCase {
public:
    /**
     * @brief コンストラクタ
     * @param[in] enableHeavyPostProcess true で多重重力ポストプロセス群を有効化、false
     * で完全OFF（動的パスカリング確認）
     * @param[in] objectCount 背景として描画するガレキ数（既定: 1000）
     */
    explicit RenderGraphAliasingBenchmarkCase(bool enableHeavyPostProcess, uint32_t objectCount = 1000);
    /// @brief デストラクタ
    ~RenderGraphAliasingBenchmarkCase() override = default;

    /// @brief ベンチマークケース名を取得する
    /// @return ケース名文字列
    std::string GetName() const override;
    /// @brief ベンチマークカテゴリ名を取得する
    /// @return カテゴリ名文字列
    std::string GetCategory() const override {
        return "RenderGraph";
    }
    /// @brief 計測対象の背景オブジェクト総数を取得する
    /// @return オブジェクト総数
    uint32_t GetObjectCount() const override {
        return objectCount_;
    }

    /// @brief ベンチマーク実行前の背景シーン構築とポストプロセス有効化を行う
    /// @param engine エンジン本体ポインタ
    /// @param scene 対象シーンポインタ
    void Setup(Irufemi::IrufemiEngine* engine, Irufemi::BaseScene* scene) override;
    /// @brief 毎フレームの背景更新を行う
    /// @param deltaTime デルタタイム（秒）
    void Update(float deltaTime) override;
    /// @brief 描画処理を行う
    void Draw() override;
    /// @brief 計測終了後のポストプロセス解除とクリーンアップを行う
    void Teardown() override;
    /// @brief レポート出力用の補足説明を取得する
    /// @return 補足説明文字列
    std::string GetNotes() const override;

private:
    bool enableHeavyPostProcess_ = true;
    uint32_t objectCount_ = 1000;
    Irufemi::IrufemiEngine* engine_ = nullptr;
    std::unique_ptr<GpuDrivenVirtualEntityBenchmarkCase> sceneContent_;
    std::vector<Irufemi::ScopedEffectHandle> effectHandles_;
};
