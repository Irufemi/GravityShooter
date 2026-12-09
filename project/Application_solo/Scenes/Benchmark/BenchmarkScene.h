#pragma once

#include "Core/Profiler/BenchmarkRunner.h"
#include "Core/Profiler/BenchmarkTypes.h"
#include "Framework/Scene/BaseScene.h"

/**
 * @class BenchmarkScene
 * @brief 本番ゲームシーンから完全隔離された Release 実稼働 A/B ベンチマーク専用シーン
 * @details 固定カメラ・固定ライト・決定論的シード配置のもとで、旧実装（Baseline）と現行実装（Optimized）、
 *          および RenderGraph メモリエイリアシング統計を自動計測し、CSV / Markdown レポートを出力します。
 */
class BenchmarkScene : public Irufemi::BaseScene {
public:
    BenchmarkScene() = default;
    ~BenchmarkScene() override;

    /**
     * @brief 次回起動される BenchmarkScene に適用する設定を登録する（CLI引数・コンソールコマンド連携用）
     * @param[in] config ベンチマーク設定
     */
    static void ConfigureNextRun(const Irufemi::BenchmarkConfig& config);

    /**
     * @brief 登録されている次回実行設定を取得する
     * @return ベンチマーク設定
     */
    static const Irufemi::BenchmarkConfig& GetConfiguredRun();

    void Initialize(Irufemi::IrufemiEngine* engine) override;
    void Update() override;
    void Draw() override;
    void Finalize() override;

private:
    void SetupFixedCameraAndLighting();
    void RegisterDefaultSuite();

    Irufemi::BenchmarkRunner runner_;
    static Irufemi::BenchmarkConfig nextConfig_;
};
