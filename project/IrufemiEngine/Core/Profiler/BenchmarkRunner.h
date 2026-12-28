#pragma once

#include "Core/Profiler/BenchmarkTypes.h"
#include "Core/Profiler/IBenchmarkCase.h"
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace Irufemi {

class IrufemiEngine;
class BaseScene;

/**
 * @class BenchmarkRunner
 * @brief 複数の IBenchmarkCase を決定論的・無人自動で実行し、統計レポートを生成するハーネスクラス
 * @details ウォームアップ除外、P99（1% Low）を含む統計集計、ケース間のGPU完全同期、
 *          VSync/FPS制限の一時解除と安全な復元、CPU/GPU環境メタデータの自動刻印、
 *          および CSV / Markdown 表への自動書き出しを担います。
 */
class BenchmarkRunner {
public:
    /**
     * @enum State
     * @brief ベンチマーク実行ステート
     */
    enum class State {
        Idle,        ///< 待機中（未開始）
        Warmup,      ///< ウォームアップフレーム消化中
        Measuring,   ///< 本計測フレーム収集中
        AllCompleted ///< 全ケース完了・レポート書き出し済み
    };

    /// @brief コンストラクタ・デストラクタ
    BenchmarkRunner() = default;
    ~BenchmarkRunner();

    BenchmarkRunner(const BenchmarkRunner&) = delete;
    BenchmarkRunner& operator=(const BenchmarkRunner&) = delete;

    /**
     * @brief ベンチマークケースをキューへ追加する
     * @param[in] benchCase 追加するケース（所有権を移譲）
     */
    void AddCase(std::unique_ptr<IBenchmarkCase> benchCase);

    /**
     * @brief 登録済み全ケースの自動実行を開始する
     * @param[in] engine エンジン本体
     * @param[in] scene 所属する隔離ベンチマークシーン
     * @param[in] config 計測パラメータ設定
     */
    void Start(IrufemiEngine* engine, BaseScene* scene, const BenchmarkConfig& config);

    /**
     * @brief 毎フレーム呼び出し、現在のケース更新およびフレームサンプル収集を進める
     * @param[in] deltaTime フレーム経過時間（秒）
     */
    void Update(float deltaTime);

    /**
     * @brief 現在アクティブなケースの追加描画を呼び出す
     */
    void Draw();

    /**
     * @brief 実行中のケースを安全に停止・破棄し、VSync/FPS設定を元へ復元する
     */
    void Stop();

    /** @brief 現在の実行ステートを取得する */
    State GetState() const {
        return state_;
    }

    /** @brief 全ケースが完了したか判定する */
    bool IsCompleted() const {
        return state_ == State::AllCompleted;
    }

    /** @brief 計測結果一覧を取得する */
    const std::vector<BenchmarkCaseResult>& GetResults() const {
        return results_;
    }

    /** @brief 取得済みの計測環境メタデータを取得する */
    const BenchmarkEnvironmentInfo& GetEnvironmentInfo() const {
        return envInfo_;
    }

    /** @brief 直近書き出した Markdown レポートのパスを取得する */
    const std::string& GetLastMarkdownPath() const {
        return lastMarkdownPath_;
    }

    /** @brief 直近書き出した CSV レポートのパスを取得する */
    const std::string& GetLastCsvPath() const {
        return lastCsvPath_;
    }

    /** @brief 現在の進捗サマリー文字列を取得する（ウィンドウタイトル・ログ表示用） */
    std::string GetProgressSummary() const;

private:
    /// @brief 現在のベンチマークケースを開始する
    void BeginCurrentCase();
    /// @brief 現在のベンチマークケースを終了し統計を集計する
    void FinishCurrentCase();
    /// @brief 全ケース完了後のレポート出力および後処理を行う
    void FinalizeAllCases();
    /// @brief GPU 完了同期とケース間のクリーンアップを行う
    void SyncGpuAndCleanup();
    /// @brief 退避した VSync / FPS 設定を元へ復元する
    void RestoreDisplaySettings();

    /// @brief 実行環境の CPU / GPU / 解像度メタデータを収集する
    BenchmarkEnvironmentInfo CollectEnvironmentInfo() const;
    /// @brief CPU ブランド文字列を取得する
    static std::string DetectCpuBrandString();
    /// @brief ビルド構成名（Debug / Release 等）を取得する
    static std::string GetBuildConfigName();
    /// @brief 現在時刻のタイムスタンプ文字列を生成する
    static std::string GetCurrentTimestampString();
    /// @brief 計測値配列から平均・中央値・パーセンタイル等の統計を算出する
    static BenchmarkMetricStats ComputeStats(std::vector<double> values);
    /// @brief ソート済み配列から指定比率のパーセンタイル値を取得する
    static double PercentileSorted(const std::vector<double>& sorted, double ratio);

    /// @brief 計測結果を CSV レポートとして書き出す
    bool WriteCsvReport(const std::string& filepath) const;
    /// @brief 計測結果を Markdown レポートとして書き出す
    bool WriteMarkdownReport(const std::string& filepath) const;

    IrufemiEngine* engine_ = nullptr;
    BaseScene* scene_ = nullptr;
    BenchmarkConfig config_{};
    BenchmarkEnvironmentInfo envInfo_{};

    std::vector<std::unique_ptr<IBenchmarkCase>> cases_;
    std::vector<BenchmarkCaseResult> results_;
    std::vector<BenchmarkFrameSample> currentSamples_;

    State state_ = State::Idle;
    size_t currentCaseIndex_ = 0;
    uint32_t warmupCounter_ = 0;
    std::chrono::steady_clock::time_point caseMeasureStartTime_{};
    RenderGraphFrameStats lastCapturedRgStats_{};

    // 元の表示設定退避用（CVarを汚さず直接復元するため）
    bool settingsOverridden_ = false;
    bool prevVSyncEnabled_ = true;
    bool prevFpsCapEnabled_ = true;

    std::string lastMarkdownPath_;
    std::string lastCsvPath_;
};

} // namespace Irufemi
