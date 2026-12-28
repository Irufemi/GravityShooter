#include "Core/Profiler/CpuProfiler.h"
#include <cstdint>
#include "Core/Utility/FileSystem.h"
#include "Core/Utility/Log.h"

#include <Windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <unordered_map>

namespace Irufemi {

namespace {
// 静的破棄順序問題（Static Destruction Order Fiasco）を防止する生存フラグ
std::atomic<bool> gCpuProfilerAlive{false};

thread_local uint32_t t_scopeDepth = 0;
} // namespace

/**
 * @struct CpuProfiler::ThreadLocalBuffer
 * @brief 各スレッド専用のイベント記録バッファ（スレッド終了時に自動登録解除・ドレイン）
 */
struct CpuProfiler::ThreadLocalBuffer {
    std::mutex mutex;
    std::vector<ProfileEvent> events;
    uint64_t lastGeneration = 0;

    ThreadLocalBuffer() {
        events.reserve(2048);
        if (gCpuProfilerAlive.load(std::memory_order_acquire)) {
            CpuProfiler::GetInstance().RegisterThreadBuffer(this);
        }
    }

    ~ThreadLocalBuffer() {
        if (gCpuProfilerAlive.load(std::memory_order_acquire)) {
            CpuProfiler::GetInstance().UnregisterThreadBuffer(this);
        }
    }
};

namespace {
CpuProfiler::ThreadLocalBuffer& AcquireThreadLocalBuffer() {
    thread_local CpuProfiler::ThreadLocalBuffer buffer;
    return buffer;
}
} // namespace

CpuProfiler& CpuProfiler::GetInstance() {
    static CpuProfiler instance;
    return instance;
}

CpuProfiler::CpuProfiler() {
    LARGE_INTEGER freq{};
    if (::QueryPerformanceFrequency(&freq) && freq.QuadPart > 0) {
        qpcFrequency_ = freq.QuadPart;
    }
    gCpuProfilerAlive.store(true, std::memory_order_release);
}

CpuProfiler::~CpuProfiler() {
    if (IsSessionActive()) {
        EndSession();
    }
    gCpuProfilerAlive.store(false, std::memory_order_release);
}

void CpuProfiler::RegisterThreadBuffer(ThreadLocalBuffer* buffer) {
    if (!buffer) {
        return;
    }
    threadBuffers_.WithWrite([buffer](std::vector<ThreadLocalBuffer*>& list) {
        if (std::find(list.begin(), list.end(), buffer) == list.end()) {
            list.push_back(buffer);
        }
    });
}

void CpuProfiler::UnregisterThreadBuffer(ThreadLocalBuffer* buffer) {
    if (!buffer) {
        return;
    }

    std::vector<ProfileEvent> remaining;
    {
        std::lock_guard<std::mutex> lock(buffer->mutex);
        if (isActive_.load(std::memory_order_relaxed) &&
            buffer->lastGeneration == sessionGeneration_.load(std::memory_order_relaxed)) {
            remaining.swap(buffer->events);
        } else {
            buffer->events.clear();
        }
    }

    if (!remaining.empty()) {
        mergedEvents_.WithWrite([&remaining](std::vector<ProfileEvent>& merged) {
            merged.insert(merged.end(), std::make_move_iterator(remaining.begin()),
                          std::make_move_iterator(remaining.end()));
        });
    }

    threadBuffers_.WithWrite([buffer](std::vector<ThreadLocalBuffer*>& list) {
        list.erase(std::remove(list.begin(), list.end(), buffer), list.end());
    });
}

void CpuProfiler::BeginSession(const std::string& sessionName, const std::string& outputDir) {
    // すでに別セッションが走っていた場合は先に安全終了する
    if (IsSessionActive()) {
        EndSession();
    }

    // 既存データをクリアし世代を進める（旧世代の残りイベント混入を防止）
    mergedEvents_.WithWrite([](std::vector<ProfileEvent>& merged) { merged.clear(); });

    const uint64_t nextGen = sessionGeneration_.fetch_add(1, std::memory_order_acq_rel) + 1;

    threadBuffers_.WithRead([nextGen](const std::vector<ThreadLocalBuffer*>& list) {
        for (auto* buf : list) {
            if (!buf) {
                continue;
            }
            std::lock_guard<std::mutex> lock(buf->mutex);
            buf->events.clear();
            buf->lastGeneration = nextGen;
        }
    });

    {
        std::lock_guard<std::mutex> lock(sessionMetaMutex_);
        sessionName_ = sessionName.empty() ? "session" : sessionName;
        outputDir_ = outputDir; // 空のまま保持し、EndSession() 時点（FileSystem初期化後）で解決する
        lastTraceFilePath_.clear();
        lastSummaryFilePath_.clear();
    }

    LARGE_INTEGER nowQpc{};
    ::QueryPerformanceCounter(&nowQpc);
    sessionStartQpc_ = nowQpc.QuadPart;
    isActive_.store(true, std::memory_order_release);

    Log::OutPutLog(std::cout, "[CpuProfiler] Session started: " + sessionName_ + "\n");
}

std::vector<ProfileScopeSummary> CpuProfiler::EndSession() {
    // セッション終了処理:
    // 全スレッドのローカルバッファを一括ドレインし、Perfetto 互換の Chrome Trace JSON と
    // 合計時間降順の Markdown サマリーを同時出力する。
    if (!isActive_.exchange(false, std::memory_order_acq_rel)) {
        return {};
    }

    // 全スレッドのローカルバッファをマージ領域へ一括回収
    DrainAllThreadBuffers();

    std::vector<ProfileEvent> snapshot;
    mergedEvents_.WithWrite([&snapshot](std::vector<ProfileEvent>& merged) { snapshot.swap(merged); });

    std::string sessionName;
    std::string outputDir;
    {
        std::lock_guard<std::mutex> lock(sessionMetaMutex_);
        sessionName = sessionName_;
        outputDir = outputDir_;
    }

    if (outputDir.empty()) {
        outputDir = FileSystem::GetLogPath();
    }

    std::error_code ec;
    std::filesystem::create_directories(outputDir, ec);

    const std::string safeName = SanitizeFilename(sessionName);
    const std::filesystem::path dirPath(outputDir);
    const std::string tracePath = (dirPath / ("trace_" + safeName + ".json")).string();
    const std::string summaryPath = (dirPath / ("profile_summary_" + safeName + ".md")).string();

    auto summaries = BuildSummary(snapshot);
    WriteChromeTraceJson(tracePath, snapshot);
    WriteSummaryMarkdown(summaryPath, sessionName, summaries, snapshot.size());

    {
        std::lock_guard<std::mutex> lock(sessionMetaMutex_);
        lastTraceFilePath_ = tracePath;
        lastSummaryFilePath_ = summaryPath;
    }

    Log::OutPutLog(std::cout, "[CpuProfiler] Session ended: " + sessionName + " (" + std::to_string(snapshot.size()) +
                                  " events)\n");
    Log::OutPutLog(std::cout, "  Trace JSON : " + tracePath + "\n");
    Log::OutPutLog(std::cout, "  Summary MD : " + summaryPath + "\n");

    return summaries;
}

std::string CpuProfiler::GetCurrentSessionName() const {
    std::lock_guard<std::mutex> lock(sessionMetaMutex_);
    return sessionName_;
}

void CpuProfiler::RecordEvent(ProfileEvent&& ev) {
    // 非計測時は atomic ロード1回で即リターンし、通常プレイへのオーバーヘッドを事実上ゼロに抑える。
    // 計測中もグローバルロックを取らずスレッドローカルバッファへ記録し、スレッド間競合を最小化している。
    if (!IsSessionActive()) {
        return;
    }

    const uint64_t currentGen = sessionGeneration_.load(std::memory_order_relaxed);
    auto& buf = AcquireThreadLocalBuffer();

    std::lock_guard<std::mutex> lock(buf.mutex);
    if (buf.lastGeneration != currentGen) {
        buf.events.clear();
        buf.lastGeneration = currentGen;
    }
    buf.events.push_back(std::move(ev));
}

void CpuProfiler::RecordGpuEvent(const char* category, std::string name, uint64_t startUs, uint64_t durationUs,
                                 uint32_t gpuTrackId) {
    if (!IsSessionActive()) {
        return;
    }

    ProfileEvent ev;
    ev.name = nullptr;
    ev.ownedName = std::move(name);
    ev.category = category ? category : "GPU";
    ev.startUs = startUs;
    ev.durationUs = durationUs;
    ev.threadId = gpuTrackId;
    ev.depth = 0;
    RecordEvent(std::move(ev));
}

uint64_t CpuProfiler::GetCurrentTimestampUs() const {
    LARGE_INTEGER nowQpc{};
    ::QueryPerformanceCounter(&nowQpc);
    return ConvertQpcToSessionUs(nowQpc.QuadPart);
}

uint64_t CpuProfiler::ConvertQpcToSessionUs(int64_t qpcTick) const noexcept {
    if (qpcTick <= sessionStartQpc_ || qpcFrequency_ <= 0) {
        return 0ULL;
    }
    const int64_t delta = qpcTick - sessionStartQpc_;
    // オーバーフロー防止のため秒成分と余り成分に分けてマイクロ秒変換する
    const int64_t wholeSec = delta / qpcFrequency_;
    const int64_t remTicks = delta % qpcFrequency_;
    return static_cast<uint64_t>(wholeSec * 1000000LL + (remTicks * 1000000LL) / qpcFrequency_);
}

uint32_t CpuProfiler::PushScopeDepth() noexcept {
    return t_scopeDepth++;
}

void CpuProfiler::PopScopeDepth() noexcept {
    if (t_scopeDepth > 0) {
        --t_scopeDepth;
    }
}

uint32_t CpuProfiler::GetCurrentOSThreadId() noexcept {
    return static_cast<uint32_t>(::GetCurrentThreadId());
}

void CpuProfiler::DrainAllThreadBuffers() {
    const uint64_t currentGen = sessionGeneration_.load(std::memory_order_relaxed);
    std::vector<ProfileEvent> drained;

    threadBuffers_.WithRead([&drained, currentGen](const std::vector<ThreadLocalBuffer*>& list) {
        for (auto* buf : list) {
            if (!buf) {
                continue;
            }
            std::lock_guard<std::mutex> lock(buf->mutex);
            if (buf->lastGeneration == currentGen && !buf->events.empty()) {
                drained.insert(drained.end(), std::make_move_iterator(buf->events.begin()),
                               std::make_move_iterator(buf->events.end()));
            }
            buf->events.clear();
        }
    });

    if (!drained.empty()) {
        mergedEvents_.WithWrite([&drained](std::vector<ProfileEvent>& merged) {
            merged.insert(merged.end(), std::make_move_iterator(drained.begin()),
                          std::make_move_iterator(drained.end()));
        });
    }
}

std::vector<ProfileScopeSummary> CpuProfiler::BuildSummary(const std::vector<ProfileEvent>& events) const {
    /**
     * @struct Accumulator
     * @brief プロファイルスコープごとの統計集計（回数・合計・最小・最大）用アキュムレータ
     */
    struct Accumulator {
        std::string category;
        uint32_t count = 0;
        double totalMs = 0.0;
        double maxMs = 0.0;
        double minMs = (std::numeric_limits<double>::max)();
    };

    std::unordered_map<std::string, Accumulator> table;
    for (const auto& ev : events) {
        const std::string key = ev.name ? std::string(ev.name) : ev.ownedName;
        const double durMs = static_cast<double>(ev.durationUs) / 1000.0;

        auto& acc = table[key];
        if (acc.count == 0) {
            acc.category = ev.category ? std::string(ev.category) : "General";
        }
        acc.count += 1;
        acc.totalMs += durMs;
        acc.maxMs = (std::max)(acc.maxMs, durMs);
        acc.minMs = (std::min)(acc.minMs, durMs);
    }

    std::vector<ProfileScopeSummary> result;
    result.reserve(table.size());
    for (const auto& [name, acc] : table) {
        ProfileScopeSummary s;
        s.name = name;
        s.category = acc.category;
        s.callCount = acc.count;
        s.totalMs = acc.totalMs;
        s.avgMs = (acc.count > 0) ? (acc.totalMs / static_cast<double>(acc.count)) : 0.0;
        s.maxMs = acc.maxMs;
        s.minMs = (acc.count > 0) ? acc.minMs : 0.0;
        result.push_back(std::move(s));
    }

    std::sort(result.begin(), result.end(),
              [](const ProfileScopeSummary& a, const ProfileScopeSummary& b) { return a.totalMs > b.totalMs; });

    return result;
}

bool CpuProfiler::WriteChromeTraceJson(const std::string& filepath, const std::vector<ProfileEvent>& events) const {
    std::ofstream ofs(filepath, std::ios::out | std::ios::trunc | std::ios::binary);
    if (!ofs.is_open()) {
        Log::OutPutLog(std::cerr, "[CpuProfiler] Failed to write trace JSON: " + filepath + "\n");
        return false;
    }

    const uint32_t pid = static_cast<uint32_t>(::GetCurrentProcessId());
    ofs << "{\n  \"displayTimeUnit\": \"ms\",\n  \"traceEvents\": [\n";

    // GPU 仮想トラックのメタデータ（Perfetto / Chrome Tracing でトラック名を表示するため）
    ofs << "    {\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":" << pid << ",\"tid\":" << kGpuDirectQueueTrackId
        << ",\"args\":{\"name\":\"GPU Direct Queue\"}}";
    ofs << ",\n    {\"name\":\"thread_name\",\"ph\":\"M\",\"pid\":" << pid << ",\"tid\":" << kGpuUploadTrackId
        << ",\"args\":{\"name\":\"GPU Upload (Direct Queue)\"}}";
    if (!events.empty()) {
        ofs << ",";
    }
    ofs << "\n";

    for (size_t i = 0; i < events.size(); ++i) {
        const auto& ev = events[i];
        const std::string name = ev.name ? std::string(ev.name) : ev.ownedName;
        const std::string cat = ev.category ? std::string(ev.category) : "General";

        ofs << "    {\"name\":\"" << EscapeJsonString(name) << "\""
            << ",\"cat\":\"" << EscapeJsonString(cat) << "\""
            << ",\"ph\":\"X\""
            << ",\"ts\":" << ev.startUs << ",\"dur\":" << ev.durationUs << ",\"pid\":" << pid
            << ",\"tid\":" << ev.threadId << "}";
        if (i + 1 < events.size()) {
            ofs << ",";
        }
        ofs << "\n";
    }

    ofs << "  ]\n}\n";
    ofs.close();
    return true;
}

bool CpuProfiler::WriteSummaryMarkdown(const std::string& filepath, const std::string& sessionName,
                                       const std::vector<ProfileScopeSummary>& summaries,
                                       size_t totalEventCount) const {
    std::ofstream ofs(filepath, std::ios::out | std::ios::trunc | std::ios::binary);
    if (!ofs.is_open()) {
        Log::OutPutLog(std::cerr, "[CpuProfiler] Failed to write summary markdown: " + filepath + "\n");
        return false;
    }

    ofs << "# Irufemi CpuProfiler Summary: " << sessionName << "\n\n";
    ofs << "- Total Recorded Events: " << totalEventCount << "\n";
    ofs << "- Unique Scopes: " << summaries.size() << "\n";
    ofs << "- Perfetto Viewer: https://ui.perfetto.dev/ （同ディレクトリの `trace_*.json` をドロップして可視化）\n\n";
    ofs << "| Rank | Scope | Category | Calls | Total (ms) | Avg (ms) | Max (ms) | Min (ms) |\n";
    ofs << "| ---: | :--- | :--- | ---: | ---: | ---: | ---: | ---: |\n";

    ofs << std::fixed << std::setprecision(3);
    for (size_t i = 0; i < summaries.size(); ++i) {
        const auto& s = summaries[i];
        ofs << "| " << (i + 1) << " | `" << s.name << "` | " << s.category << " | " << s.callCount << " | " << s.totalMs
            << " | " << s.avgMs << " | " << s.maxMs << " | " << s.minMs << " |\n";
    }

    ofs.close();
    return true;
}

std::string CpuProfiler::EscapeJsonString(const std::string& src) {
    std::string out;
    out.reserve(src.size() + 8);
    for (unsigned char c : src) {
        switch (c) {
        case '\"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            if (c < 0x20) {
                std::ostringstream oss;
                oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int32_t>(c);
                out += oss.str();
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

std::string CpuProfiler::SanitizeFilename(const std::string& src) {
    std::string out;
    out.reserve(src.size());
    for (char c : src) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') {
            out.push_back(c);
        } else {
            out.push_back('_');
        }
    }
    return out.empty() ? "session" : out;
}

// =========================================================================
// ScopedProfileTimer
// =========================================================================

ScopedProfileTimer::ScopedProfileTimer(const char* category, const char* name) noexcept
    : category_(category), staticName_(name) {
    auto& profiler = CpuProfiler::GetInstance();
    if (profiler.IsSessionActive()) {
        active_ = true;
        startUs_ = profiler.GetCurrentTimestampUs();
        depth_ = CpuProfiler::PushScopeDepth();
    }
}

ScopedProfileTimer::ScopedProfileTimer(const char* category, std::string dynamicName) noexcept
    : category_(category), ownedName_(std::move(dynamicName)) {
    auto& profiler = CpuProfiler::GetInstance();
    if (profiler.IsSessionActive()) {
        active_ = true;
        startUs_ = profiler.GetCurrentTimestampUs();
        depth_ = CpuProfiler::PushScopeDepth();
    }
}

ScopedProfileTimer::~ScopedProfileTimer() {
    if (!active_) {
        return;
    }

    CpuProfiler::PopScopeDepth();

    auto& profiler = CpuProfiler::GetInstance();
    if (!profiler.IsSessionActive()) {
        return;
    }

    const uint64_t endUs = profiler.GetCurrentTimestampUs();
    ProfileEvent ev;
    ev.category = category_;
    ev.name = staticName_;
    if (!staticName_) {
        ev.ownedName = std::move(ownedName_);
    }
    ev.startUs = startUs_;
    ev.durationUs = (endUs >= startUs_) ? (endUs - startUs_) : 0ULL;
    ev.threadId = CpuProfiler::GetCurrentOSThreadId();
    ev.depth = depth_;

    profiler.RecordEvent(std::move(ev));
}

} // namespace Irufemi
