#include "Combat/BossBulletManagerComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/BaseScene.h"
#include "Player/GravityPlayerComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "Combat/IDamageable.h"
#include "Environment/DestructibleEnvironmentComponent.h"
#include "Environment/DebrisComponent.h"
#include "Physics/CollisionManager.h"
#include "Framework/Component/Collider/ColliderComponent.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Core/Utility/Log.h"
#include "Effects/EffectManagerComponent.h"
#include "Framework/Prefab/PrefabManager.h"
#include <iostream>
#include <algorithm>
#include <limits>
BossBulletManagerComponent::BossBulletManagerComponent() {}

void BossBulletManagerComponent::Initialize() {
    if (!gameObject_) {
        return;
    }
    std::shared_ptr<Irufemi::VirtualEntityManagerComponent> vm;
    for (const auto& comp : gameObject_->GetComponents()) {
        if (auto found = std::dynamic_pointer_cast<Irufemi::VirtualEntityManagerComponent>(comp)) {
            vm = found;
            break;
        }
    }
    if (!vm) {
        vm = gameObject_->AddComponent<Irufemi::VirtualEntityManagerComponent>();
    }
    virtualManager_ = vm;

    std::string modelToLoad = bulletModelPath_;

    // プレハブパス指定がある場合、プレハブ定義からモデルパスやパラメータを解決
    if (!bulletPrefabPath_.empty()) {
        if (auto engine = GetEngine()) {
            if (auto pm = engine->GetPrefabManager()) {
                if (auto jsonPtr = pm->GetPrefabJson(bulletPrefabPath_)) {
                    const auto& j = *jsonPtr;
                    if (j.contains("components") && j["components"].is_array()) {
                        for (const auto& compJson : j["components"]) {
                            std::string type = compJson.value("type", "");
                            if (type == "MeshRendererComponent" && compJson.contains("data")) {
                                std::string modelPath = compJson["data"].value("modelPath", "");
                                if (!modelPath.empty()) {
                                    modelToLoad = modelPath;
                                }
                            } else if (type == "SphereColliderComponent" && compJson.contains("data")) {
                                hitRadius_ = compJson["data"].value("radius", hitRadius_);
                            } else if (type == "TransformComponent" && compJson.contains("data")) {
                                if (compJson["data"].contains("scale") && compJson["data"]["scale"].is_array() &&
                                    compJson["data"]["scale"].size() >= 3) {
                                    bulletScale_.x = compJson["data"]["scale"][0].get<float>();
                                    bulletScale_.y = compJson["data"]["scale"][1].get<float>();
                                    bulletScale_.z = compJson["data"]["scale"][2].get<float>();
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // バッチレンダラに弾モデルを設定し、弾色（紫色等）を反映
    if (auto batchRenderer = gameObject_->GetComponent<Irufemi::ModelBatchRendererComponent>()) {
        batchRenderer->LoadModel(modelToLoad);
        batchRenderer->SetColor(bulletColor_);
    }

    auto factory = [this]() -> std::shared_ptr<Irufemi::GameObject> {
        return GetGameObject() ? GetGameObject()->Instantiate(bulletPrefabPath_) : nullptr;
    };
    vm->Setup(0, maxBullets_, factory);

    bulletDataList_.resize(maxBullets_);
    activeVirtualIds_.clear();
    activeVirtualIds_.reserve(maxBullets_);
}

void BossBulletManagerComponent::Start() {
    // シーン開始時に依存マネージャーを事前解決（Updateループでの検索負荷を完全排除）
    if (auto scene = gameObject_->GetScene()) {
        if (auto go = scene->FindGameObject("EffectManager")) {
            effectManagerObj_ = go;
        }
    }
    if (auto batchRenderer = gameObject_->GetComponent<Irufemi::ModelBatchRendererComponent>()) {
        batchRenderer->SetColor(bulletColor_);
    }
}

void BossBulletManagerComponent::OnDestroy() {
    targetProxies_.clear();
    prefetchedColliders_.clear();
    effectManagerObj_.reset();
    virtualManager_.reset();
}

void BossBulletManagerComponent::Update() {
    auto vm = virtualManager_.lock();
    if (!vm) {
        return;
    }

    float dt = GetEngine() ? GetEngine()->GetGameDeltaTime() : 0.0f;
    if (dt <= 0.0f) {
        return; // ポーズ中（TimeScale == 0）は弾幕更新を完全停止
    }

    if (activeVirtualIds_.empty()) {
        return;
    }

    // 共通の爆発エフェクト処理ラムダ（プレハブデータから自動再生）
    auto playExplosion = [&](const Irufemi::Vector3& pos) {
        if (auto go = effectManagerObj_.lock(); go && !go->IsDestroyed()) {
            if (auto* effectMgr = go->GetComponent<EffectManagerComponent>()) {
                effectMgr->PlayEffect(hitEffectKey_, pos);
            }
        }
    };

    // --- Phase 1: 弾の移動 & 寿命判定 & 弾幕クラスタAABBの算出 ---
    Irufemi::Vector3 clusterMin = {(std::numeric_limits<float>::max)(), (std::numeric_limits<float>::max)(),
                                   (std::numeric_limits<float>::max)()};
    Irufemi::Vector3 clusterMax = {-(std::numeric_limits<float>::max)(), -(std::numeric_limits<float>::max)(),
                                   -(std::numeric_limits<float>::max)()};

    for (size_t i = 0; i < activeVirtualIds_.size();) {
        int32_t vid = activeVirtualIds_[i];
        auto& data = bulletDataList_[vid];
        data.lifeTimer -= dt;

        auto* vi = vm->GetInstance(vid);
        if (!vi || data.lifeTimer <= 0.0f) {
            if (vi) {
                playExplosion(vi->position);
            }
            ReleaseBullet(vid);
            // Swap-and-Pop による O(1) 削除
            activeVirtualIds_[i] = activeVirtualIds_.back();
            activeVirtualIds_.pop_back();
            continue;
        }

        vi->position += data.velocity * dt;

        // クラスタAABBの拡張（hitRadius_分も含める）
        clusterMin.x = (std::min)(clusterMin.x, vi->position.x - hitRadius_);
        clusterMin.y = (std::min)(clusterMin.y, vi->position.y - hitRadius_);
        clusterMin.z = (std::min)(clusterMin.z, vi->position.z - hitRadius_);

        clusterMax.x = (std::max)(clusterMax.x, vi->position.x + hitRadius_);
        clusterMax.y = (std::max)(clusterMax.y, vi->position.y + hitRadius_);
        clusterMax.z = (std::max)(clusterMax.z, vi->position.z + hitRadius_);

        ++i;
    }

    if (activeVirtualIds_.empty()) {
        return;
    }

    // --- Phase 2: 弾幕クラスタAABBによるBVH事前フェッチ（1フレームに1回のみ） ---
    // フレーム終了時に一時キャッシュ内の生ポインタを確実にクリアする（capacity維持によりゼロアロケーションを保持）
    struct FrameCacheGuard {
        std::vector<CachedTargetProxy>& proxies;
        std::vector<Irufemi::ColliderComponent*>& colliders;
        ~FrameCacheGuard() {
            proxies.clear();
            colliders.clear();
        }
    } frameCacheGuard{targetProxies_, prefetchedColliders_};

    auto engine = GetEngine();
    auto cm = engine ? engine->GetCollisionManager() : nullptr;

    targetProxies_.clear();

    if (cm) {
        Irufemi::AABB clusterAABB{clusterMin, clusterMax};
        prefetchedColliders_.clear();
        cm->QueryAABB(clusterAABB, prefetchedColliders_);

        targetProxies_.reserve(prefetchedColliders_.size());
        for (auto col : prefetchedColliders_) {
            if (!col) {
                continue;
            }
            auto obj = col->GetGameObject();
            if (!obj || !obj->GetIsActive() || obj->IsDestroyed()) {
                continue;
            }

            // 被弾対象となるコンポーネントをチェック
            auto healthComp = obj->GetComponent<PlayerHealthComponent>();
            auto destructibleComp = obj->GetComponent<DestructibleEnvironmentComponent>();
            auto debrisComp = obj->GetComponent<DebrisComponent>();
            bool isEnv = (cm && (col->GetLayer() & cm->GetLayerMask("Environment")) != 0);

            // 自機シールド（Orbiting）以外のガレキは判定除外
            if (debrisComp && debrisComp->GetState() != DebrisState::Orbiting) {
                debrisComp = nullptr;
            }

            // プレイヤー、破壊可能物、自機シールド、環境壁のいずれでもない場合はスキップ
            if (!healthComp && !destructibleComp && !debrisComp && !isEnv) {
                continue;
            }

            CachedTargetProxy proxy{};
            proxy.collider = col;
            proxy.gameObject = obj;
            proxy.playerHealth = healthComp;
            proxy.destructible = destructibleComp;
            proxy.debris = debrisComp;
            proxy.isEnvironment = isEnv;

            if (col->GetColliderType() == Irufemi::ColliderComponent::ColliderType::Sphere) {
                auto sphereCol = static_cast<Irufemi::SphereColliderComponent*>(col);
                proxy.isSphere = true;
                proxy.sphere = sphereCol->GetWorldSphere();
                float totalR = proxy.sphere.radius + hitRadius_;
                proxy.broadAABB.min = {proxy.sphere.center.x - totalR, proxy.sphere.center.y - totalR,
                                       proxy.sphere.center.z - totalR};
                proxy.broadAABB.max = {proxy.sphere.center.x + totalR, proxy.sphere.center.y + totalR,
                                       proxy.sphere.center.z + totalR};
            } else {
                proxy.isSphere = false;
                Irufemi::AABB bbox = col->GetBoundingBox();
                proxy.broadAABB.min = {bbox.min.x - hitRadius_, bbox.min.y - hitRadius_, bbox.min.z - hitRadius_};
                proxy.broadAABB.max = {bbox.max.x + hitRadius_, bbox.max.y + hitRadius_, bbox.max.z + hitRadius_};
            }

            targetProxies_.push_back(proxy);
        }
    }

    // --- Phase 3: 弾 vs 事前フェッチされた被弾候補のバッチ判定 ---
    for (size_t i = 0; i < activeVirtualIds_.size();) {
        int32_t vid = activeVirtualIds_[i];
        auto* vi = vm->GetInstance(vid);
        if (!vi) {
            ReleaseBullet(vid);
            activeVirtualIds_[i] = activeVirtualIds_.back();
            activeVirtualIds_.pop_back();
            continue;
        }
        const auto& p = vi->position;

#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
        if (cm && cm->GetIsDrawDebugLinePtr() && *cm->GetIsDrawDebugLinePtr()) {
            Irufemi::Vector3 minPos = {p.x - hitRadius_, p.y - hitRadius_, p.z - hitRadius_};
            Irufemi::Vector3 maxPos = {p.x + hitRadius_, p.y + hitRadius_, p.z + hitRadius_};
            cm->DrawDebugAABB(Irufemi::AABB{minPos, maxPos}, {1.0f, 0.0f, 0.0f, 1.0f}, Irufemi::DebugCategory::Combat);
        }
#endif

        bool isHit = false;
        if (!targetProxies_.empty()) {
            for (const auto& proxy : targetProxies_) {
                // 1. Broadphase: ターゲットの拡張AABB内かチェック
                if (p.x < proxy.broadAABB.min.x || p.x > proxy.broadAABB.max.x || p.y < proxy.broadAABB.min.y ||
                    p.y > proxy.broadAABB.max.y || p.z < proxy.broadAABB.min.z || p.z > proxy.broadAABB.max.z) {
                    continue;
                }

                // 2. Narrowphase
                if (proxy.isSphere) {
                    float totalR = proxy.sphere.radius + hitRadius_;
                    float dx = p.x - proxy.sphere.center.x;
                    float dy = p.y - proxy.sphere.center.y;
                    float dz = p.z - proxy.sphere.center.z;
                    if (dx * dx + dy * dy + dz * dz > totalR * totalR) {
                        continue;
                    }
                }

                // 命中確定
                if (proxy.playerHealth) {
                    const bool isTarget =
                        (targetPlayerID_ == 0 || proxy.gameObject->GetInstanceID() == targetPlayerID_);
                    if (isTarget) {
                        if (!proxy.playerHealth->IsInvincible()) {
                            proxy.playerHealth->TakeDamage(bulletDamage_);
                        }
                        // 無敵時間中も弾を消費・消滅させて素通りを防止
                        isHit = true;
                        break;
                    }
                } else if (proxy.destructible) {
                    // 環境物破壊
                    proxy.destructible->TakeDamage(1);
                    isHit = true;
                    break;
                } else if (proxy.debris || proxy.isEnvironment) {
                    // 自機シールドまたは壁に着弾して消滅
                    isHit = true;
                    break;
                }
            }
        }

        if (isHit) {
            playExplosion(vi->position);
            ReleaseBullet(vid);
            activeVirtualIds_[i] = activeVirtualIds_.back();
            activeVirtualIds_.pop_back();
        } else {
            ++i;
        }
    }
}

void BossBulletManagerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Bullet Prefab Path", &bulletPrefabPath_).SetPrefabFilter("SphereColliderComponent");
    RegisterProperty("Bullet Model Path", &bulletModelPath_);
    RegisterProperty("Max Bullets", &maxBullets_);
    RegisterProperty("Bullet Damage", &bulletDamage_);
    RegisterProperty("Default Life Time", &defaultLifeTime_);
    RegisterProperty("Bullet Scale", &bulletScale_);
    RegisterPropertyRange("Hit Radius", &hitRadius_, 0.1f, 10.0f);
    RegisterProperty("Bullet Color", &bulletColor_).SetTooltip("Bullet material color multiplier (RGBA)");
    RegisterProperty("Hit Effect Key", &hitEffectKey_);
    RegisterGameObjectRef("Target Player", &targetPlayerID_);
}

void BossBulletManagerComponent::OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) {
    if (targetPlayerID_ != 0) {
        auto it = idMap.find(targetPlayerID_);
        if (it != idMap.end()) {
            targetPlayerID_ = it->second;
        }
    }
}

void BossBulletManagerComponent::SpawnBullet(const Irufemi::Vector3& position, const Irufemi::Vector3& velocity) {
    auto vm = virtualManager_.lock();
    if (!vm) {
        return;
    }

    int32_t vid = vm->AddVirtualInstance(position, {0, 0, 0}, bulletScale_);
    if (vid >= 0 && vid < maxBullets_) {
        BossBulletData data;
        data.velocity = velocity;
        data.lifeTimer = defaultLifeTime_;
        bulletDataList_[vid] = data;
        activeVirtualIds_.push_back(vid);
    }
}

void BossBulletManagerComponent::ReleaseBullet(int32_t virtualId) {
    if (auto vm = virtualManager_.lock()) {
        vm->RemoveVirtualInstance(virtualId);
    }
}

void BossBulletManagerComponent::ClearAllBullets() {
    auto vm = virtualManager_.lock();
    if (!vm) {
        return;
    }
    for (int32_t vid : activeVirtualIds_) {
        vm->RemoveVirtualInstance(vid);
    }
    activeVirtualIds_.clear();
}
