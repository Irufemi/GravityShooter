#pragma once

#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#include <memory>
#include <chrono>
#include <vector>
#include <mutex>
#include <string>
#include <atomic>

#include "RHI/DirectX12/FrameRateController.h"
#include "RHI/DirectX12/ShaderManager.h"
#include "RHI/DirectX12/RootSignatureConfig.h"
#include <array>

#include "../../../externals/DirectXTex/DirectXTex.h"
#include "Renderer/Pipeline/PSOManager.h"
#include "RHI/DirectX12/DescriptorPool.h"
#include "Core/Math/Vector4.h"
#include "RHI/DirectX12/DXRootSignatureManager.h"

namespace Irufemi {

class IrufemiEngine;
class Log;
class GpuProfiler;
class DXCommandManager;
class DXSwapChainManager;

/**
 * @brief 同時実行フレーム数 (トリプルバッファリング)
 */
inline constexpr uint32_t kMaxFramesInFlight = 3;

/**
 * @class DirectXCommon
 * @brief DirectX 12 の基盤となる主要機能を管理するクラス
 * @details デバイス、コマンドキュー、スワップチェーン、デスクリプタヒープなどの初期化と管理を行います。
 */
class DirectXCommon {
public: // メンバ関数
    /**
     * @brief コンストラクタ
     */
    DirectXCommon();

    /**
     * @brief デストラクタ
     */
    ~DirectXCommon();

    DirectXCommon(const DirectXCommon&) = delete;
    DirectXCommon& operator=(const DirectXCommon&) = delete;

    /**
     * @brief 解放処理
     */
    void Finalize();

    /**
     * @brief GPUの全処理が完了するのを同期待機する
     */
    void WaitForGPU();

    /**
     * @brief 指定したフェンス値の完了を待機する（ワーカースレッドからの安全な非同期待機用）
     * @param[in] fenceValue 待機する目標フェンス値
     * @param[in] timeoutMs タイムアウトミリ秒（デフォルト1000ms）
     * @return 指定フェンス値に正常到達した場合は true、Device Removed やタイムアウト時は false
     */
    bool WaitForFenceValue(uint64_t fenceValue, DWORD timeoutMs = 1000);

    /**
     * @brief 初期化
     * @param[in] hwnd ウィンドウハンドル
     * @param[in] w クライアント領域の幅
     * @param[in] h クライアント領域の高さ
     */
    void Initialize(HWND hwnd, int32_t w, int32_t h);

    /**
     * @brief スワップチェーンのリサイズ
     */
    void ResizeSwapChain(int32_t width, int32_t height);

    /**
     * @brief シェーダーをすべて再コンパイル・再登録する（ホットリロード用）
     */
    void RegisterAllShaders();

    /**
     * @brief ロガーの設定
     */
    void SetLog(Log* log) {
        log_ = log;
    }

    /**
     * @brief バッファリソースの生成
     */
    Microsoft::WRL::ComPtr<ID3D12Resource> CreateBufferResource(size_t sizeInBytes);

    /**
     * @brief UAV用バッファリソースの生成
     */
    Microsoft::WRL::ComPtr<ID3D12Resource> CreateUAVBufferResource(size_t sizeInBytes);

    /**
     * @brief テクスチャデータのアップロード
     */
    Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureData(const Microsoft::WRL::ComPtr<ID3D12Resource>& texture,
                                                             const DirectX::ScratchImage& mipImages);

    /**
     * @brief テクスチャリソースの生成
     */
    Microsoft::WRL::ComPtr<ID3D12Resource> CreateTextureResource(const DirectX::TexMetadata& metadata);

    /**
     * @brief テクスチャファイルの読み込み
     * @param[in] filePath ファイルパス
     * @return 読み込んだ画像データ
     */
    static DirectX::ScratchImage LoadTexture(const std::string& filePath);

    /**
     * @brief テクスチャメタデータの取得（ヘッダのみ読み込み）
     * @param[in] filePath ファイルパス
     * @return メタデータ
     */
    static DirectX::TexMetadata GetTextureMetadata(const std::string& filePath);

    /**
     * @brief 深度ステンシルテクスチャリソースの生成
     */
    static Microsoft::WRL::ComPtr<ID3D12Resource>
    CreateDepthStencilTextureResource(const Microsoft::WRL::ComPtr<ID3D12Device>& device, int32_t width,
                                      int32_t height);

