#pragma once

#include <d3d12.h>
#include <wrl.h>
#include <string>
#include <functional>
#include <vector>
#include <atomic>
#include <future>
#include <optional>
#include "Core/System/ThreadPool.h"
#include "Core/Utility/Synchronized.h"

namespace Irufemi {

class IrufemiEngine;
class DirectXCommon;
class RenderTexture;
class ThreadPool;

enum class ScreenCaptureType {
    SceneOnly, // ポストプロセス後、UI描画前の純粋なシーン
    WithUI     // ImGui等を含む最終的な画面
};

/**
 * @struct ScreenCaptureRequest
 * @brief スクリーンキャプチャ保存先パス・種別・メタデータ出力指定のリクエスト構造体
 */
struct ScreenCaptureRequest {
    std::wstring filePath;
    ScreenCaptureType type = ScreenCaptureType::SceneOnly;
    bool isMetadataRequested = false;
    bool isAlphaRequested = false;
    bool isDepthRequested = false;
    std::function<void()> onComplete;
};

/**
 * @class ScreenCaptureManager
 * @brief フレームバッファのGPUリードバックと非同期画像保存（PNG等）を管理するクラス
 */
class ScreenCaptureManager {
public:
    /// @brief コンストラクタ・デストラクタ
    ScreenCaptureManager();
    ~ScreenCaptureManager();

    /**
     * @brief Initialize を実行する。
     */
    void Initialize(DirectXCommon* dxCommon, ThreadPool* threadPool);
    /**
     * @brief Finalize を実行する。
     */
    void Finalize();

    /**
     * @brief Update を実行する。
     */
    void Update(); // 毎フレームの完了チェックなど

    // キャプチャリクエストAPI
    /**
     * @brief スクリーンキャプチャを予約する
     * @param[in] filePath 出力先ファイルパス
     * @param[in] type キャプチャ種別（シーンのみ／UI込み）
     * @param[in] onComplete 保存完了時コールバック
     * @return 予約に成功した場合 true
     */
    bool RequestCapture(const std::wstring& filePath, ScreenCaptureType type,
                        std::function<void()> onComplete = nullptr);
    /**
     * @brief メタデータJSON出力付きでスクリーンキャプチャを予約する
     * @param[in] filePath 出力先ファイルパス
     * @param[in] type キャプチャ種別（シーンのみ／UI込み）
     * @param[in] onComplete 保存完了時コールバック
     * @return 予約に成功した場合 true
     */
    bool RequestCaptureWithMetadata(const std::wstring& filePath, ScreenCaptureType type,
                                    std::function<void()> onComplete = nullptr);
    /**
     * @brief アルファ透過付きスクリーンキャプチャを予約する
     * @param[in] filePath 出力先ファイルパス
     * @param[in] onComplete 保存完了時コールバック
     * @return 予約に成功した場合 true
     */
    bool RequestCaptureWithAlpha(const std::wstring& filePath, std::function<void()> onComplete = nullptr);
    /**
     * @brief 深度バッファのキャプチャを予約する
     * @param[in] filePath 出力先ファイルパス
     * @param[in] onComplete 保存完了時コールバック
     * @return 予約に成功した場合 true
     */
    bool RequestCaptureDepth(const std::wstring& filePath, std::function<void()> onComplete = nullptr);

    // 内部用のフック呼び出し（描画パイプラインから呼ばれる）
    /**
     * @brief OnPreUIDraw を実行する。
     */
    void OnPreUIDraw(ID3D12GraphicsCommandList* commandList, Irufemi::RenderTexture* mainRenderTexture);
    /**
     * @brief OnPostUIDraw を実行する。
     */
    void OnPostUIDraw(ID3D12GraphicsCommandList* commandList, ID3D12Resource* backBuffer);
    /**
     * @brief OnPostDepthDraw を実行する。
     */
    void OnPostDepthDraw(ID3D12GraphicsCommandList* commandList, ID3D12Resource* depthBuffer);

    // スカイボックス等を除外するためのフラグ取得
    /**
     * @brief IsCaptureWithAlphaRequested かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsCaptureWithAlphaRequested() const;

    // メタデータ生成用
    /**
     * @brief RecordMetadata を実行する。
     */
    void RecordMetadata(IrufemiEngine* engine);

private:
    /**
     * @brief PostDraw完了後のメインスレッドで予約されたリードバックを安全に実行し、PNGエンコードを非同期委譲する
     */
    void EnqueueReadbackTask(ID3D12Resource* sourceResource, D3D12_RESOURCE_STATES currentState,
                             const ScreenCaptureRequest& req);
    /**
     * @brief GenerateMetadataJson を実行する。
     */
    void GenerateMetadataJson(const std::wstring& imagePath, const std::string& metadataJson);

    /**
     * @brief コピー用バッファが存在し、コピー元と一致しているか確認し、必要なら再生成する。
     */
    bool EnsureCopyBuffer(Microsoft::WRL::ComPtr<ID3D12Resource>& buffer, ID3D12Resource* sourceResource,
                          DXGI_FORMAT overrideFormat = DXGI_FORMAT_UNKNOWN);

private:
    /**
     * @struct PendingReadbackTask
     * @brief GPUコピー完了待ちのリードバックバッファおよび出力リクエスト情報
     */
    struct PendingReadbackTask {
        ID3D12Resource* sourceResource = nullptr;
        D3D12_RESOURCE_STATES currentState = D3D12_RESOURCE_STATE_COMMON;
        ScreenCaptureRequest request;
        std::string metadataJson;
    };

    DirectXCommon* dxCommon_ = nullptr;
    ThreadPool* threadPool_ = nullptr;

    Synchronized<std::vector<ScreenCaptureRequest>> pendingRequests_;

    // キャプチャ中の多重実行を防ぐためのフラグやバッファ管理
    std::atomic<bool> isEncoding_{false};
    std::optional<PendingReadbackTask> pendingReadback_;
    std::future<void> encodeFuture_;

    // 中間コピー用バッファ (解像度やタイミングが異なるため分離管理)
    Microsoft::WRL::ComPtr<ID3D12Resource> colorCopyBufferWithoutUI_;
    Microsoft::WRL::ComPtr<ID3D12Resource> colorCopyBufferWithUI_;
    Microsoft::WRL::ComPtr<ID3D12Resource> depthCopyBuffer_;

    // 一時的に記録しておくメタデータ内容
    std::string currentMetadataJson_;
};

} // namespace Irufemi
