#pragma once

#include "Renderer/Pipeline/RenderGraph/RenderGraph.h"
#include <cstdint>
#include <string>
#include <vector>

namespace Irufemi {

/**
 * @struct BenchmarkConfig
 * @brief ベンチマーク自動実行の制御パラメータ
 */
struct BenchmarkConfig {
    uint32_t warmupFrames = 60;                 ///< 計測から除外するウォームアップフレーム数
    uint32_t measureFrames = 300;               ///< 目標の本計測フレーム数
    uint32_t minMeasureFrames = 30;             ///< 極低FPS時でも最低限確保する計測フレーム数
    double maxMeasureSeconds = 10.0;            ///< 1ケースあたりの最大計測時間（秒）
    bool uncapped = true;                       ///< true の場合 VSync / 60FPS制限を一時解除して上限性能を計測
    bool autoExitOnComplete = false;            ///< 完了時にエンジンへ終了要求（RequestQuit）を送るか
    bool captureTracePerCase = false;           ///< true の場合ケースごとに CpuProfiler の Perfetto JSON も出力
    std::string outputDir;                      ///< 出力先ディレクトリ（空文字時は FileSystem::GetLogPath()）
    std::string reportFilePrefix = "benchmark"; ///< 出力ファイル名の接頭辞
};

/**
 * @struct BenchmarkEnvironmentInfo
 * @brief レポートヘッダーへ自動刻印する計測環境メタデータ
 */
struct BenchmarkEnvironmentInfo {
    std::string cpuBrand = "Unknown CPU";
    std::string gpuName = "Unknown GPU";
    uint64_t dedicatedVramMB = 0;
    uint32_t resolutionWidth = 0;
    uint32_t resolutionHeight = 0;
    std::string buildConfig = "Unknown";
    bool uncappedMode = true;
    std::string timestamp;
};

/**
 * @struct BenchmarkFrameSample
 * @brief 1フレーム分の計測生データ
 */
struct BenchmarkFrameSample {
    double frameTimeMs = 0.0; ///< 実フレーム時間（ms）
    double cpuTimeMs = 0.0;   ///< GPU待ちを除いた純粋CPU処理時間（ms）
    double gpuTimeMs = 0.0;   ///< D3D12タイムスタンプ計測によるGPU処理時間（ms）
};

/**
 * @struct BenchmarkMetricStats
 * @brief 単一メトリクスに対する統計集計値
 */
struct BenchmarkMetricStats {
    double avg = 0.0;    ///< 平均値
    double median = 0.0; ///< 中央値（P50）
    double p95 = 0.0;    ///< 95パーセンタイル
    double p99 = 0.0;    ///< 99パーセンタイル
    double minVal = 0.0; ///< 最小値
    double maxVal = 0.0; ///< 最大値
};

/**
 * @struct BenchmarkCaseResult
 * @brief 1ベンチマークケースの完了後統計結果
 */
struct BenchmarkCaseResult {
    std::string caseName;
    std::string category;
    uint32_t objectCount = 0;
    uint32_t measuredFrames = 0;
    double elapsedSeconds = 0.0;

    BenchmarkMetricStats frameTimeMs{};
    BenchmarkMetricStats cpuTimeMs{};
    BenchmarkMetricStats gpuTimeMs{};
    double avgFps = 0.0;
    double onePercentLowFps = 0.0;

    // RenderGraph / VRAM エイリアシング統計
    RenderGraphFrameStats renderGraphStats{};
    std::string notes;
};

} // namespace Irufemi