    /**
     * @brief 現在のバックバッファインデックスの取得
     */
    static UINT GetBackBufferIndex(const Microsoft::WRL::ComPtr<IDXGISwapChain4>& swapChain);

    /**
     * @brief デスクリプタヒープの生成
     */
    static Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>
    CreateDescriptorHeap(const Microsoft::WRL::ComPtr<ID3D12Device>& device, D3D12_DESCRIPTOR_HEAP_TYPE heapType,
                         UINT numDescriptors, bool shaderVisible);

    /**
     * @brief レンダーターゲットテクスチャリソースの生成
     */
    static Microsoft::WRL::ComPtr<ID3D12Resource>
    CreateRenderTextureResource(Microsoft::WRL::ComPtr<ID3D12Device> device, uint32_t width, uint32_t height,
                                DXGI_FORMAT format, const Irufemi::Vector4* clearColor);

    /**
     * @brief FPS固定のための初期化
     */
    void InitializeFixFPS() {
        if (fpsController_) {
            fpsController_->Initialize();
        }
    }

    /**
     * @brief FPS固定のための更新
     */
    void UpdateFixFPS() {
        if (fpsController_) {
            fpsController_->Update();
        }
    }

    /**
     * @brief リソースの遅延解放登録
     * @details GPUがリソースの使用を終えるまで解放を待機させます。
     */
    void ReleaseAfterFence(Microsoft::WRL::ComPtr<ID3D12Resource> resource);

    /**
     * @brief 任意のCOMオブジェクト（PSO等）の遅延解放登録
     * @details GPUが対象オブジェクトの使用を終えるまで解放を待機させます。
     */
    void ReleaseObjectAfterFence(Microsoft::WRL::ComPtr<IUnknown> object);

    /**
     * @brief リソース配列の一括遅延解放登録（全要素をムーブして安全に空にする）
     */
    template <size_t N> void ReleaseAfterFence(std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, N>& resources) {
        for (auto& res : resources) {
            if (res) {
                ReleaseAfterFence(std::move(res));
            }
        }
    }

    /**
     * @brief 待機中のリソースを解放する
     */
    void ClearPendingResources();

    /**
     * @brief RTVインデックスの解放
     * @param[in] index 解放するインデックス
     */
    void FreeRTVIndex(uint32_t index);

    /**
     * @brief DSVインデックスの解放
     * @param[in] index 解放するインデックス
     */
    void FreeDSVIndex(uint32_t index);

    /**
     * @brief SRV更新リクエストをキューに積む（スレッドセーフ）
     */
    void EnqueueSRVUpdate(const Microsoft::WRL::ComPtr<ID3D12Resource>& textureResource,
                          const D3D12_SHADER_RESOURCE_VIEW_DESC& srvDesc,
                          D3D12_CPU_DESCRIPTOR_HANDLE textureSrvHandleCPU);

    /**
     * @brief 保留中のSRV更新をメインスレッドで一括適用する
     */
    void FlushPendingSRVUpdates();

    /**
     * @brief エンジン本体へのポインタを設定
     */
    void SetEngine(IrufemiEngine* engine) {
        engine_ = engine;
    }

    /**
     * @brief エンジン本体へのポインタを取得
     */
    IrufemiEngine* GetEngine() const {
        return engine_;
    }

public: // ゲッター
    /** @name D3D12 コアオブジェクトの取得 */
    ///@{
    /// @brief D3D12 デバイスを取得する
    ID3D12Device* GetDevice() {
        return device_.Get();
    }
    /**
     * @brief CommandQueue を取得する。
     * @return 取得された CommandQueue
     */
    ID3D12CommandQueue* GetCommandQueue();
    /**
     * @brief CommandAllocator を取得する。
     * @return 取得された CommandAllocator
     */
    ID3D12CommandAllocator* GetCommandAllocator();
    /**
     * @brief CommandList を取得する。
     * @return 取得された CommandList
     */
    ID3D12GraphicsCommandList* GetCommandList();
    ///@}

    /** @name スワップチェーン関連の取得 */
    ///@{
    /// @brief スワップチェーンを取得する
    IDXGISwapChain4* GetSwapChain();
    /**
     * @brief SwapChainResources を取得する。
     * @return 取得された SwapChainResources
     */
    ID3D12Resource* GetSwapChainResources(UINT index);
    /**
     * @brief CurrentBackBufferIndex を取得する。
     * @return 取得された CurrentBackBufferIndex
     */
    UINT GetCurrentBackBufferIndex() const;
    /**
     * @brief RtvDesc を取得する。
     * @return 取得された RtvDesc
     */
    D3D12_RENDER_TARGET_VIEW_DESC GetRtvDesc() const;

