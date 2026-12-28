#include "Framework/Component/Collider/AABBColliderComponent.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Framework/Component/Collider/OBBColliderComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Physics/CollisionManager.h"
#include "Core/Math/MathFunction.h"
#include <DirectXMath.h>
#include <cmath>

namespace Irufemi {

AABBColliderComponent::AABBColliderComponent() {}

void AABBColliderComponent::DrawDebug() {}

void AABBColliderComponent::OnRegisterProperties() {
    // 基底のコライダー設定に加え、ローカルオフセットと半サイズをプロパティ登録
    ColliderComponent::OnRegisterProperties();
    RegisterProperty("Local Offset X", &localOffset_.x);
    RegisterProperty("Local Offset Y", &localOffset_.y);
    RegisterProperty("Local Offset Z", &localOffset_.z);
    RegisterProperty("Local Size X", &localSize_.x);
    RegisterProperty("Local Size Y", &localSize_.y);
    RegisterProperty("Local Size Z", &localSize_.z);
}

Irufemi::AABB AABBColliderComponent::GetWorldAABB() const {
    Irufemi::AABB aabb;
    auto* transform = GetTransform();
    if (transform) {
        Irufemi::Vector3 worldPos = transform->GetWorldPosition();
        Irufemi::Vector3 worldScale = transform->GetWorldScale();

        // オブジェクトの回転とスケールを考慮したワールド空間のローカルオフセット
        Irufemi::Vector3 worldOffset = transform->GetWorldRight() * (localOffset_.x * worldScale.x) +
                                       transform->GetWorldUp() * (localOffset_.y * worldScale.y) +
                                       transform->GetWorldForward() * (localOffset_.z * worldScale.z);

        Irufemi::Vector3 center = worldPos + worldOffset;

        // ローカル軸ごとのサイズベクトルをワールド空間に変換し、SIMDで3軸一括の絶対値和を算出
        const Irufemi::Vector3 rightSize = transform->GetWorldRight() * (localSize_.x * worldScale.x);
        const Irufemi::Vector3 upSize = transform->GetWorldUp() * (localSize_.y * worldScale.y);
        const Irufemi::Vector3 forwardSize = transform->GetWorldForward() * (localSize_.z * worldScale.z);

        const DirectX::XMVECTOR c = DirectX::XMVectorSet(center.x, center.y, center.z, 0.0f);
        const DirectX::XMVECTOR r = DirectX::XMVectorSet(rightSize.x, rightSize.y, rightSize.z, 0.0f);
        const DirectX::XMVECTOR u = DirectX::XMVectorSet(upSize.x, upSize.y, upSize.z, 0.0f);
        const DirectX::XMVECTOR f = DirectX::XMVectorSet(forwardSize.x, forwardSize.y, forwardSize.z, 0.0f);
        const DirectX::XMVECTOR extent = DirectX::XMVectorAdd(
            DirectX::XMVectorAdd(DirectX::XMVectorAbs(r), DirectX::XMVectorAbs(u)), DirectX::XMVectorAbs(f));

        DirectX::XMFLOAT3 minF{};
        DirectX::XMFLOAT3 maxF{};
        DirectX::XMStoreFloat3(&minF, DirectX::XMVectorSubtract(c, extent));
        DirectX::XMStoreFloat3(&maxF, DirectX::XMVectorAdd(c, extent));

        aabb.min = {minF.x, minF.y, minF.z};
        aabb.max = {maxF.x, maxF.y, maxF.z};
    } else {
        // Transform が無い場合はローカル設定をそのままワールド AABB として扱う
        const float absX = std::abs(localSize_.x);
        const float absY = std::abs(localSize_.y);
        const float absZ = std::abs(localSize_.z);
        aabb.min = {localOffset_.x - absX, localOffset_.y - absY, localOffset_.z - absZ};
        aabb.max = {localOffset_.x + absX, localOffset_.y + absY, localOffset_.z + absZ};
    }
    return aabb;
}

nlohmann::json AABBColliderComponent::Serialize() {
    nlohmann::json j = ColliderComponent::Serialize();
    j["localOffset"] = {localOffset_.x, localOffset_.y, localOffset_.z};
    j["localSize"] = {localSize_.x, localSize_.y, localSize_.z};
    return j;
}

void AABBColliderComponent::Deserialize(const nlohmann::json& j) {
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

std::shared_ptr<Component> AABBColliderComponent::Clone() {
    auto clone = std::make_shared<AABBColliderComponent>();
    clone->CopyPropertiesFrom(this);
    clone->localOffset_ = this->localOffset_;
    clone->localSize_ = this->localSize_;
    return clone;
}

bool AABBColliderComponent::TestCollision(const ColliderComponent* other,
                                          Irufemi::Collision::CollisionResult& outResult) const {
    if (!other) {
        outResult.isHit = false;
        return false;
    }
    // ダブルディスパッチで相手コライダーの具体的な形状判定へ振り分け
    return other->TestCollisionWithAABB(this, outResult);
}

bool AABBColliderComponent::TestCollisionWithAABB(const AABBColliderComponent* aabb,
                                                  Irufemi::Collision::CollisionResult& outResult) const {
    if (!aabb) {
        outResult.isHit = false;
        return false;
    }
    outResult = Irufemi::Collision::GetCollisionResult(aabb->GetWorldAABB(), GetWorldAABB());
    return outResult.isHit;
}

bool AABBColliderComponent::TestCollisionWithSphere(const SphereColliderComponent* sphere,
                                                    Irufemi::Collision::CollisionResult& outResult) const {
    if (!sphere) {
        outResult.isHit = false;
        return false;
    }
    // sphere vs AABB (outResult normal は sphere を押し出す方向)
    outResult = Irufemi::Collision::GetCollisionResult(GetWorldAABB(), sphere->GetWorldSphere());
    outResult.normal = Irufemi::Math::Multiply(-1.0f, outResult.normal);
    return outResult.isHit;
}

bool AABBColliderComponent::TestCollisionWithOBB(const OBBColliderComponent* obb,
                                                 Irufemi::Collision::CollisionResult& outResult) const {
    if (!obb) {
        outResult.isHit = false;
        return false;
    }
    // obb vs AABB (outResult normal は obb を押し出す方向)
    outResult = Irufemi::Collision::GetCollisionResult(obb->GetWorldOBB(), GetWorldAABB());
    return outResult.isHit;
}

} // namespace Irufemi
