#include "Core/Profiler/BenchmarkRunner.h"
#include <cstdint>
#include "Core/Profiler/CpuProfiler.h"
#include "Core/Profiler/GpuProfiler.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/FileSystem.h"
#include "Core/Utility/Log.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/FrameRateController.h"
#include "Renderer/DrawManager.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraph.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <intrin.h>
#include <iostream>
#include <numeric>
#include <sstream>

namespace Irufemi {

BenchmarkRunner::~BenchmarkRunner() {
    Stop();
}

void BenchmarkRunner::AddCase(std::unique_ptr<IBenchmarkCase> benchCase) {
    if (benchCase) {
        cases_.push_back(std::move(benchCase));
    }
}

void BenchmarkRunner::Start(IrufemiEngine* engine, BaseScene* scene, const BenchmarkConfig& config) {
    // 既存の実行状態と計測バッファを初期化
    Stop();

    engine_ = engine;
    scene_ = scene;
    config_ = config;
    results_.clear();
    currentSamples_.clear();
    currentCaseIndex_ = 0;
    warmupCounter_ = 0;

    if (!engine_ || !scene_ || cases_.empty()) {
        state_ = State::AllCompleted;
        return;
    }

    // 元の VSync / FPS制限設定を退避（CVarは書き換えずユーザー設定ファイルを保護）
    if (auto* drawMgr = engine_->GetDrawManager()) {
        prevVSyncEnabled_ = drawMgr->IsVSyncEnabled();
    }
    if (auto* dx = engine_->GetDirectXCommon()) {
        if (auto* fpsCtrl = dx->GetFPSController()) {
            prevFpsCapEnabled_ = fpsCtrl->IsEnabled();
        }
    }

    // 計測モード（無制限 / 60FPS固定）に合わせて VSync と FPS キャップを切り替え
    settingsOverridden_ = true;
    if (config_.uncapped) {
        engine_->SetVSync(false);
        if (auto* dx = engine_->GetDirectXCommon()) {
            if (auto* fpsCtrl = dx->GetFPSController()) {
                fpsCtrl->SetEnabled(false);
            }
        }
    } else {
        engine_->SetVSync(true);
        if (auto* dx = engine_->GetDirectXCommon()) {
            if (auto* fpsCtrl = dx->GetFPSController()) {
                fpsCtrl->SetEnabled(true);
            }
        }
    }

    // 環境情報を収集し、最初のベンチマークケースを開始
    envInfo_ = CollectEnvironmentInfo();

    Log::OutPutLog(std::cout, "[BenchmarkRunner] Suite started (" + std::to_string(cases_.size()) +
                                  " cases, Mode: " + (config_.uncapped ? "Uncapped" : "60FPS Capped") + ")\n");

    BeginCurrentCase();
}

void BenchmarkRunner::Update(float deltaTime) {
    // 隔離ベンチマークの進行ステートマシン:
    // Warmup（初回シェーダ/キャッシュのゆらぎを除外する助走フレーム）-> Measuring（純粋CPU/GPU/RenderGraph統計の収集）
    // の2段階で実行し、本番 GameScene にベンチ用分岐を一切混ぜずに決定論的 A/B 比較を行う。
    if (state_ == State::Idle || state_ == State::AllCompleted || currentCaseIndex_ >= cases_.size()) {
        return;
    }

    auto& activeCase = cases_[currentCaseIndex_];
    {
        IRUFEMI_PROFILE_CATEGORY("Benchmark", activeCase->GetName() + "::Update");
        activeCase->Update(deltaTime);
    }

    if (state_ == State::Warmup) {
        // 助走フレーム数を消化したら本計測フェーズへ移行
        ++warmupCounter_;
        if (warmupCounter_ >= config_.warmupFrames) {
            state_ = State::Measuring;
            currentSamples_.clear();
            currentSamples_.reserve(config_.measureFrames);
            caseMeasureStartTime_ = std::chrono::steady_clock::now();

            if (config_.captureTracePerCase) {
                CpuProfiler::GetInstance().BeginSession("Bench_" + activeCase->GetName(), config_.outputDir);
            }
        }
        return;
    }

    if (state_ == State::Measuring) {
        // 現フレームの全体・CPU・GPU所要時間と RenderGraph 統計を採取
        BenchmarkFrameSample sample{};
        sample.frameTimeMs = static_cast<double>(engine_->GetRealDeltaTime()) * 1000.0;
        sample.cpuTimeMs = static_cast<double>(engine_->GetPureCpuTimeMs());
        if (auto* dx = engine_->GetDirectXCommon()) {
            if (auto* gpuProf = dx->GetGpuProfiler()) {
                sample.gpuTimeMs = static_cast<double>(gpuProf->GetLastFrameGpuTimeMs());
            }
        }
        currentSamples_.push_back(sample);

        if (auto* drawMgr = engine_->GetDrawManager()) {
            if (auto* rg = drawMgr->GetRenderGraph()) {
                lastCapturedRgStats_ = rg->GetLastFrameStats();
            }
        }

        // 目標フレーム数または最大計測時間への到達を確認し、ケースを完了
        const auto now = std::chrono::steady_clock::now();
        const double elapsedSec = std::chrono::duration<double>(now - caseMeasureStartTime_).count();

        const bool reachedFrameGoal = currentSamples_.size() >= config_.measureFrames;
        const bool reachedTimeLimit =
            (currentSamples_.size() >= config_.minMeasureFrames) && (elapsedSec >= config_.maxMeasureSeconds);

        if (reachedFrameGoal || reachedTimeLimit) {
            FinishCurrentCase();
        }
    }
}

void BenchmarkRunner::Draw() {
    if (state_ == State::Warmup || state_ == State::Measuring) {
        if (currentCaseIndex_ < cases_.size() && cases_[currentCaseIndex_]) {
            cases_[currentCaseIndex_]->Draw();
        }
    }
}

void BenchmarkRunner::Stop() {
    // 実行中の場合はプロファイラ終了とGPU同期を行い、現在のケースを安全に破棄
    if (state_ == State::Warmup || state_ == State::Measuring) {
        if (config_.captureTracePerCase && CpuProfiler::GetInstance().IsSessionActive()) {
            CpuProfiler::GetInstance().EndSession();
        }
        SyncGpuAndCleanup();
        if (currentCaseIndex_ < cases_.size() && cases_[currentCaseIndex_]) {
            cases_[currentCaseIndex_]->Teardown();
        }
        SyncGpuAndCleanup();
    }

    RestoreDisplaySettings();
    state_ = State::Idle;
}

std::string BenchmarkRunner::GetProgressSummary() const {
    if (state_ == State::Idle) {
        return "Benchmark: Idle";
    }
    if (state_ == State::AllCompleted) {
        return "Benchmark: Completed (" + std::to_string(results_.size()) + " cases)";
    }
    if (currentCaseIndex_ >= cases_.size()) {
        return "Benchmark: Finishing...";
    }

    const std::string& name = cases_[currentCaseIndex_]->GetName();
    std::ostringstream oss;
    oss << "Benchmark [" << (currentCaseIndex_ + 1) << "/" << cases_.size() << "] " << name << " - ";
    if (state_ == State::Warmup) {
        oss << "Warmup " << warmupCounter_ << "/" << config_.warmupFrames;
    } else {
        oss << "Measuring " << currentSamples_.size() << "/" << config_.measureFrames;
    }
    return oss.str();
}

void BenchmarkRunner::BeginCurrentCase() {
    if (currentCaseIndex_ >= cases_.size()) {
        FinalizeAllCases();
        return;
    }

    // 前ケースのGPU処理と遅延破棄リソースを確実にフラッシュしてからセットアップ
    SyncGpuAndCleanup();

    auto& activeCase = cases_[currentCaseIndex_];
    Log::OutPutLog(std::cout, "[BenchmarkRunner] Case [" + std::to_string(currentCaseIndex_ + 1) + "/" +
                                  std::to_string(cases_.size()) + "] Setup: " + activeCase->GetName() + "\n");

    activeCase->Setup(engine_, scene_);
    warmupCounter_ = 0;
    currentSamples_.clear();
    lastCapturedRgStats_ = {};
    state_ = State::Warmup;
}

void BenchmarkRunner::FinishCurrentCase() {
    auto& activeCase = cases_[currentCaseIndex_];

    if (config_.captureTracePerCase && CpuProfiler::GetInstance().IsSessionActive()) {
        CpuProfiler::GetInstance().EndSession();
    }

    const auto now = std::chrono::steady_clock::now();
    const double elapsedSec = std::chrono::duration<double>(now - caseMeasureStartTime_).count();

    // 採取したフレームサンプルを指標別に展開して統計値を算出
    std::vector<double> frameTimes;
    std::vector<double> cpuTimes;
    std::vector<double> gpuTimes;
    frameTimes.reserve(currentSamples_.size());
    cpuTimes.reserve(currentSamples_.size());
    gpuTimes.reserve(currentSamples_.size());

    for (const auto& s : currentSamples_) {
        frameTimes.push_back(s.frameTimeMs);
        cpuTimes.push_back(s.cpuTimeMs);
        gpuTimes.push_back(s.gpuTimeMs);
    }

    BenchmarkCaseResult res{};
    res.caseName = activeCase->GetName();
    res.category = activeCase->GetCategory();
    res.objectCount = activeCase->GetObjectCount();
    res.measuredFrames = static_cast<uint32_t>(currentSamples_.size());
    res.elapsedSeconds = elapsedSec;
    res.frameTimeMs = ComputeStats(std::move(frameTimes));
    res.cpuTimeMs = ComputeStats(std::move(cpuTimes));
    res.gpuTimeMs = ComputeStats(std::move(gpuTimes));
    // 平均FPSとあわせて P99 フレーム時間由来の 1% Low FPS を算出し、スパイクや引っかかりを客観評価する
    res.avgFps = (res.frameTimeMs.avg > 0.0001) ? (1000.0 / res.frameTimeMs.avg) : 0.0;
    res.onePercentLowFps = (res.frameTimeMs.p99 > 0.0001) ? (1000.0 / res.frameTimeMs.p99) : 0.0;
    res.renderGraphStats = lastCapturedRgStats_;
    res.notes = activeCase->GetNotes();

    results_.push_back(res);

    {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2);
        oss << "[BenchmarkRunner] Done: " << res.caseName << " | AvgFPS=" << res.avgFps
            << " (1%Low=" << res.onePercentLowFps << ")"
            << " | CPU=" << res.cpuTimeMs.avg << "ms (P99=" << res.cpuTimeMs.p99 << "ms)"
            << " | GPU=" << res.gpuTimeMs.avg << "ms"
            << " | VRAM=" << (res.renderGraphStats.memoryStats.aliasedPeakBytes / (1024.0 * 1024.0)) << "/"
            << (res.renderGraphStats.memoryStats.totalUnaliasedBytes / (1024.0 * 1024.0)) << "MB\n";
        Log::OutPutLog(std::cout, oss.str());
    }

