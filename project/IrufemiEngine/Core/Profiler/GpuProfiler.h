#pragma once

#include <array>
#include <cstdint>
#include <d3d12.h>
#include <mutex>
#include <string>
#include <wrl/client.h>

namespace Irufemi {

class DirectXCommon;

/**
 * @class GpuProfiler
 * @brief DirectX12 のタイムスタンプクエリを用いて GPU 実行時間を計測し、
 *        GetClockCalibration() により CpuProfiler と同一時間軸へ統合するクラス
 */
class GpuProfiler {
public:
    static constexpr uint32_t kInvalidScopeId = UINT32_MAX;

    /// @brief コンストラクタ・デストラクタ
    GpuProfiler() = default;
    ~GpuProfiler();

    // コピー禁止
    GpuProfiler(const GpuProfiler&) = delete;
    GpuProfiler& operator=(const GpuProfiler&) = delete;

    /**
     * @brief 初期化処理。クエリヒープと結果格納用バッファを作成する
     * @param[in] dxCommon DirectX 共通基盤
     */
    void Initialize(DirectXCommon* dxCommon);

    /**
     * @brief 終了処理。クエリヒープおよびリードバックバッファを明示的に解放する
     */
    void Finalize();

    /**
     * @brief コマンドキューの GPU クロックと CPU QPC クロックを同期キャリブレーションする
     */
    void CalibrateClock();

    /**
     * @brief コマンドリストの先頭（描画開始時）で呼び出し、開始タイムスタンプを記録する
     *        また前フレーム完了分の GPU 計測結果を CpuProfiler へ統合送信する
     */
    void StartFrame(ID3D12GraphicsCommandList* commandList);

    /**
     * @brief コマンドリストの末尾（描画終了時）で呼び出し、終了タイムスタンプを記録し、
     *        使用した全クエリをリードバックバッファへ解決（Resolve）する
     */
    void EndFrame(ID3D12GraphicsCommandList* commandList);

    /**
     * @brief フレーム内の個別 GPU スコープ計測を開始する（CpuProfiler セッション中のみ記録）
     * @param[in] commandList 記録先のコマンドリスト
     * @param[in] name スコープ名
     * @return スコープ ID（無効時は kInvalidScopeId）
     */
    uint32_t BeginScope(ID3D12GraphicsCommandList* commandList, const char* name);

    /**
     * @brief フレーム内の個別 GPU スコープ計測を終了する
     * @param[in] commandList 記録先のコマンドリスト
     * @param[in] scopeId BeginScope() が返した ID
     */
    void EndScope(ID3D12GraphicsCommandList* commandList, uint32_t scopeId);

    /**
     * @brief 単発同期アップロードコマンド（ExecuteUploadCommands）用の開始タイムスタンプを記録する
     * @note 呼び出し側は uploadMutex_ 等で直列化されていること。セッション非アクティブ時は何もしない。
     * @param[in] commandList アップロードコマンドリスト
     * @return タイムスタンプを記録した場合 true
     */
    bool BeginUploadScope(ID3D12GraphicsCommandList* commandList);

    /**
     * @brief 単発同期アップロードコマンド用の終了タイムスタンプを記録し、2 クエリを Resolve する
     * @param[in] commandList アップロードコマンドリスト
     */
    void EndUploadScope(ID3D12GraphicsCommandList* commandList);

    /**
     * @brief Fence 待機完了後にアップロード用 GPU タイムスタンプを読み取り CpuProfiler へ記録する
     * @param[in] label イベントラベル（例: "UploadTexture", "PreWarmJITCompile"）
     */
    void ResolveUploadScope(const char* label);

    /**
     * @brief 直前に取得完了した GPU フレーム時間（ミリ秒）を返す
     */
    float GetLastFrameGpuTimeMs() const {
        return lastGpuTimeMs_;
    }

private:
    /**
     * @struct FrameScopeEntry
     * @brief 1フレーム内で計測中のGPUタイムスタンプスコープ情報
     */
    struct FrameScopeEntry {
        std::string name;
        bool closed = false;
    };