    /**
     * @brief Tearingサポートの有無を取得する。
     * @return Tearingサポートの有無
     */
    bool IsTearingSupported() const;
    ///@}

    /** @name 同期・フェンス関連の取得 */
    ///@{
    /// @brief 同期用フェンスを取得する
    ID3D12Fence* GetFence();
    /**
     * @brief FenceEvent を取得する。
     * @return 取得された FenceEvent
     */
    HANDLE GetFenceEvent();
    /**
     * @brief FenceValue を取得する。
     * @return 取得された FenceValue
     */
    uint64_t GetFenceValue() const;
    /**
     * @brief FenceValue を取得する。
     * @return 取得された FenceValue
     */
    uint64_t GetFenceValue(uint32_t index) const;
    /**
     * @brief 現在フレームの FenceValue を設定する。
     */
    void SetFenceValue(uint64_t value);
    /**
     * @brief 指定フレームの FenceValue を設定する。
     */
    void SetFenceValue(uint32_t index, uint64_t value);
    /**
     * @brief 現在フレームの FenceValue を加算する。
     */
    void AdvanceFenceValue(uint64_t delta = 1);
    /**
     * @brief GlobalFenceValue を取得する。
     * @return 取得された GlobalFenceValue
     */
    uint64_t GetGlobalFenceValue() const;
    /**
     * @brief IncrementGlobalFence を実行する。
     */
    uint64_t IncrementGlobalFence();
    /**
     * @brief CurrentFrameFenceValue を取得する。
     * @return 取得された CurrentFrameFenceValue
     */
    uint64_t GetCurrentFrameFenceValue() const;
    ///@}

    /** @name デスクリプタヒープ・ハンドルの取得 */
    ///@{
    /// @brief SRV 用デスクリプタヒープを取得する
    ID3D12DescriptorHeap* GetSrvDescriptorHeap() {
        return srvPool_ ? srvPool_->GetHeap() : nullptr;
    }
    /**
     * @brief DsvDescriptorHeap を取得する。
     * @return 取得された DsvDescriptorHeap
     */
    ID3D12DescriptorHeap* GetDsvDescriptorHeap();
    /**
     * @brief SrvPool を取得する。
     * @return 取得された SrvPool
     */
    DescriptorPool* GetSrvPool() const {
        return srvPool_.get();
    }
    /**
     * @brief GPUプロファイラを取得する。
     * @return 取得された GPUプロファイラ
     */
    GpuProfiler* GetGpuProfiler() const {
        return gpuProfiler_.get();
    }
    /**
     * @brief RtvHandles を取得する。
     * @return 取得された RtvHandles
     */
    D3D12_CPU_DESCRIPTOR_HANDLE GetRtvHandles(UINT index) const;
    /**
     * @brief RTVCPUDescriptorHandle を取得する。
     * @return 取得された RTVCPUDescriptorHandle
     */
    D3D12_CPU_DESCRIPTOR_HANDLE GetRTVCPUDescriptorHandle(uint32_t index);
    /**
     * @brief RTVGPUDescriptorHandle を取得する。
     * @return 取得された RTVGPUDescriptorHandle
     */
    D3D12_GPU_DESCRIPTOR_HANDLE GetRTVGPUDescriptorHandle(uint32_t index);
    /**
     * @brief DSVCPUDescriptorHandle を取得する。
     * @return 取得された DSVCPUDescriptorHandle
     */
    D3D12_CPU_DESCRIPTOR_HANDLE GetDSVCPUDescriptorHandle(uint32_t index);
    /**
     * @brief DSVGPUDescriptorHandle を取得する。
     * @return 取得された DSVGPUDescriptorHandle
     */
    D3D12_GPU_DESCRIPTOR_HANDLE GetDSVGPUDescriptorHandle(uint32_t index);
    /**
     * @brief ReadOnlyDSVCPUDescriptorHandle を取得する。
     * @return 取得された ReadOnlyDSVCPUDescriptorHandle
     */
    D3D12_CPU_DESCRIPTOR_HANDLE GetReadOnlyDSVCPUDescriptorHandle();
    /**
     * @brief DepthSRVGPUHandle を取得する。
     * @return 取得された DepthSRVGPUHandle
     */
    D3D12_GPU_DESCRIPTOR_HANDLE GetDepthSRVGPUHandle() const {
        return srvPool_ ? srvPool_->GetGPUHandle(depthSRVIndex_) : D3D12_GPU_DESCRIPTOR_HANDLE{};
    }
    /**
     * @brief DepthSRVIndex を取得する。
     * @return 深度テクスチャのSRVインデックス
     */
    uint32_t GetDepthSRVIndex() const {
        return depthSRVIndex_;
    }
    ///@}