    // GPU完全同期を行ってから安全に現ケースのリソースを破棄する
    SyncGpuAndCleanup();
    activeCase->Teardown();
    SyncGpuAndCleanup();

    ++currentCaseIndex_;
    BeginCurrentCase();
}

void BenchmarkRunner::FinalizeAllCases() {
    // 退避していたディスプレイ設定を復元し、出力先ディレクトリを準備
    RestoreDisplaySettings();

    const std::string outDir = config_.outputDir.empty() ? FileSystem::GetLogPath() : config_.outputDir;
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);

    // CSV と Markdown の2形式でベンチマークレポートを書き出し
    const std::filesystem::path dirPath(outDir);
    lastCsvPath_ = (dirPath / (config_.reportFilePrefix + "_result.csv")).string();
    lastMarkdownPath_ = (dirPath / (config_.reportFilePrefix + "_report.md")).string();

    WriteCsvReport(lastCsvPath_);
    WriteMarkdownReport(lastMarkdownPath_);

    Log::OutPutLog(std::cout, "[BenchmarkRunner] All cases completed.\n");
    Log::OutPutLog(std::cout, "  Markdown Report : " + lastMarkdownPath_ + "\n");
    Log::OutPutLog(std::cout, "  CSV Result      : " + lastCsvPath_ + "\n");

    state_ = State::AllCompleted;

    if (config_.autoExitOnComplete && engine_) {
        engine_->RequestQuit();
    }
}

