#pragma once
#include "Renderer/Pipeline/RenderGraph/IRenderPass.h"
#include <vector>
#include <memory>
#include <unordered_map>
#include <d3d12.h>
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"
#include "Renderer/Pipeline/RenderGraph/TransientResourceManager.h"

#include "Renderer/Pipeline/RenderGraph/LambdaRenderPass.h"

namespace Irufemi {

class IrufemiEngine;
class DrawManager;
class DirectXCommon;
class RenderTexture;

/**
 * @struct RenderGraphFrameStats
 * @brief RenderGraph の1フレーム実行統計（読み取り専用・ベンチマークおよび診断用）
 */
struct RenderGraphFrameStats {
    uint32_t executedPassCount = 0;      ///< 実行されたレンダーパス数
    uint32_t culledPassCount = 0;        ///< Dead Pass Elimination によりカリングされたパス数
    uint32_t transitionBarrierCount = 0; ///< 自動発行された TransitionBarrier の総数
    uint32_t aliasingBarrierCount = 0;   ///< 自動発行された AliasingBarrier の総数
    TransientMemoryStats memoryStats{};  ///< 一時リソースヒープのエイリアシングメモリ統計
};

/**
 * @class RenderGraph
 * @brief 描画パス（RenderPass）を管理し、順次実行するクラス
 * @details 各パスの Setup を通じてリソースの使用状態を記録し、Execute
 * 時に自動でリソースバリア（Transition）を発行します。
 */
class RenderGraph {
public:
    /// @brief コンストラクタ・デストラクタ
    RenderGraph() = default;
    ~RenderGraph() = default;

    /**
     * @brief 描画パスをグラフに登録する
     * @param[in] pass 登録する IRenderPass を実装したクラスのユニークポインタ
     */
    void AddPass(std::unique_ptr<IRenderPass> pass);

    /**
     * @brief ラムダ式を用いてインラインでパスを登録する（Unreal Engine RDG 準拠）
     */
    template <typename SetupFn, typename ExecFn> void AddPass(const std::string& name, SetupFn&& setup, ExecFn&& exec) {
        passes_.push_back(
            std::make_unique<LambdaRenderPass>(name, std::forward<SetupFn>(setup), std::forward<ExecFn>(exec)));
    }

    /**
     * @brief 登録されたすべてのパスを順に実行する
     * @param[in] drawManager 描画コマンドを発行するための DrawManager
     * @param[in] engine エンジン本体
     */
    void Execute(Irufemi::DrawManager* drawManager, IrufemiEngine* engine);

    /**
     * @brief 登録されているすべてのパスを破棄する
     */
    void ClearPasses();

    /**
     * @brief リソースのステート追跡をリセットする（フレーム開始時などに呼ぶ）
     */
    void ResetStates();

    /**
     * @brief リサイズ時に一時リソースキャッシュとステートをクリアする
     */
    void OnResize();

#ifdef USE_IMGUI
    /**
     * @brief デバッグUIの描画
     */
    void DebugUI();
#endif

    /**
     * @brief グラフ構築時に一時リソースの仮想ハンドルを即座に作成・取得する
     */
    TransientResourceHandle CreateTransientResource(const std::string& name, const D3D12_RESOURCE_DESC& desc,
                                                    const D3D12_CLEAR_VALUE* clearValue = nullptr) {
        return builder_.CreateTransientResource(name, desc, clearValue);
    }

    /**
     * @brief 既存の一時リソースがあればそのハンドルを返し、なければ新規作成する
     */
    TransientResourceHandle GetOrCreateTransientResource(const std::string& name, const D3D12_RESOURCE_DESC& desc,
                                                         const D3D12_CLEAR_VALUE* clearValue = nullptr) {
        return builder_.GetOrCreateTransientResource(name, desc, clearValue);
    }

    /**
     * @brief 名前から一時リソースハンドルを検索する
     */
    TransientResourceHandle FindTransientResource(const std::string& name) const {
        return builder_.FindTransientResource(name);
    }