    /** @name ビューポート・矩形情報の取得 */
    ///@{
    /// @brief ビューポートを取得する
    const D3D12_VIEWPORT& GetViewport() const {
        return viewport_;
    }
    /**
     * @brief ScissorRect を取得する。
     * @return 取得された ScissorRect
     */
    const D3D12_RECT& GetScissorRect() const {
        return scissorRect_;
    }
    ///@}

    /** @name その他情報の取得 */
    ///@{
    /// @brief ウィンドウハンドルを取得する
    HWND GetHwnd() const {
        return hwnd_;
    }
    /**
     * @brief SwapChainDesc を取得する。
     * @return 取得された SwapChainDesc
     */
    DXGI_SWAP_CHAIN_DESC1 GetSwapChainDesc() const;
    /**
     * @brief RootSignature を取得する。
     * @return 取得された RootSignature
     */
    ID3D12RootSignature* GetRootSignature() const {
        return rootSignatureManager_ ? rootSignatureManager_->GetGraphicsRootSignature() : nullptr;
    }
    /**
     * @brief ClientWidth を取得する。
     * @return 取得された ClientWidth
     */
    int32_t GetClientWidth() const {
        return clientWidth_;
    }
    /**
     * @brief ClientHeight を取得する。
     * @return 取得された ClientHeight
     */
    int32_t GetClientHeight() const {
        return clientHeight_;
    }
    /**
     * @brief PSOManager を取得する。
     * @return 取得された PSOManager
     */
    PSOManager* GetPSOManager() {
        return psoManager_.get();
    }
    /**
     * @brief DepthStencilResource を取得する。
     * @return 取得された DepthStencilResource
     */
    ID3D12Resource* GetDepthStencilResource() const;
    /**
     * @brief ShaderManager を取得する。
     * @return 取得された ShaderManager
     */
    ShaderManager* GetShaderManager() const {
        return shaderManager_.get();
    }
    /**
     * @brief FPSController を取得する。
     * @return 取得された FPSController
     */
    FrameRateController* GetFPSController() const {
        return fpsController_.get();
    }
    /**
     * @brief FrameIndex を取得する。
     * @return 取得された FrameIndex
     */
    uint32_t GetFrameIndex() const {
        return frameIndex_;
    }
    /**
     * @brief AdvanceFrameIndex を実行する。
     */
    void AdvanceFrameIndex() {
        frameIndex_ = (frameIndex_ + 1) % kMaxFramesInFlight;
    }

    /**
     * @brief 使用中のGPUアダプタ名を取得する
     * @return GPUアダプタ名（UTF-8文字列）
     */
    const std::string& GetGpuAdapterName() const {
        return gpuAdapterName_;
    }

    /**
     * @brief 使用中のGPU専用ビデオメモリ（VRAM）容量をMB単位で取得する
     * @return 専用VRAM容量（MB）
     */
    uint64_t GetDedicatedVideoMemoryMB() const {
        return dedicatedVideoMemoryMB_;
    }
    ///@}

    /** @name Compute Shader 関連の取得 */
    ///@{
    /// @brief コンピュートシェーダー用ルートシグネチャを取得する
    ID3D12RootSignature* GetComputeRootSignature() const {
        return rootSignatureManager_ ? rootSignatureManager_->GetComputeRootSignature() : nullptr;
    }
    ///@}

    /**
     * @brief 初回描画時の遅延ハードウェアコンパイルを防止するためのウォームアップ実行
     */
    void PreWarmJITCompile();

    /**
     * @brief 任意のコマンドリストを同期的にアップロードキューで実行し待機します
     * @param[in] commands コマンドを記録する関数（ラムダ等）
     * @param[in] profileLabel プロファイリング用ラベル（任意）
     */
    void ExecuteUploadCommands(std::function<void(ID3D12GraphicsCommandList*)> commands,
                               const char* profileLabel = "UploadCommands");

    /**
     * @brief RTVインデックスの割り当て
     */
    uint32_t AllocateRTVIndex();

