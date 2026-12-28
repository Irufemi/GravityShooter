#include "Framework/Component/Collider/OBBColliderComponent.h"
#include "Framework/Component/Collider/AABBColliderComponent.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Physics/CollisionManager.h"
#include "Core/Math/MathFunction.h"
#include <cmath>

namespace Irufemi {

OBBColliderComponent::OBBColliderComponent() {}

void OBBColliderComponent::DrawDebug() {}

void OBBColliderComponent::OnRegisterProperties() {
    // 基底のコライダー設定に加え、ローカルオフセットと半サイズをプロパティ登録
    ColliderComponent::OnRegisterProperties();
    RegisterProperty("Local Offset X", &localOffset_.x);
    RegisterProperty("Local Offset Y", &localOffset_.y);
    RegisterProperty("Local Offset Z", &localOffset_.z);
    RegisterProperty("Local Size X", &localSize_.x);
    RegisterProperty("Local Size Y", &localSize_.y);
    RegisterProperty("Local Size Z", &localSize_.z);
}

Irufemi::OBB OBBColliderComponent::GetWorldOBB() const {
    Irufemi::OBB obb;
    auto* transform = GetTransform();
    if (transform) {
        Irufemi::Vector3 worldPos = transform->GetWorldPosition();
        Irufemi::Vector3 worldScale = transform->GetWorldScale();

        const Irufemi::Vector3 worldRight = transform->GetWorldRight();
        const Irufemi::Vector3 worldUp = transform->GetWorldUp();
        const Irufemi::Vector3 worldForward = transform->GetWorldForward();

        // Offsetも回転・スケールを考慮（右手系補正前に符号付きスケールで計算）
        obb.center = worldPos + worldRight * (localOffset_.x * worldScale.x) +
                     worldUp * (localOffset_.y * worldScale.y) + worldForward * (localOffset_.z * worldScale.z);

        obb.orientations[0] = worldRight;
        obb.orientations[1] = worldUp;
        obb.orientations[2] = worldForward;

        // 負のスケール（反転）適用時等に基底が左手系になるのを防ぎ、正規直交右手系を維持
        if (Irufemi::Math::Dot(Irufemi::Math::Cross(obb.orientations[0], obb.orientations[1]), obb.orientations[2]) <
            0.0f) {
            obb.orientations[2] = -obb.orientations[2];
        }

        obb.size = {std::abs(localSize_.x * worldScale.x), std::abs(localSize_.y * worldScale.y),
                    std::abs(localSize_.z * worldScale.z)};
    } else {
        // Transform が無い場合は単位基底のローカル設定をそのまま OBB として返す
        obb.center = localOffset_;
        obb.orientations[0] = {1.0f, 0.0f, 0.0f};
        obb.orientations[1] = {0.0f, 1.0f, 0.0f};
        obb.orientations[2] = {0.0f, 0.0f, 1.0f};
        obb.size = {std::abs(localSize_.x), std::abs(localSize_.y), std::abs(localSize_.z)};
    }
    return obb;
}

Irufemi::AABB OBBColliderComponent::GetBoundingBox() const {
    return GetWorldOBB().ToAABB();
}

nlohmann::json OBBColliderComponent::Serialize() {
    nlohmann::json j = ColliderComponent::Serialize();
    j["localOffset"] = {localOffset_.x, localOffset_.y, localOffset_.z};
    j["localSize"] = {localSize_.x, localSize_.y, localSize_.z};
    return j;
}

void OBBColliderComponent::Deserialize(const nlohmann::json& j) {
    ColliderComponent::Deserialize(j);
    // 旧フォーマット（center / size）との互換性を保ちつつオフセットとサイズを復元
    const char* offsetKey = j.contains("localOffset") ? "localOffset" : (j.contains("center") ? "center" : nullptr);
    if (offsetKey && j[offsetKey].is_array() && j[offsetKey].size() >= 3 && j[offsetKey][0].is_number() &&
        j[offsetKey][1].is_number() && j[offsetKey][2].is_number()) {
        localOffset_.x = j[offsetKey][0].get<float>();
        localOffset_.y = j[offsetKey][1].get<float>();
        localOffset_.z = j[offsetKey][2].get<float>();
    }

    const char* sizeKey = j.contains("localSize") ? "localSize" : (j.contains("size") ? "size" : nullptr);
    if (sizeKey && j[sizeKey].is_array() && j[sizeKey].size() >= 3 && j[sizeKey][0].is_number() &&
        j[sizeKey][1].is_number() && j[sizeKey][2].is_number()) {
        localSize_.x = j[sizeKey][0].get<float>();
        localSize_.y = j[sizeKey][1].get<float>();
        localSize_.z = j[sizeKey][2].get<float>();
    }
}

std::shared_ptr<Component> OBBColliderComponent::Clone() {
    auto clone = std::make_shared<OBBColliderComponent>();
    clone->CopyPropertiesFrom(this);
    clone->localOffset_ = this->localOffset_;
    clone->localSize_ = this->localSize_;
    return clone;
}

bool OBBColliderComponent::TestCollision(const ColliderComponent* other,
                                         Irufemi::Collision::CollisionResult& outResult) const {
    if (!other) {
        outResult.isHit = false;
        return false;
    }
    // ダブルディスパッチで相手コライダーの具体的な形状判定へ振り分け
    return other->TestCollisionWithOBB(this, outResult);
}

bool OBBColliderComponent::TestCollisionWithAABB(const AABBColliderComponent* aabb,
                                                 Irufemi::Collision::CollisionResult& outResult) const {
    if (!aabb) {
        outResult.isHit = false;
        return false;
    }
    // OBB vs AABB の判定結果から、aabb 側を押し出す向きになるよう法線を反転
    outResult = Irufemi::Collision::GetCollisionResult(GetWorldOBB(), aabb->GetWorldAABB());
    outResult.normal = Irufemi::Math::Multiply(-1.0f, outResult.normal);
    return outResult.isHit;
}

bool OBBColliderComponent::TestCollisionWithSphere(const SphereColliderComponent* sphere,
                                                   Irufemi::Collision::CollisionResult& outResult) const {
    if (!sphere) {
        outResult.isHit = false;
        return false;
    }
    // OBB vs Sphere の判定結果から、sphere 側を押し出す向きになるよう法線を反転
    outResult = Irufemi::Collision::GetCollisionResult(GetWorldOBB(), sphere->GetWorldSphere());
    outResult.normal = Irufemi::Math::Multiply(-1.0f, outResult.normal);
    return outResult.isHit;
}

bool OBBColliderComponent::TestCollisionWithOBB(const OBBColliderComponent* obb,
                                                Irufemi::Collision::CollisionResult& outResult) const {
    if (!obb) {
        outResult.isHit = false;
        return false;
    }
    outResult = Irufemi::Collision::GetCollisionResult(obb->GetWorldOBB(), GetWorldOBB());
    return outResult.isHit;
}

} // namespace Irufemi