void BenchmarkRunner::SyncGpuAndCleanup() {
    if (!engine_) {
        return;
    }
    if (auto* dx = engine_->GetDirectXCommon()) {
        dx->WaitForGPU();
        dx->ClearPendingResources();
    }
}

void BenchmarkRunner::RestoreDisplaySettings() {
    if (!settingsOverridden_ || !engine_) {
        return;
    }
    engine_->SetVSync(prevVSyncEnabled_);
    if (auto* dx = engine_->GetDirectXCommon()) {
        if (auto* fpsCtrl = dx->GetFPSController()) {
            fpsCtrl->SetEnabled(prevFpsCapEnabled_);
        }
    }
    settingsOverridden_ = false;
}

BenchmarkEnvironmentInfo BenchmarkRunner::CollectEnvironmentInfo() const {
    // 追試時の客観性を担保するため、CPU型番（__cpuid）・GPU名・VRAM・解像度・ビルド構成をレポートへ自動刻印する
    BenchmarkEnvironmentInfo info{};
    info.cpuBrand = DetectCpuBrandString();
    info.buildConfig = GetBuildConfigName();
    info.uncappedMode = config_.uncapped;
    info.timestamp = GetCurrentTimestampString();

    if (engine_) {
        info.resolutionWidth = engine_->GetGameResolutionWidth();
        info.resolutionHeight = engine_->GetGameResolutionHeight();
        if (auto* dx = engine_->GetDirectXCommon()) {
            info.gpuName = dx->GetGpuAdapterName();
            info.dedicatedVramMB = dx->GetDedicatedVideoMemoryMB();
        }
    }
    return info;
}