    /// @brief GPU タイムスタンプ値を CpuProfiler セッション基準のマイクロ秒へ変換する
    uint64_t ConvertGpuTickToSessionUs(uint64_t gpuTick) const;

    Microsoft::WRL::ComPtr<ID3D12QueryHeap> queryHeap_;
    Microsoft::WRL::ComPtr<ID3D12Resource> queryResultBuffer_;
    uint64_t* mappedData_ = nullptr; ///< 永続マップ (Persistent Mapping) された CPU ポインタ

    DirectXCommon* dxCommon_ = nullptr;

    uint64_t gpuFrequency_ = 0;
    float lastGpuTimeMs_ = 0.0f;
    bool isInitialized_ = false;

    // CPU-GPU クロック同期用キャリブレーション値
    mutable std::mutex calibrationMutex_;
    uint64_t calibratedGpuTimestamp_ = 0;
    int64_t calibratedCpuQpc_ = 0;
    bool hasCalibration_ = false;

    static constexpr uint32_t kMaxFramesInFlight = 3;
    static constexpr uint32_t kMaxScopesPerFrame = 64; ///< index 0 はフレーム全体予約、1..63 は子スコープ用
    static constexpr uint32_t kQueriesPerFrame = kMaxScopesPerFrame * 2;
    static constexpr uint32_t kUploadStartQueryIndex = kMaxFramesInFlight * kQueriesPerFrame;
    static constexpr uint32_t kUploadEndQueryIndex = kUploadStartQueryIndex + 1;
    static constexpr uint32_t kTotalQueryCount = kUploadEndQueryIndex + 1;

    std::array<std::array<FrameScopeEntry, kMaxScopesPerFrame>, kMaxFramesInFlight> frameScopes_{};
    std::array<uint32_t, kMaxFramesInFlight> frameScopeCounts_{};
    std::array<bool, kMaxFramesInFlight> frameRecordedInSession_{};
};

/**
 * @class ScopedGpuProfileTimer
 * @brief RAII でフレーム内 GPU スコープ計測を行う軽量タイマー
 */
class ScopedGpuProfileTimer {
public:
    /// @brief コンストラクタ（GPU スコープ計測を開始する）
    ScopedGpuProfileTimer(GpuProfiler* profiler, ID3D12GraphicsCommandList* commandList, const char* name)
        : profiler_(profiler), commandList_(commandList) {
        if (profiler_ && commandList_) {
            scopeId_ = profiler_->BeginScope(commandList_, name);
        }
    }

    /// @brief デストラクタ（GPU スコープ計測を終了する）
    ~ScopedGpuProfileTimer() {
        if (profiler_ && commandList_ && scopeId_ != GpuProfiler::kInvalidScopeId) {
            profiler_->EndScope(commandList_, scopeId_);
        }
    }

    ScopedGpuProfileTimer(const ScopedGpuProfileTimer&) = delete;
    ScopedGpuProfileTimer& operator=(const ScopedGpuProfileTimer&) = delete;

private:
    GpuProfiler* profiler_ = nullptr;
    ID3D12GraphicsCommandList* commandList_ = nullptr;
    uint32_t scopeId_ = GpuProfiler::kInvalidScopeId;
};

} // namespace Irufemi

#define IRUFEMI_GPU_PROFILE_CONCAT_IMPL(a, b) a##b
#define IRUFEMI_GPU_PROFILE_CONCAT(a, b) IRUFEMI_GPU_PROFILE_CONCAT_IMPL(a, b)

/** @brief フレーム内 GPU スコープの RAII 計測マクロ */
#define IRUFEMI_GPU_PROFILE_SCOPE(gpuProfiler, cmdList, name)                                                          \
    ::Irufemi::ScopedGpuProfileTimer IRUFEMI_GPU_PROFILE_CONCAT(irufemiGpuProfileTimer_, __LINE__)(gpuProfiler,        \
                                                                                                   cmdList, name)
