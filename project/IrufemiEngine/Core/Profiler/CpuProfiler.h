#pragma once

#include "Core/Utility/Synchronized.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace Irufemi {

/**
 * @struct ProfileEvent
 * @brief 1回のスコープ計測で記録されるイベントデータ（Chrome Tracing / Perfetto 準拠）
 */
struct ProfileEvent {
    const char* name = nullptr;     ///< イベント名（静的リテラル用）
    const char* category = nullptr; ///< カテゴリ名（例: "Load", "Update", "Render", "Benchmark"）
    std::string ownedName;          ///< 動的生成された名前（name が nullptr の場合に使用）
    uint64_t startUs = 0;           ///< セッション開始からの相対開始時刻（マイクロ秒）
    uint64_t durationUs = 0;        ///< 経過時間（マイクロ秒）
    uint32_t threadId = 0;          ///< 実行スレッドID（並列タイムライン表示用）
    uint32_t depth = 0;             ///< 同スレッド内のネスト深度
};

/**
 * @struct ProfileScopeSummary
 * @brief 同一スコープ名ごとの集計統計（ボトルネック降順レポート用）
 */
struct ProfileScopeSummary {
    std::string name;       ///< スコープ名
    std::string category;   ///< カテゴリ名
    uint32_t callCount = 0; ///< 呼び出し回数
    double totalMs = 0.0;   ///< 合計時間（ms）
    double avgMs = 0.0;     ///< 平均時間（ms）
    double maxMs = 0.0;     ///< 最大単発時間（ms）
    double minMs = 0.0;     ///< 最小単発時間（ms）
};

/**
 * @class CpuProfiler
 * @brief エンジン全体で共通利用するスレッドセーフ階層CPUプロファイラ
 * @details 読み込み遅延の原因特定やフレーム内ボトルネック解析を目的とし、
 *          スレッドローカルバッファによりワーカースレッドからのロック競合を抑えつつ、
 *          セッション終了時に全スレッド分を一括ドレインして
 *          Perfetto / Chrome Tracing 互換 JSON および Markdown サマリーを出力します。
 */
class CpuProfiler {
public:
    /**
     * @brief シングルトンインスタンスを取得する
     * @return CpuProfiler の参照
     */
    static CpuProfiler& GetInstance();

    /**
     * @brief 計測セッションを開始する
     * @param[in] sessionName セッション識別名（出力ファイル名に使用）
     * @param[in] outputDir 出力ディレクトリ（空文字時は FileSystem::GetLogPath() を使用）
     */
    void BeginSession(const std::string& sessionName, const std::string& outputDir = "");

    /**
     * @brief 計測セッションを終了し、JSON（Perfetto用）と Markdown サマリーを書き出す
     * @return 集計されたホットスポット一覧（合計時間の降順）
     */
    std::vector<ProfileScopeSummary> EndSession();

    /**
     * @brief 現在セッションが記録中かどうかをロックフリーで判定する
     * @return 記録中であれば true
     */
    bool IsSessionActive() const noexcept {
        return isActive_.load(std::memory_order_relaxed);
    }

    /**
     * @brief 現在のセッション名を取得する
     * @return セッション名
     */
    std::string GetCurrentSessionName() const;

    static constexpr uint32_t kGpuDirectQueueTrackId = 0x7FFF0001u; ///< Perfetto 仮想トラックID: GPU Direct Queue
    static constexpr uint32_t kGpuUploadTrackId = 0x7FFF0002u;      ///< Perfetto 仮想トラックID: GPU Upload

    /**
     * @brief 1件の計測イベントを現在のスレッドローカルバッファへ記録する
     * @param[in] ev 記録するイベント情報
     */
    void RecordEvent(ProfileEvent&& ev);

    /**
     * @brief GPU タイムスタンプ由来の計測イベントを統合タイムラインへ記録する
     * @param[in] category カテゴリ名（例: "GPU", "GPU_Upload"）
     * @param[in] name イベント名
     * @param[in] startUs セッション開始からの相対開始時刻（マイクロ秒）
     * @param[in] durationUs GPU 実行時間（マイクロ秒）
     * @param[in] gpuTrackId Perfetto 上の GPU 仮想トラック ID
     */
    void RecordGpuEvent(const char* category, std::string name, uint64_t startUs, uint64_t durationUs,
                        uint32_t gpuTrackId = kGpuDirectQueueTrackId);

    /**
     * @brief セッション開始からの相対経過時間（マイクロ秒）を取得する
     * @return 経過マイクロ秒
     */
    uint64_t GetCurrentTimestampUs() const;

    /**
     * @brief QueryPerformanceCounter (QPC) 値をセッション開始からの相対マイクロ秒へ変換する
     * @param[in] qpcTick QPC カウンタ値
     * @return セッション開始からの相対マイクロ秒
     */
    uint64_t ConvertQpcToSessionUs(int64_t qpcTick) const noexcept;

    /**
     * @brief QPC の周波数（ticks / sec）を取得する
     * @return QPC 周波数
     */
    int64_t GetQpcFrequency() const noexcept {
        return qpcFrequency_;
    }

    /**
     * @brief 直前の EndSession() で書き出されたトレース JSON のファイルパスを取得する
     * @return JSON ファイルパス
     */
    const std::string& GetLastTraceFilePath() const {
        return lastTraceFilePath_;
    }