std::string BenchmarkRunner::DetectCpuBrandString() {
    // 拡張 CPUID 機能がブランド文字列（0x80000002〜0x80000004）に対応しているか確認
    int32_t cpuInfo[4] = {-1};
    __cpuid(cpuInfo, static_cast<int32_t>(0x80000000));
    const unsigned int maxExtId = static_cast<unsigned int>(cpuInfo[0]);
    if (maxExtId < 0x80000004) {
        return "Unknown CPU";
    }

    // 3回の拡張 CPUID 呼び出しで48バイトのブランド文字列を取得し、前後空白を除去
    std::array<char, 49> brand{};
    __cpuid(reinterpret_cast<int32_t*>(brand.data()), static_cast<int32_t>(0x80000002));
    __cpuid(reinterpret_cast<int32_t*>(brand.data() + 16), static_cast<int32_t>(0x80000003));
    __cpuid(reinterpret_cast<int32_t*>(brand.data() + 32), static_cast<int32_t>(0x80000004));
    brand[48] = '\0';

    std::string result(brand.data());
    const size_t first = result.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "Unknown CPU";
    }
    const size_t last = result.find_last_not_of(' ');
    return result.substr(first, last - first + 1);
}

std::string BenchmarkRunner::GetBuildConfigName() {
#if defined(EditorMode)
    return "Editor";
#elif defined(_DEBUG)
    return "Debug";
#elif defined(DEVELOPMENT)
    return "Development";
#else
    return "Release";
#endif
}