    /**
     * @brief DSVインデックスの割り当て
     */
    uint32_t AllocateDSVIndex();

private:
    /**
     * @brief デスクリプタヒープの生成（内部用）
     */
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> CreateDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE heapType,
                                                                      UINT numDescriptors, bool shaderVisible);

    /**
     * @brief CPUデスクリプタハンドルの取得
     */
    D3D12_CPU_DESCRIPTOR_HANDLE
    GetCPUDescriptorHandle(const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>& descriptorHeap, uint32_t descriptorSize,
                           uint32_t index);

    /**
     * @brief GPUデスクリプタハンドルの取得
     */
    D3D12_GPU_DESCRIPTOR_HANDLE
    GetGPUDescriptorHandle(const Microsoft::WRL::ComPtr<ID3D12DescriptorHeap>& descriptorHeap, uint32_t descriptorSize,
                           uint32_t index);

private: // 初期化用プライベートメソッド
    /** @name 初期化工程の分割 */
    ///@{
    /// @brief DirectX 12 デバッグレイヤーを有効化する
    void EnableDebugLayer();
    /**
     * @brief InitializeDXGI を実行する。
     */
    void InitializeDXGI();
    /**
     * @brief CreateDevice を実行する。
     */
    void CreateDevice();
    /**
     * @brief InfoQueue を設定する。
     */
    void SetInfoQueue();
    /**
     * @brief CreatePSOs を実行する。
     */
    void CreatePSOs();
    /**
     * @brief CreateDepthSRV を実行する。
     */
    void CreateDepthSRV();
    ///@}

private: // メンバ変数
    // --- Window ---

    HWND hwnd_{};
    // 画面横幅
    int32_t clientWidth_ = 1280;
    // 画面縦幅
    int32_t clientHeight_ = 720;

    // ビューポート
    D3D12_VIEWPORT viewport_ = D3D12_VIEWPORT{};
    // シザー矩形
    D3D12_RECT scissorRect_ = D3D12_RECT{};

    // --- D3D Device & Core ---

    // DXGIファクトリー
    Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D12Debug1> debugController_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D12Device> device_ = nullptr;
    std::unique_ptr<DXCommandManager> commandManager_ = nullptr;
    std::unique_ptr<DXSwapChainManager> swapChainManager_ = nullptr;

    // --- SRV Descriptor Pool ---

    std::unique_ptr<DescriptorPool> srvPool_ = nullptr;
    uint32_t depthSRVIndex_ = DescriptorPool::kInvalid;

    std::unique_ptr<DXRootSignatureManager> rootSignatureManager_ = nullptr;

    // --- Synchronization --

    uint32_t frameIndex_ = 0;

    // Log(ポインタ参照)
    Log* log_ = nullptr;

    // PSO 管理インスタンス
    std::unique_ptr<PSOManager> psoManager_ = nullptr;

    // --- Compute Shader ---
    // コンピュートシェーダはPSOManagerで一元管理されるようになりました

    // --- 制御用クラス ---
    std::unique_ptr<FrameRateController> fpsController_ = nullptr;
    std::unique_ptr<ShaderManager> shaderManager_ = nullptr;
    std::unique_ptr<GpuProfiler> gpuProfiler_ = nullptr;

    // --- リソース遅延解放用 ---
    struct PendingResource {
        uint64_t fenceValue = 0;
        Microsoft::WRL::ComPtr<IUnknown> resource;
    };
    std::vector<PendingResource> pendingResources_;

    /**
     * @struct PendingSRVUpdate
     * @brief ワーカースレッド等から要求された遅延SRV作成・更新リクエスト構造体
     */
    struct PendingSRVUpdate {
        Microsoft::WRL::ComPtr<ID3D12Resource> textureResource;
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
        D3D12_CPU_DESCRIPTOR_HANDLE textureSrvHandleCPU{};
    };
    std::vector<PendingSRVUpdate> pendingSRVUpdates_;
    std::mutex pendingSRVMutex_;

    // --- スレッド安全用 ---
    std::mutex pendingMutex_;

    // --- 非同期転送用 ---

    // エンジン本体への参照
    IrufemiEngine* engine_ = nullptr;

    // GPUアダプタ情報（プロファイラ・ベンチマーク環境出力用キャッシュ）
    std::string gpuAdapterName_ = "Unknown GPU";
    uint64_t dedicatedVideoMemoryMB_ = 0;
};

} // namespace Irufemi