    /**
     * @brief 直前の EndSession() で書き出されたサマリー Markdown のファイルパスを取得する
     * @return Markdown ファイルパス
     */
    const std::string& GetLastSummaryFilePath() const {
        return lastSummaryFilePath_;
    }

    /**
     * @brief スレッドローカルネスト深度をインクリメントし、増加前の深度を返す
     * @return 現在のネスト深度
     */
    static uint32_t PushScopeDepth() noexcept;

    /**
     * @brief スレッドローカルネスト深度をデクリメントする
     */
    static void PopScopeDepth() noexcept;

    /**
     * @brief 現在のOSスレッドIDを取得する
     * @return スレッドID
     */
    static uint32_t GetCurrentOSThreadId() noexcept;

    struct ThreadLocalBuffer;

    /**
     * @brief スレッドローカルバッファを本体へ登録する（内部用）
     * @param[in] buffer 登録するバッファポインタ
     */
    void RegisterThreadBuffer(ThreadLocalBuffer* buffer);

    /**
     * @brief スレッド終了時にバッファをドレインして登録解除する（内部用）
     * @param[in] buffer 解除するバッファポインタ
     */
    void UnregisterThreadBuffer(ThreadLocalBuffer* buffer);

private:
    /// @brief コンストラクタ・デストラクタ
    CpuProfiler();
    ~CpuProfiler();
    CpuProfiler(const CpuProfiler&) = delete;
    CpuProfiler& operator=(const CpuProfiler&) = delete;

    /// @brief 全スレッドローカルバッファからイベントを統合バッファへ回収する
    void DrainAllThreadBuffers();
    /// @brief 記録されたイベント一覧からスコープ別集計サマリーを構築する
    std::vector<ProfileScopeSummary> BuildSummary(const std::vector<ProfileEvent>& events) const;
    /// @brief Chrome Tracing / Perfetto 互換 JSON ファイルを書き出す
    bool WriteChromeTraceJson(const std::string& filepath, const std::vector<ProfileEvent>& events) const;
    /// @brief ホットスポット集計結果の Markdown サマリーを書き出す
    bool WriteSummaryMarkdown(const std::string& filepath, const std::string& sessionName,
                              const std::vector<ProfileScopeSummary>& summaries, size_t totalEventCount) const;
    /// @brief JSON 文字列用に特殊文字をエスケープする
    static std::string EscapeJsonString(const std::string& src);
    /// @brief ファイル名として安全な文字列へサニタイズする
    static std::string SanitizeFilename(const std::string& src);

    std::atomic<bool> isActive_{false};
    std::atomic<uint64_t> sessionGeneration_{0};
    int64_t sessionStartQpc_ = 0;
    int64_t qpcFrequency_ = 1;

    mutable std::mutex sessionMetaMutex_;
    std::string sessionName_;
    std::string outputDir_;
    std::string lastTraceFilePath_;
    std::string lastSummaryFilePath_;

    Synchronized<std::vector<ProfileEvent>, std::mutex> mergedEvents_;
    Synchronized<std::vector<ThreadLocalBuffer*>, std::mutex> threadBuffers_;
};

/**
 * @class ScopedProfileTimer
 * @brief RAIIによりスコープの開始〜終了時間を自動記録する軽量タイマー
 * @details セッション非アクティブ時はコンストラクタで即座に無効化され、オーバーヘッドを極小化します。
 */
class ScopedProfileTimer {
public:
    /**
     * @brief 静的文字列リテラル名で計測を開始するコンストラクタ
     * @param[in] category カテゴリ名
     * @param[in] name スコープ名（静的リテラル推奨）
     */
    ScopedProfileTimer(const char* category, const char* name) noexcept;

    /**
     * @brief 動的文字列名で計測を開始するコンストラクタ（モデルパス付きロード計測等）
     * @param[in] category カテゴリ名
     * @param[in] dynamicName 動的スコープ名
     */
    ScopedProfileTimer(const char* category, std::string dynamicName) noexcept;

    /**
     * @brief デストラクタ（終了時刻を計測しイベントを記録）
     */
    ~ScopedProfileTimer();

    ScopedProfileTimer(const ScopedProfileTimer&) = delete;
    ScopedProfileTimer& operator=(const ScopedProfileTimer&) = delete;

private:
    const char* category_ = nullptr;
    const char* staticName_ = nullptr;
    std::string ownedName_;
    uint64_t startUs_ = 0;
    uint32_t depth_ = 0;
    bool active_ = false;
};

} // namespace Irufemi

// --- 汎用プロファイリングマクロ（エンジン・アプリ共通） ---
#define IRUFEMI_PROFILE_CONCAT_IMPL(a, b) a##b
#define IRUFEMI_PROFILE_CONCAT(a, b) IRUFEMI_PROFILE_CONCAT_IMPL(a, b)

/** @brief 任意カテゴリ・任意名称のRAIIスコープ計測 */
#define IRUFEMI_PROFILE_CATEGORY(category, name)                                                                       \
    ::Irufemi::ScopedProfileTimer IRUFEMI_PROFILE_CONCAT(irufemiProfileTimer_, __LINE__)(category, name)

/** @brief 一般スコープ計測 */
#define IRUFEMI_PROFILE_SCOPE(name) IRUFEMI_PROFILE_CATEGORY("General", name)

/** @brief 関数全体スコープ計測 */
#define IRUFEMI_PROFILE_FUNCTION() IRUFEMI_PROFILE_CATEGORY("Function", __FUNCTION__)
