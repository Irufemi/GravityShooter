#include "Physics/CollisionManager.h"
#include <cstdint>
#include "Core/Utility/Log.h"
#include "Core/Utility/ContainerUtility.h"
#include <iostream>
#include "Framework/Component/Collider/ColliderComponent.h"
#include "Framework/Component/Collider/AABBColliderComponent.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Framework/Component/Collider/OBBColliderComponent.h"
#include "Physics/Collision/Collision.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Renderer/Object/Line/LineClass.h"
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"
#include <algorithm>
#include "Core/Utility/JsonUtility.h"
#include "Core/Math/MathFunction.h"
#include "Core/System/ThreadPool.h"

namespace Irufemi {

void CollisionManager::Initialize(Irufemi::DebugPrimitiveRenderer* debugRenderer) {
    debugPrimitiveRenderer_ = debugRenderer;
    if (isInitialized_) {
        return; // 既に初期化済みの場合はファイルI/OおよびGPUバッファ生成をスキップ
    }
    isInitialized_ = true;

    if (!debugLine_) {
        debugLine_ = std::make_unique<Line3DBatch>();
        debugLine_->Initialize();
    }

    layerNames_ = {"Default"};
    LoadLayers(layerConfigFilePath_);
}

CollisionManager::~CollisionManager() = default;

void CollisionManager::Clear() {
    std::unique_lock<std::shared_mutex> lock(collidersMutex_);
    colliders_.clear();
    previousCollisions_.clear();
    dynamicBVH_.Clear();

    pendingCommands_.WithWrite([](PendingCommands& q) {
        q.adds.clear();
        q.removes.clear();
    });
}

void CollisionManager::RegisterCollider(ColliderComponent* collider) {
    if (!collider) {
        return;
    }
    pendingCommands_.WithWrite([collider](PendingCommands& q) {
        // 重複を避けて末尾に追加
        Irufemi::Container::PushBackUnique(q.adds, collider);
    });
}

void CollisionManager::UnregisterCollider(ColliderComponent* collider) {
    if (!collider) {
        return;
    }
    pendingCommands_.WithWrite([collider](PendingCommands& q) {
        auto it = std::find_if(q.removes.begin(), q.removes.end(),
                               [collider](const PendingRemove& pr) { return pr.collider == collider; });
        if (it == q.removes.end()) {
            q.removes.push_back({collider, collider->GetBvhNodeId()});
        }
    });
}

void CollisionManager::FlushPendingCommands() {
    PendingCommands current;
    pendingCommands_.WithWrite([&current](PendingCommands& q) {
        current = std::move(q);
        q.adds.clear();
        q.removes.clear();
    });

    if (current.adds.empty() && current.removes.empty()) {
        return;
    }

    std::unique_lock<std::shared_mutex> lock(collidersMutex_);

    // 削除の適用
    for (const PendingRemove& removeInfo : current.removes) {
        ColliderComponent* collider = removeInfo.collider;
        if (Irufemi::Container::EraseSwap(colliders_, collider)) {
            if (removeInfo.bvhNodeId != -1) {
                dynamicBVH_.Remove(removeInfo.bvhNodeId);
                // Note: We cannot set collider->bvhNodeId_ = -1 here because collider might be destroyed
            }
        }

        for (auto iter = previousCollisions_.begin(); iter != previousCollisions_.end();) {
            if (iter->first == collider || iter->second == collider) {
                ColliderComponent* other = (iter->first == collider) ? iter->second : iter->first;
                // Note: collider might already be destroyed, so do not call collider->GetGameObject() or pass dead
                // pointer
                if (other) {
                    other->DispatchCollisionExit(nullptr);
                }
                if (other && other->GetGameObject()) {
                    other->GetGameObject()->SendCollisionExit(nullptr);
                }
                iter = previousCollisions_.erase(iter);
            } else {
                ++iter;
            }
        }
    }

    // 追加の適用
    for (ColliderComponent* collider : current.adds) {
        if (!collider) {
            continue;
        }
        auto it = std::find(colliders_.begin(), colliders_.end(), collider);
        if (it == colliders_.end()) {
            colliders_.push_back(collider);
            collider->SetBvhNodeId(dynamicBVH_.Insert(collider, collider->GetBoundingBox()));
        }
    }
}

void CollisionManager::CheckNarrowPhase(ColliderComponent* colA, ColliderComponent* colB,
                                        Irufemi::Collision::CollisionResult& outResult) const {
    outResult.isHit = false;
    if (!colA || !colB) {
        return;
    }

    // Double Dispatch Pattern (二重ディスパッチによる多態的当たり判定)
    // 第1ディスパッチ: colA の動的型を確定
    // 第2ディスパッチ: colB の動的型を確定
    // これにより 3x3 の if-else 型チェック分岐マトリクスを完全排除し、OCP（開放閉鎖原則）を遵守
    colA->TestCollision(colB, outResult);
}

void CollisionManager::DispatchCollisionEvents(ColliderComponent* colA, ColliderComponent* colB,
                                               const Irufemi::Collision::CollisionResult& result, bool isNewHit) {
    if (!colA || !colB || !result.isHit) {
        return;
    }

    if (isNewHit) {
        colA->DispatchCollisionEnter(colB);
        colB->DispatchCollisionEnter(colA);

        auto goA = colA->GetGameObject();
        auto goB = colB->GetGameObject();

        if (goA && goA->GetIsActive()) {
            goA->SendCollisionEnter(goB);
        }
        if (goB && goB->GetIsActive() && goA && goA->GetIsActive()) {
            goB->SendCollisionEnter(goA);
        }
    } else {
        colA->DispatchCollisionStay(colB);
        colB->DispatchCollisionStay(colA);

        auto goA = colA->GetGameObject();
        auto goB = colB->GetGameObject();

        if (goA && goA->GetIsActive()) {
            goA->SendCollisionStay(goB);
        }
        if (goB && goB->GetIsActive() && goA && goA->GetIsActive()) {
            goB->SendCollisionStay(goA);
        }
    }
}

void CollisionManager::ResolveKinematicCollision(ColliderComponent* colA, ColliderComponent* colB,
                                                 const Irufemi::Collision::CollisionResult& result) {
    if (!colA || !colB || colA->IsTrigger() || colB->IsTrigger()) {
        return;
    }

    TransformComponent* transformA =
        colA->GetGameObject() ? colA->GetGameObject()->GetComponent<TransformComponent>() : nullptr;
    TransformComponent* transformB =
        colB->GetGameObject() ? colB->GetGameObject()->GetComponent<TransformComponent>() : nullptr;

    bool canMoveA = transformA && !colA->IsStatic();
    bool canMoveB = transformB && !colB->IsStatic();

    Irufemi::Vector3 pushA = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 pushB = {0.0f, 0.0f, 0.0f};

    if (canMoveA && canMoveB) {
        // 両方動く場合は半分の距離ずつ押し戻す
        pushA = Irufemi::Math::Multiply(result.depth * 0.5f, result.normal);
        pushB = Irufemi::Math::Multiply(result.depth * 0.5f, Irufemi::Math::Multiply(-1.0f, result.normal));
    } else if (canMoveA) {
        pushA = Irufemi::Math::Multiply(result.depth, result.normal);
    } else if (canMoveB) {
        pushB = Irufemi::Math::Multiply(result.depth, Irufemi::Math::Multiply(-1.0f, result.normal));
    }

    if (canMoveA) {
        pushA = pushA * colA->GetPushbackMask();
        transformA->SetWorldPosition(Irufemi::Math::Add(transformA->GetWorldPosition(), pushA));
    }
    if (canMoveB) {
        pushB = pushB * colB->GetPushbackMask();
        transformB->SetWorldPosition(Irufemi::Math::Add(transformB->GetWorldPosition(), pushB));
    }
}

void CollisionManager::RebuildBVH() {
    std::unique_lock<std::shared_mutex> lock(collidersMutex_);
    dynamicBVH_.Rebuild();
}

void CollisionManager::CheckAllCollisions() {
    FlushPendingCommands();

    currentCollisions_.clear();

    // --- BVH Update Phase ---
    {
        // BVHの更新はツリー構造の変更を伴うため、排他ロック（Unique Lock）を取得する
        std::unique_lock<std::shared_mutex> lock(collidersMutex_);
        for (ColliderComponent* collider : colliders_) {
            if (!collider) {
                continue;
            }
            auto go = collider->GetGameObject();
            if (!go || !go->GetIsActive()) {
                continue;
            }
            dynamicBVH_.Update(collider->GetBvhNodeId(), collider->GetBoundingBox());
        }

        // 大量移動による再挿入が閾値を超えた場合、ツリー劣化を防ぐため自動で再構築する
        constexpr uint32_t kMinReinsertionsForRebuild = 64;
        const uint32_t rebuildThreshold =
            (std::max)(kMinReinsertionsForRebuild, static_cast<uint32_t>(colliders_.size() * 2));
        if (dynamicBVH_.GetReinsertionCount() >= rebuildThreshold) {
            dynamicBVH_.Rebuild();
        }
    }

    // --- Broad Phase & Narrow Phase ---
    // コールバック内からの再入（unique_lock 取得）によるデッドロックを防ぐため、
    // shared_lock 内では判定とイベント収集のみを行い、ロック解放後にディスパッチ・押し戻しを実行する。
    struct DeferredHitEvent {
        ColliderComponent* colA = nullptr;
        ColliderComponent* colB = nullptr;
        Irufemi::Collision::CollisionResult result{};
        bool isNewHit = false;
    };
    std::vector<DeferredHitEvent> hitEvents;
    std::vector<std::pair<ColliderComponent*, ColliderComponent*>> exitEvents;

    {
        std::shared_lock<std::shared_mutex> sharedLock(collidersMutex_);

        for (size_t i = 0; i < colliders_.size(); ++i) {
            ColliderComponent* colA = colliders_[i];
            if (!colA) {
                continue;
            }
            auto goA = colA->GetGameObject();
            if (!goA || !goA->GetIsActive()) {
                continue;
            }

            potentialHitsBuffer_.clear();
            dynamicBVH_.Query(colA->GetBoundingBox(), potentialHitsBuffer_);

            for (ColliderComponent* colB : potentialHitsBuffer_) {
                if (!colB || colA == colB) {
                    continue;
                }
                auto goB = colB->GetGameObject();
                if (!goB || !goB->GetIsActive()) {
                    continue;
                }

                // 重複判定を防ぐため、アドレスが小さい方から大きい方へのみ判定を行う
                if (colA >= colB) {
                    continue;
                }

                // フィルタリング:
                // どちらかが Trigger の場合は、相手をマスクしている側がいれば検知可能とする
                bool colAHitsB = (colA->GetMask() & colB->GetLayer()) != 0;
                bool colBHitsA = (colB->GetMask() & colA->GetLayer()) != 0;

                if (colA->IsTrigger() || colB->IsTrigger()) {
                    if (!colAHitsB && !colBHitsA) {
                        continue;
                    }
                } else {
                    if (!colAHitsB || !colBHitsA) {
                        continue;
                    }
                }

                // 静的オブジェクト同士の判定は不要（動かないため、計算負荷を削減）
                if (colA->IsStatic() && colB->IsStatic()) {
                    continue;
                }

                // アドレスでソートしてペアを作成 (colA < colB is guaranteed)
                auto pairKey = std::make_pair(colA, colB);

                // --- Narrow Phase (判定ディスパッチ) ---
                Irufemi::Collision::CollisionResult result;
                CheckNarrowPhase(colA, colB, result);

                if (result.isHit) {
                    currentCollisions_.insert(pairKey);
                    bool isNewHit = (previousCollisions_.find(pairKey) == previousCollisions_.end());
                    hitEvents.push_back({colA, colB, result, isNewHit});
                }
            }
        }

        // --- 離脱ペア収集 (Exit) ---
        for (const auto& pair : previousCollisions_) {
            if (currentCollisions_.find(pair) == currentCollisions_.end()) {
                exitEvents.push_back(pair);
            }
        }
    } // sharedLock 解放

    // --- コールバック呼び出し (Enter / Stay) & 押し戻し処理 ---
    for (const auto& ev : hitEvents) {
        DispatchCollisionEvents(ev.colA, ev.colB, ev.result, ev.isNewHit);
        ResolveKinematicCollision(ev.colA, ev.colB, ev.result);
    }

    // --- 離脱処理 (Exit) ---
    for (const auto& pair : exitEvents) {
        ColliderComponent* colA = pair.first;
        ColliderComponent* colB = pair.second;

        if (colA) {
            colA->DispatchCollisionExit(colB);
        }
        if (colB) {
            colB->DispatchCollisionExit(colA);
        }

        if (colA && colA->GetGameObject()) {
            colA->GetGameObject()->SendCollisionExit(colB ? colB->GetGameObject() : nullptr);
        }
        if (colB && colB->GetGameObject()) {
            colB->GetGameObject()->SendCollisionExit(colA ? colA->GetGameObject() : nullptr);
        }
    }

    // 更新（Ping-Pong スワップによりヒープ確保なしでバッファ再利用）
    std::swap(previousCollisions_, currentCollisions_);
}
void CollisionManager::DrawDebug(GameObject* selectedObject) {
    // 保留中のコライダー追加・削除コマンドを確定してデバッグ描画に即時反映
    FlushPendingCommands();

    if (!debugLine_) {
        return;
    }

    debugLine_->ClearInstances();

    debugRemoveList_.clear();
    pendingCommands_.WithRead([&](const auto& data) {
        for (const auto& pr : data.removes) {
            debugRemoveList_.push_back(pr.collider);
        }
    });

    std::shared_lock<std::shared_mutex> collidersLock(collidersMutex_);
    for (ColliderComponent* collider : colliders_) {
        if (!collider) {
            continue;
        }
        if (std::find(debugRemoveList_.begin(), debugRemoveList_.end(), collider) != debugRemoveList_.end()) {
            continue;
        }
        auto go = collider->GetGameObject();
        if (!go || !go->GetIsActive()) {
            continue;
        }

        bool isSelected = false;
        if (selectedObject) {
            GameObject* colObj = collider->GetGameObject();
            GameObject* selObj = selectedObject;

            // コライダーの持ち主が、選択されたオブジェクトの親（または同一）か？
            while (selObj) {
                if (colObj == selObj) {
                    isSelected = true;
                    break;
                }
                selObj = selObj->GetParent().get();
            }

            // 逆に、コライダーの持ち主が、選択されたオブジェクトの子孫か？
            if (!isSelected) {
                while (colObj) {
                    if (colObj == selectedObject) {
                        isSelected = true;
                        break;
                    }
                    colObj = colObj->GetParent().get();
                }
            }
        }

        // 全体表示OFFのときでも、選択中のオブジェクト（またはその親・子）のコライダーは表示する
        if (!isDrawDebugLine_ && !isSelected) {
            continue;
        }

        DebugCategory category = collider->GetDebugCategory();
        Irufemi::Vector4 color =
            isSelected ? Irufemi::Vector4{1.0f, 0.5f, 0.0f, 1.0f}
                       : collider->GetDebugCustomColor().value_or(Irufemi::Vector4{0.0f, 1.0f, 0.0f, 1.0f});

        if (collider->GetColliderType() == ColliderComponent::ColliderType::AABB) {
            AABBColliderComponent* aabbCol = static_cast<AABBColliderComponent*>(collider);
            Irufemi::AABB aabb = aabbCol->GetWorldAABB();

            Irufemi::Vector3 size = {aabb.max.x - aabb.min.x, aabb.max.y - aabb.min.y, aabb.max.z - aabb.min.z};
            Irufemi::Vector3 center = {(aabb.max.x + aabb.min.x) * 0.5f, (aabb.max.y + aabb.min.y) * 0.5f,
                                       (aabb.max.z + aabb.min.z) * 0.5f};
            Irufemi::Matrix4x4 transform = Irufemi::Math::MakeAffineMatrix(size, Irufemi::Vector3{0, 0, 0}, center);

            if (debugPrimitiveRenderer_) {
                debugPrimitiveRenderer_->AddCube(transform, color, category);
            }
        } else if (collider->GetColliderType() == ColliderComponent::ColliderType::Sphere) {
            SphereColliderComponent* sphereCol = static_cast<SphereColliderComponent*>(collider);
            Irufemi::Sphere sphere = sphereCol->GetWorldSphere();

            if (debugPrimitiveRenderer_) {
                debugPrimitiveRenderer_->AddSphere(sphere.center, sphere.radius, color, category);
            }
        } else if (collider->GetColliderType() == ColliderComponent::ColliderType::OBB) {
            OBBColliderComponent* obbCol = static_cast<OBBColliderComponent*>(collider);
            Irufemi::OBB obb = obbCol->GetWorldOBB();

            Irufemi::Matrix4x4 transform;
            transform.m[0][0] = obb.orientations[0].x * obb.size.x;
            transform.m[0][1] = obb.orientations[0].y * obb.size.x;
            transform.m[0][2] = obb.orientations[0].z * obb.size.x;
            transform.m[0][3] = 0.0f;
            transform.m[1][0] = obb.orientations[1].x * obb.size.y;
            transform.m[1][1] = obb.orientations[1].y * obb.size.y;
            transform.m[1][2] = obb.orientations[1].z * obb.size.y;
            transform.m[1][3] = 0.0f;
            transform.m[2][0] = obb.orientations[2].x * obb.size.z;
            transform.m[2][1] = obb.orientations[2].y * obb.size.z;
            transform.m[2][2] = obb.orientations[2].z * obb.size.z;
            transform.m[2][3] = 0.0f;
            transform.m[3][0] = obb.center.x;
            transform.m[3][1] = obb.center.y;
            transform.m[3][2] = obb.center.z;
            transform.m[3][3] = 1.0f;

            if (debugPrimitiveRenderer_) {
                debugPrimitiveRenderer_->AddCube(transform, color, category);
            }
        }
    } // end for colliders_

    // Raycastのデバッグ描画（コライダーの描画フラグとは独立して描画）
    {
        std::lock_guard<std::mutex> rayLock(debugRaysMutex_);
        for (const auto& r : debugRays_) {
            Irufemi::Vector3 dir = Irufemi::Math::Normalize(r.ray.diff);
            float drawDist = r.distance > 1000.0f ? 1000.0f : r.distance;
            Irufemi::Vector3 endPoint = r.ray.origin + dir * drawDist;
            debugLine_->AddInstance(r.ray.origin, endPoint, r.color);
        }
        debugRays_.clear();
    }

    debugLine_->Update();
    debugLine_->Draw();
}

void CollisionManager::LoadLayers(const std::string& filepath) {
    nlohmann::json j;
    if (Irufemi::JsonUtility::LoadFromFile(filepath, j)) {
        if (j.contains("layers") && j["layers"].is_array()) {
            layerNames_.clear();
            for (const auto& name : j["layers"]) {
                layerNames_.push_back(name);
            }
        }
    }
}

void CollisionManager::SaveLayers(const std::string& filepath) {
    nlohmann::json j;
    j["layers"] = layerNames_;
    Irufemi::JsonUtility::SaveToFile(filepath, j, 4);
}

void CollisionManager::AddLayer(const std::string& name) {
    if (layerNames_.size() < 32) {
        layerNames_.push_back(name);
        SaveLayers(layerConfigFilePath_);
    }
}

void CollisionManager::RemoveLayer(int32_t index) {
    if (index > 0 && index < layerNames_.size()) { // Default(index=0)は消せないようにする
        layerNames_.erase(layerNames_.begin() + index);
        SaveLayers(layerConfigFilePath_);
    }
}

void CollisionManager::RenameLayer(int32_t index, const std::string& name) {
    if (index > 0 && index < layerNames_.size()) {
        layerNames_[index] = name;
        SaveLayers(layerConfigFilePath_);
    }
}

uint32_t CollisionManager::GetLayerMask(const std::string& name) const {
    for (size_t i = 0; i < layerNames_.size() && i < 32; ++i) {
        if (layerNames_[i] == name) {
            return 1u << i;
        }
    }
    return 0; // Not found
}

bool CollisionManager::Raycast(const Irufemi::Ray& ray, RaycastHit& hitInfo, float maxDistance, uint32_t layerMask,
                               GameObject* ignoreObject) {
    hitInfo.isHit = false;
    hitInfo.distance = maxDistance;

    std::shared_lock<std::shared_mutex> lock(collidersMutex_);

    thread_local std::vector<ColliderComponent*> potentialHits;
    potentialHits.clear();
    dynamicBVH_.RaycastQuery(ray, maxDistance, potentialHits);

    for (ColliderComponent* collider : potentialHits) {
        if (!collider) {
            continue;
        }
        auto go = collider->GetGameObject();
        if (!go || !go->GetIsActive()) {
            continue;
        }

        // 除外オブジェクトならスキップ
        if (ignoreObject && collider->GetGameObject() == ignoreObject) {
            continue;
        }

        // 指定されたレイヤーマスクに合致するか判定
        if ((collider->GetLayer() & layerMask) == 0) {
            continue;
        }

        float distance = 0.0f;
        bool isHit = false;

        switch (collider->GetColliderType()) {
        case ColliderComponent::ColliderType::AABB: {
            AABBColliderComponent* aabbCol = static_cast<AABBColliderComponent*>(collider);
            isHit = Irufemi::Collision::IsCollision(ray, aabbCol->GetWorldAABB(), distance);
            break;
        }
        case ColliderComponent::ColliderType::Sphere: {
            SphereColliderComponent* sphereCol = static_cast<SphereColliderComponent*>(collider);
            isHit = Irufemi::Collision::IsCollision(ray, sphereCol->GetWorldSphere(), distance);
            break;
        }
        case ColliderComponent::ColliderType::OBB: {
            OBBColliderComponent* obbCol = static_cast<OBBColliderComponent*>(collider);
            isHit = Irufemi::Collision::IsCollision(ray, obbCol->GetWorldOBB(), distance);
            break;
        }
        }

        if (isHit && distance < hitInfo.distance) {
            hitInfo.isHit = true;
            hitInfo.distance = distance;
            hitInfo.hitCollider = collider;
            hitInfo.hitObject = collider->GetGameObject();
            hitInfo.hitPoint = ray.origin + Irufemi::Math::Normalize(ray.diff) * distance;
        }
    }

    return hitInfo.isHit;
}

void CollisionManager::QueryAABB(const Irufemi::AABB& aabb, std::vector<ColliderComponent*>& outHits) const {
    std::shared_lock<std::shared_mutex> lock(collidersMutex_);
    dynamicBVH_.Query(aabb, outHits);
}

void CollisionManager::DrawDebugRay(const Irufemi::Ray& ray, float distance, const Irufemi::Vector4& color) {
    std::lock_guard<std::mutex> rayLock(debugRaysMutex_);
    debugRays_.push_back({ray, distance, color});
}

void CollisionManager::DrawDebugAABB(const Irufemi::AABB& aabb, const Irufemi::Vector4& color, DebugCategory category) {
    if (debugPrimitiveRenderer_) {
        Irufemi::Vector3 center = (aabb.min + aabb.max) * 0.5f;
        Irufemi::Vector3 size = aabb.max - aabb.min;
        Irufemi::Matrix4x4 transform = Irufemi::Math::MakeAffineMatrix(size, Irufemi::Vector3::zero, center);
        debugPrimitiveRenderer_->AddCube(transform, color, category);
    }
}

std::future<std::pair<bool, RaycastHit>> CollisionManager::RaycastAsync(ThreadPool* pool, const Irufemi::Ray& ray,
                                                                        float maxDistance, uint32_t layerMask,
                                                                        GameObject* ignoreObject) {
    if (!pool) {
        std::promise<std::pair<bool, RaycastHit>> prom;
        RaycastHit hit;
        bool result = Raycast(ray, hit, maxDistance, layerMask, ignoreObject);
        prom.set_value({result, hit});
        return prom.get_future();
    }

    return pool->Enqueue([this, ray, maxDistance, layerMask, ignoreObject]() -> std::pair<bool, RaycastHit> {
        RaycastHit hit;
        bool result = this->Raycast(ray, hit, maxDistance, layerMask, ignoreObject);
        return {result, hit};
    });
}

} // namespace Irufemi