    /**
     * @brief 一時リソースの記述情報（D3D12_RESOURCE_DESC）を取得する
     */
    const D3D12_RESOURCE_DESC* GetTransientDesc(TransientResourceHandle handle) const {
        const auto& descs = builder_.GetTransientDescs();
        if (handle < descs.size()) {
            return &descs[handle].desc;
        }
        return nullptr;
    }

    /**
     * @brief 描画実行時に一時リソースの実際のポインタを取得する
     */
    ID3D12Resource* GetTransientResource(TransientResourceHandle handle) {
        if (handle < transientPhysicalResources_.size()) {
            return transientPhysicalResources_[handle];
        }
        return nullptr;
    }

    /**
     * @brief 一時リソースの RenderTexture ラッパーを取得する（RTVやSRVが必要な場合）
     */
    Irufemi::RenderTexture* GetTransientRenderTexture(TransientResourceHandle handle) {
        if (handle < transientRenderTextures_.size()) {
            return transientRenderTextures_[handle].get();
        }
        return nullptr;
    }

    /**
     * @brief TransientResourceManagerの初期化
     */
    void InitializeTransientResourceManager(Irufemi::DirectXCommon* dxCommon);
    /**
     * @brief TransientResourceManager を取得する。
     * @return 取得された TransientResourceManager
     */
    TransientResourceManager* GetTransientResourceManager() {
        return transientResourceManager_.get();
    }

    /**
     * @brief 特定のリソースの現在のステートを登録する（初期ステートの通知用）
     */
    void SetInitialResourceState(ID3D12Resource* resource, D3D12_RESOURCE_STATES state);

    /**
     * @brief 描画終了後に、特定のリソースを特定のステートに戻すよう要求する
     */
    void SetFinalResourceState(ID3D12Resource* resource, D3D12_RESOURCE_STATES state);

    /**
     * @struct TrackedResource
     * @brief RenderGraph が自動バリア解決のために内部追跡するリソース情報
     */
    struct TrackedResource {
        D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
        bool isBuffer = false;
    };

    /**
     * @brief リソースの現在の追跡ステートを取得する
     */
    D3D12_RESOURCE_STATES GetResourceState(ID3D12Resource* resource) const {
        auto it = resourceStates_.find(resource);
        if (it != resourceStates_.end()) {
            return it->second.state;
        }
        return D3D12_RESOURCE_STATE_COMMON; // 未追跡の場合はデフォルトを返す
    }

    /**
     * @brief パスの自動カリング（Dead Pass Elimination）の有効・無効を設定する
     * @param[in] enabled true で有効化（デフォルト）、false で全パスを強制実行
     */
    void SetPassCullingEnabled(bool enabled) {
        enablePassCulling_ = enabled;
    }

    /**
     * @brief パスの自動カリング（Dead Pass Elimination）が有効かどうかを取得する
     * @return 有効であれば true
     */
    bool IsPassCullingEnabled() const {
        return enablePassCulling_;
    }

    /**
     * @brief 直近フレームの RenderGraph 実行・メモリエイリアシング統計を取得する（読み取り専用）
     * @return 直近フレーム統計
     */
    const RenderGraphFrameStats& GetLastFrameStats() const {
        return lastFrameStats_;
    }

private:
    RenderGraphBuilder builder_;
    std::vector<std::unique_ptr<IRenderPass>> passes_;
    std::unordered_map<ID3D12Resource*, TrackedResource> resourceStates_;
    std::unordered_map<ID3D12Resource*, D3D12_RESOURCE_STATES> finalResourceStates_;

    std::unique_ptr<TransientResourceManager> transientResourceManager_;
    std::vector<ID3D12Resource*> transientPhysicalResources_;
    std::vector<std::unique_ptr<Irufemi::RenderTexture>> transientRenderTextures_;
    RenderGraphFrameStats lastFrameStats_{};
    bool enablePassCulling_ = true;
};

} // namespace Irufemi
