#include "Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Math/MathFunction.h"
#include <algorithm>

namespace Irufemi {

std::vector<VirtualEntityManagerComponent*> VirtualEntityManagerComponent::instances_;

VirtualEntityManagerComponent::VirtualEntityManagerComponent() {
    instances_.push_back(this);
}

VirtualEntityManagerComponent::~VirtualEntityManagerComponent() {
    CleanUpPool();
    auto it = std::find(instances_.begin(), instances_.end(), this);
    if (it != instances_.end()) {
        instances_.erase(it);
    }
}

void VirtualEntityManagerComponent::OnDestroy() {
    CleanUpPool();
}

void VirtualEntityManagerComponent::CleanUpPool() {
    if (pool_) {
        pool_->ForEach([](const std::shared_ptr<GameObject>& obj) {
            if (obj && !obj->IsDestroyed()) {
                obj->Destroy();
            }
        });
        pool_.reset();
    }
    activeHandles_.clear();
}

int32_t VirtualEntityManagerComponent::GetTotalActiveVirtualInstances() {
    int32_t total = 0;
    for (auto* instance : instances_) {
        total += instance->activeInstanceCount_;
    }
    return total;
}

/**
 * @brief 初期化処理
 * @details JSONシリアライズ等で既にアタッチされている場合も考慮し、
 *          VirtualEntityManagerが必要とするGPUカリング設定を確実にオーバーライドします。
 */
void VirtualEntityManagerComponent::Initialize() {
    OnAwake();
}

void VirtualEntityManagerComponent::OnAwake() {
    if (!gameObject_) {
        return;
    }
    batchRenderer_ = gameObject_->GetComponent<ModelBatchRendererComponent>();
    if (!batchRenderer_) {
        batchRenderer_ = gameObject_->AddComponent<ModelBatchRendererComponent>().get();
    }
    // 依存関係にあるレンダラに対して、インスタンス生成元に依存せず確実にGPUカリングを有効化する
    batchRenderer_->SetUseGPUCulling(true);
}

void VirtualEntityManagerComponent::Setup(int32_t poolSize, int32_t maxVirtualInstances,
                                          std::function<std::shared_ptr<GameObject>()> factory) {
    maxPoolSize_ = poolSize;
    maxVirtualInstances_ = maxVirtualInstances;

    // 仮想データ（dense_/sparse_）と実体（GameObject）を完全に別枠で管理する2層構造を構築。
    // 重い GameObject を別枠の ObjectPool に分離することで、dense_ の1要素を軽量に保ち連続メモリ走査を高速化する。
    pool_ = std::make_unique<ObjectPool<GameObject>>(poolSize, factory);

    // Sparse Set の初期化:
    // - dense_ : 生存中の仮想データのみを隙間なく詰める密配列（毎フレームの描画バッチ転送用）
    // - sparse_: 仮想ID -> dense_ 添字の変換表（未存在時は -1）
    activeHandles_.clear();
    dense_.clear();
    dense_.reserve(maxVirtualInstances_);
    sparse_.assign(maxVirtualInstances_, -1);

    // 削除済みIDを O(1) で再利用するための空きIDキューを初期化
    std::queue<int32_t> empty;
    std::swap(freeIds_, empty);
    for (int32_t i = 0; i < maxVirtualInstances_; ++i) {
        freeIds_.push(i);
    }
}

size_t VirtualEntityManagerComponent::PrewarmPool(size_t count) {
    return pool_ ? pool_->Prewarm(count) : 0;
}

int32_t VirtualEntityManagerComponent::AddVirtualInstance(const Irufemi::Vector3& pos, const Irufemi::Vector3& rot,
                                                          const Irufemi::Vector3& scale) {
    if (freeIds_.empty()) {
        return -1; // 仮想上限到達
    }

    int32_t id = freeIds_.front();
    freeIds_.pop();

    // 非実体化（未昇格）の軽量データを作成（当たり判定やコンポーネントは持たず座標・姿勢のみ）
    VirtualInstance vi;
    vi.id = id;
    vi.position = pos;
    vi.rotation = rot;
    vi.scale = scale;
    vi.isPromoted = false;
    vi.isDestroyed = false;
    vi.promotedHandle = ObjectPool<GameObject>::Handle();

    // dense_ の末尾へ詰めて配置し、sparse_[id] にその格納インデックスを記録（検索・追加ともに O(1)）
    dense_.push_back(vi);
    sparse_[id] = static_cast<int32_t>(dense_.size() - 1);

    return id;
}

void VirtualEntityManagerComponent::RemoveVirtualInstance(int32_t id) {
    int32_t denseIndex = GetSparseIndex(id);
    if (denseIndex == -1) {
        return; // 範囲外またはすでに存在しない
    }

    // 昇格中（実体化済み）であれば、先に GameObject を非アクティブ化してプールへ返却する
    auto& vi = dense_[denseIndex];
    if (vi.isPromoted && vi.promotedHandle.IsValid()) {
        auto obj = pool_ ? pool_->Resolve(vi.promotedHandle) : nullptr;
        if (obj) {
            obj->SetIsActive(false);
            activeHandles_.erase(obj.get());
            if (gameObject_) {
                gameObject_->RemoveChild(obj);
            }
        }
        if (pool_) {
            pool_->Release(vi.promotedHandle);
        }
        vi.promotedHandle = ObjectPool<GameObject>::Handle();
    }

    // Sparse Set の O(1) 削除（スワップ＆ポップ）:
    // 通常の vector::erase のように後続要素をシフトせず、末尾要素を穴へ上書きして pop_back する。
    // 移動してきた末尾要素の sparse_ 索引だけを更新することで、dense_ の連続メモリを維持する。
    int32_t lastDenseIndex = static_cast<int32_t>(dense_.size() - 1);
    if (denseIndex != lastDenseIndex) {
        dense_[denseIndex] = dense_[lastDenseIndex];
        sparse_[dense_[denseIndex].id] = denseIndex;
    }

    dense_.pop_back();
    sparse_[id] = -1;  // 削除済みマーク
    freeIds_.push(id); // IDを解放して再利用可能にする
}

std::shared_ptr<GameObject> VirtualEntityManagerComponent::Promote(int32_t id) {
    if (!pool_) {
        return nullptr;
    }
    // 1. sparse_ から dense_ 上の仮想データを O(1) で特定
    int32_t denseIndex = GetSparseIndex(id);
    if (denseIndex == -1) {
        return nullptr;
    }

    auto& vi = dense_[denseIndex];
    if (!vi.isDestroyed && !vi.isPromoted) {
        // 2. 別枠の ObjectPool から空きスロットの Handle を O(1) で借りる
        //    （未生成スロットの初回利用時のみ factory_ が実行され、2回目以降は動的確保ゼロ）
        auto handle = pool_->Acquire();
        if (handle.IsValid()) {
            auto obj = pool_->Resolve(handle);
            if (obj) {
                // 3. 既に全コンポーネント装着済みの GameObject を有効化し、仮想データの座標・姿勢を引き継ぐ
                //    （プレイ中の AddComponent を排除してスパイクを防ぐ）
                obj->SetIsActive(true);
                auto t = obj->GetComponent<TransformComponent>();
                if (t) {
                    t->SetPosition(vi.position);
                    t->SetRotation(vi.rotation);
                    t->SetScale(vi.scale);
                }
                // 4. dense_ 側に昇格中フラグと貸出 Handle を記録（Update での二重描画を防止）
                vi.isPromoted = true;
                vi.promotedHandle = handle;
                activeHandles_[obj.get()] = handle;
                // 5. シーンツリーへ接続（Update 時の昇格済み描画走査およびコンポーネント更新の対象になる）
                if (gameObject_) {
                    gameObject_->AddChild(obj);
                }
                return obj;
            }
        }
    }
    return nullptr;
}

void VirtualEntityManagerComponent::OnRegisterProperties() {
    RegisterProperty("Active Instances (Batch)", &activeInstanceCount_);
}

void VirtualEntityManagerComponent::Demote(int32_t id) {
    int32_t denseIndex = GetSparseIndex(id);
    if (denseIndex == -1) {
        return;
    }

    auto& vi = dense_[denseIndex];
    if (vi.isPromoted && vi.promotedHandle.IsValid()) {
        auto obj = pool_ ? pool_->Resolve(vi.promotedHandle) : nullptr;
        if (obj) {
            // 1. 実体側で更新された最新 Transform を仮想データへ書き戻し、降格時の位置ワープを防ぐ
            auto t = obj->GetComponent<TransformComponent>();
            if (t) {
                vi.position = t->GetPosition();
                vi.rotation = t->GetRotation();
                vi.scale = t->GetScale();
            }

            // 2. GameObject を非アクティブ化してシーンツリーから切り離す（破棄せずプールで再利用する）
            obj->SetIsActive(false);
            activeHandles_.erase(obj.get());
            if (gameObject_) {
                gameObject_->RemoveChild(obj);
            }
        }

        // 3. プールへ返却（世代をインクリメントして古い Handle を無効化）し、非実体化状態へ戻す
        if (pool_) {
            pool_->Release(vi.promotedHandle);
        }

        vi.promotedHandle = ObjectPool<GameObject>::Handle();
        vi.isPromoted = false;
    }
}

void VirtualEntityManagerComponent::ReleaseGameObject(const std::shared_ptr<GameObject>& obj) {
    // 仮想IDに紐付いていない実体が返却された場合の安全フォールバック
    if (obj) {
        obj->SetIsActive(false);
        if (pool_) {
            auto it = activeHandles_.find(obj.get());
            if (it != activeHandles_.end()) {
                pool_->Release(it->second);
                activeHandles_.erase(it);
                if (gameObject_) {
                    gameObject_->RemoveChild(obj);
                }
            }
        }
    }
}

void VirtualEntityManagerComponent::SyncRenderState() {
    if (!batchRenderer_ && gameObject_) {
        batchRenderer_ = gameObject_->GetComponent<ModelBatchRendererComponent>();
    }
    if (!batchRenderer_) {
        return;
    }
    // コンポーネント登録順によらず、モデルリソースの事前初期化を確定してから初回インスタンスを提出
    batchRenderer_->SyncRenderState();
    SubmitInstancesToBatch();
}

void VirtualEntityManagerComponent::Update() {
    if (!batchRenderer_) {
        return;
    }

    auto engine = GetEngine();
    if (engine && engine->IsSimulationPaused()) {
        return; // ポーズ中は前フレームのバッチインスタンスをそのまま保持
    }

    SubmitInstancesToBatch();
}

void VirtualEntityManagerComponent::SubmitInstancesToBatch() {
    if (!batchRenderer_ || !gameObject_) {
        return;
    }

    activeInstanceCount_ = static_cast<int32_t>(dense_.size());

    batchRenderer_->ClearInstances();

    // 1. 非実体化（未昇格）インスタンスの描画登録:
    //    dense_ は連続メモリのため高速に走査できる。
    //    isPromoted == true の要素は下の GameObject 側で描画するためスキップし、二重描画を防ぐ。
    for (auto& vi : dense_) {
        if (!vi.isPromoted) {
            Irufemi::Transform t;
            t.translate = vi.position;
            t.rotate = vi.rotation;
            t.scale = vi.scale;
            batchRenderer_->AddInstance(t, static_cast<int32_t>(defaultEffectType_), defaultEffectParam_,
                                        defaultEnableMask_, virtualSaturation_);
        }
    }

    // 2. 実体化済み（昇格済み）インスタンスの描画登録:
    //    Promote 時に AddChild されているため GetChildren() で走査可能。
    //    Per-Instance Override: 子オブジェクトに有効な EffectMaskComponent が付いていれば個別属性を優先適用し、
    //    未設定・無効時はゼロコストでバッチ既定値（defaultEffectType_）へフォールバックする。
    for (auto& child : gameObject_->GetChildren()) {
        if (child && child->GetIsActive() && !child->IsDestroyed()) {
            auto t = child->GetComponent<TransformComponent>();
            if (t) {
                int32_t effectType = static_cast<int32_t>(defaultEffectType_);
                float effectParam = defaultEffectParam_;
                bool enableMask = defaultEnableMask_;
                if (auto maskComp = child->GetComponent<EffectMaskComponent>()) {
                    if (maskComp->GetEnableEffectMask() && maskComp->GetCustomEffectType() > 0) {
                        effectType = maskComp->GetCustomEffectType();
                        effectParam = maskComp->GetCachedEffectParam();
                        enableMask = true;
                    }
                }
                batchRenderer_->AddInstanceWorld(t->GetWorldMatrix(), effectType, effectParam, enableMask,
                                                 promotedSaturation_);
            }
        }
    }
}

} // namespace Irufemi
