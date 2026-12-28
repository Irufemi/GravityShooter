#pragma once

#include <d3d12.h>
#include <wrl.h>
#include <cstdint>
#include <mutex>
#include <atomic>
#include <functional>

namespace Irufemi {

// 前方宣言
class DirectXCommon;
class GpuProfiler;

/**
 * @class DXCommandManager
 * @brief DirectX12のコマンドキュー、コマンドリスト、フェンスの生成と管理を行うクラス
 */
class DXCommandManager {
public:
    /// @brief コンストラクタ・デストラクタ（破棄時に自動解放）
    DXCommandManager() = default;
    ~DXCommandManager() {
        Finalize();
    }

    /**
     * @brief 初期化処理。コマンドキュー、アロケータ、コマンドリスト、フェンスを生成
     * @param[in] device D3D12デバイス
     */
    void Initialize(ID3D12Device* device);

    /**
     * @brief 解放処理。GPUの完了を待機し、Win32イベントハンドルおよびCOMリソースを安全に破棄
     */
    void Finalize();

    /**
     * @brief GPUの全処理が完了するのを同期待機する
     */
    void WaitForGPU();

    /**
     * @brief 指定したフェンス値の完了をスレッドセーフに待機する（ワーカースレッド等からの非同期同期用）
     * @param[in] fenceValue 待機するフェンス目標値
     * @param[in] timeoutMs タイムアウトミリ秒（デフォルト1000ms。永久フリーズを防止）
     * @return 指定フェンス値に正常到達した場合は true、Device Removed (UINT64_MAX) やタイムアウト時は false
     */
    bool WaitForFenceValue(uint64_t fenceValue, DWORD timeoutMs = 1000);

    /**
     * @brief 任意のコマンドリストを同期的にアップロードキューで実行し待機します
     * @param[in] commands コマンドを記録する関数（ラムダ等）
     * @param[in] profileLabel プロファイリング用ラベル（任意）
     */
    void ExecuteUploadCommands(std::function<void(ID3D12GraphicsCommandList*)> commands,
                               const char* profileLabel = "UploadCommands");

    /**
     * @brief アップロード計測用の GpuProfiler を設定する（非所有ポインタ）
     * @param[in] profiler GpuProfiler ポインタ（解放時は nullptr を設定）
     */
    void SetGpuProfiler(GpuProfiler* profiler) {
        gpuProfiler_ = profiler;
    }

public: // ゲッター・セッター
    /** @brief メインのコマンドキューを取得する */
    ID3D12CommandQueue* GetCommandQueue() const {
        return commandQueue_.Get();
    }
    /** @brief 指定フレームインデックスのコマンドアロケータを取得する */
    ID3D12CommandAllocator* GetCommandAllocator(uint32_t frameIndex) const;
    /** @brief メインのコマンドリストを取得する */
    ID3D12GraphicsCommandList* GetCommandList() const {
        return commandList_.Get();
    }

    /** @brief フレーム同期用フェンスを取得する */
    ID3D12Fence* GetFence() const {
        return fence_.Get();
    }
    /** @brief フェンス待機用のWin32イベントハンドルを取得する */
    HANDLE GetFenceEvent() const {
        return fenceEvent_;
    }

    /** @brief 指定フレームのフェンス値を取得する */
    uint64_t GetFenceValue(uint32_t frameIndex) const;
    /** @brief 指定フレームのフェンス値を設定する */
    void SetFenceValue(uint32_t frameIndex, uint64_t value);
    /** @brief 指定フレームのフェンス値を加算する */
    void AdvanceFenceValue(uint32_t frameIndex, uint64_t delta = 1);

    /** @brief 現在のグローバルフェンス値を取得する */
    uint64_t GetGlobalFenceValue() const {
        return globalFenceValue_;
    }
    /** @brief グローバルフェンス値をインクリメントして新しい値を返す */
    uint64_t IncrementGlobalFence() {
        return ++globalFenceValue_;
    }

    /** @brief アップロード専用のコマンドアロケータを取得する */
    ID3D12CommandAllocator* GetUploadCommandAllocator() const {
        return uploadCommandAllocator_.Get();
    }
    /** @brief アップロード専用のコマンドリストを取得する */
    ID3D12GraphicsCommandList* GetUploadCommandList() const {
        return uploadCommandList_.Get();
    }
    /** @brief アップロード専用のフェンスを取得する */
    ID3D12Fence* GetUploadFence() const {
        return uploadFence_.Get();
    }
    /** @brief アップロード用フェンス値を取得する */
    uint64_t GetUploadFenceValue() const {
        return uploadFenceValue_;
    }
    /** @brief アップロード用フェンス値をインクリメントする */
    void IncrementUploadFenceValue() {
        uploadFenceValue_++;
    }

private:
    Microsoft::WRL::ComPtr<ID3D12Device> device_ = nullptr;

    // --- メインコマンド系 ---
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue_ = nullptr;
    std::vector<Microsoft::WRL::ComPtr<ID3D12CommandAllocator>> commandAllocators_;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList_ = nullptr;

    // --- 同期・フェンス系 ---
    Microsoft::WRL::ComPtr<ID3D12Fence> fence_ = nullptr;
    std::vector<uint64_t> fenceValues_;
    std::atomic<uint64_t> globalFenceValue_{0};
    HANDLE fenceEvent_ = nullptr;

    // --- 非同期転送（アップロード）系 ---
    // NOTE: データ保護ではなく、バックグラウンドスレッドからのテクスチャ等のアップロードコマンド記録と
    // GPU実行シーケンスを直列化するクリティカルセクションのため生の std::mutex を使用しています。
    std::mutex uploadMutex_;
    Microsoft::WRL::ComPtr<ID3D12CommandAllocator> uploadCommandAllocator_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> uploadCommandList_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D12Fence> uploadFence_ = nullptr;
    uint64_t uploadFenceValue_ = 0;
    HANDLE uploadFenceEvent_ = nullptr;
    GpuProfiler* gpuProfiler_ = nullptr;
};

} // namespace Irufemi