std::string BenchmarkRunner::GetCurrentTimestampString() {
    const std::time_t now = std::time(nullptr);
    std::tm localTm{};
    localtime_s(&localTm, &now);
    std::ostringstream oss;
    oss << std::put_time(&localTm, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

BenchmarkMetricStats BenchmarkRunner::ComputeStats(std::vector<double> values) {
    BenchmarkMetricStats stats{};
    if (values.empty()) {
        return stats;
    }

    // 平均値を算出した後、昇順ソートして最小・最大・中央値・各パーセンタイルを計算
    const double sum = std::accumulate(values.begin(), values.end(), 0.0);
    stats.avg = sum / static_cast<double>(values.size());

    std::sort(values.begin(), values.end());
    stats.minVal = values.front();
    stats.maxVal = values.back();
    stats.median = PercentileSorted(values, 0.50);
    stats.p95 = PercentileSorted(values, 0.95);
    stats.p99 = PercentileSorted(values, 0.99);
    return stats;
}

double BenchmarkRunner::PercentileSorted(const std::vector<double>& sorted, double ratio) {
    if (sorted.empty()) {
        return 0.0;
    }
    // ソート済み配列上の連続インデックスを求め、隣接要素を線形補間
    const double idx = std::clamp(ratio, 0.0, 1.0) * static_cast<double>(sorted.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(idx));
    const size_t hi = static_cast<size_t>(std::ceil(idx));
    const double frac = idx - static_cast<double>(lo);
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

bool BenchmarkRunner::WriteCsvReport(const std::string& filepath) const {
    std::ofstream ofs(filepath, std::ios::out | std::ios::trunc | std::ios::binary);
    if (!ofs.is_open()) {
        Log::OutPutLog(std::cerr, "[BenchmarkRunner] Failed to write CSV report: " + filepath + "\n");
        return false;
    }

    // CSV ヘッダ行を出力し、各ケースの計測統計と RenderGraph 統計を行単位で書き出し
    ofs << "CaseName,Category,ObjectCount,MeasuredFrames,ElapsedSec,"
        << "AvgFPS,OnePercentLowFPS,"
        << "FrameAvgMs,FrameMedianMs,FrameP95Ms,FrameP99Ms,FrameMaxMs,"
        << "CpuAvgMs,CpuMedianMs,CpuP95Ms,CpuP99Ms,CpuMaxMs,"
        << "GpuAvgMs,GpuMedianMs,GpuP95Ms,GpuP99Ms,GpuMaxMs,"
        << "RgPasses,RgTransitionBarriers,RgAliasingBarriers,"
        << "RgTransientResources,RgUnaliasedMB,RgAliasedPeakMB,RgSavedPercent\n";

    ofs << std::fixed << std::setprecision(3);
    for (const auto& r : results_) {
        const auto& rg = r.renderGraphStats;
        const double unaliasedMB = static_cast<double>(rg.memoryStats.totalUnaliasedBytes) / (1024.0 * 1024.0);
        const double aliasedMB = static_cast<double>(rg.memoryStats.aliasedPeakBytes) / (1024.0 * 1024.0);

        ofs << r.caseName << "," << r.category << "," << r.objectCount << "," << r.measuredFrames << ","
            << r.elapsedSeconds << "," << r.avgFps << "," << r.onePercentLowFps << "," << r.frameTimeMs.avg << ","
            << r.frameTimeMs.median << "," << r.frameTimeMs.p95 << "," << r.frameTimeMs.p99 << ","
            << r.frameTimeMs.maxVal << "," << r.cpuTimeMs.avg << "," << r.cpuTimeMs.median << "," << r.cpuTimeMs.p95
            << "," << r.cpuTimeMs.p99 << "," << r.cpuTimeMs.maxVal << "," << r.gpuTimeMs.avg << ","
            << r.gpuTimeMs.median << "," << r.gpuTimeMs.p95 << "," << r.gpuTimeMs.p99 << "," << r.gpuTimeMs.maxVal
            << "," << rg.executedPassCount << "," << rg.transitionBarrierCount << "," << rg.aliasingBarrierCount << ","
            << rg.memoryStats.activeResourceCount << "," << unaliasedMB << "," << aliasedMB << ","
            << rg.memoryStats.GetSavingsPercent() << "\n";
    }

    ofs.close();
    return true;
}

bool BenchmarkRunner::WriteMarkdownReport(const std::string& filepath) const {
    std::ofstream ofs(filepath, std::ios::out | std::ios::trunc | std::ios::binary);
    if (!ofs.is_open()) {
        Log::OutPutLog(std::cerr, "[BenchmarkRunner] Failed to write Markdown report: " + filepath + "\n");
        return false;
    }

    // 計測環境セクションを出力
    ofs << "# Irufemi Engine Benchmark Report\n\n";
    ofs << "## 計測環境 (Environment)\n";
    ofs << "- **計測日時:** " << envInfo_.timestamp << "\n";
    ofs << "- **ビルド構成:** " << envInfo_.buildConfig << "\n";
    ofs << "- **解像度 (内部):** " << envInfo_.resolutionWidth << " x " << envInfo_.resolutionHeight << "\n";
    ofs << "- **計測モード:** "
        << (envInfo_.uncappedMode ? "Uncapped (VSync OFF / FPS Cap OFF)" : "60FPS Capped (VSync ON / FPS Cap ON)")
        << "\n";
    ofs << "- **CPU:** " << envInfo_.cpuBrand << "\n";
    ofs << "- **GPU:** " << envInfo_.gpuName << " (Dedicated VRAM: " << envInfo_.dedicatedVramMB << " MB)\n";
    ofs << "- **条件:** Warmup " << config_.warmupFrames << " frames / Measure " << config_.measureFrames
        << " frames (max " << config_.maxMeasureSeconds << "s)\n\n";

    // CPU / GPU / FPS パフォーマンス比較テーブルを出力
    ofs << "## パフォーマンス比較結果 (CPU / GPU / FPS)\n\n";
    ofs << "| Case | Category | Objects | Frames | Avg FPS | 1% Low FPS | Frame Avg (ms) | Frame P99 (ms) | CPU Avg "
           "(ms) | CPU P99 (ms) | GPU Avg (ms) | GPU P99 (ms) |\n";
    ofs << "| :--- | :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n";

    ofs << std::fixed << std::setprecision(2);
    for (const auto& r : results_) {
        ofs << "| `" << r.caseName << "` | " << r.category << " | " << r.objectCount << " | " << r.measuredFrames
            << " | " << r.avgFps << " | " << r.onePercentLowFps << " | " << r.frameTimeMs.avg << " | "
            << r.frameTimeMs.p99 << " | " << r.cpuTimeMs.avg << " | " << r.cpuTimeMs.p99 << " | " << r.gpuTimeMs.avg
            << " | " << r.gpuTimeMs.p99 << " |\n";
    }

    // RenderGraph パス数・バリア数・VRAM エイリアシング削減率のテーブルを出力
    ofs << "\n## RenderGraph パス ＆ メモリエイリアシング統計\n\n";
    ofs << "| Case | Passes | Transition Barriers | Aliasing Barriers | Transient Res | Unaliased VRAM (MB) | Aliased "
           "Peak (MB) | Saved (%) |\n";
    ofs << "| :--- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |\n";

    for (const auto& r : results_) {
        const auto& rg = r.renderGraphStats;
        const double unaliasedMB = static_cast<double>(rg.memoryStats.totalUnaliasedBytes) / (1024.0 * 1024.0);
        const double aliasedMB = static_cast<double>(rg.memoryStats.aliasedPeakBytes) / (1024.0 * 1024.0);

        ofs << "| `" << r.caseName << "` | " << rg.executedPassCount << " | " << rg.transitionBarrierCount << " | "
            << rg.aliasingBarrierCount << " | " << rg.memoryStats.activeResourceCount << " | " << unaliasedMB << " | "
            << aliasedMB << " | " << rg.memoryStats.GetSavingsPercent() << "% |\n";
    }

    ofs.close();
    return true;
}

} // namespace Irufemi
