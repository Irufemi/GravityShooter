#include "RailMechanics/SplineFollowerComponent.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Object/Line/LineClass.h"
#include <algorithm>
#include <cmath>

void SplineFollowerComponent::OnRegisterProperties() {
    RegisterProperty("Speed", &speed_);
    RegisterProperty("Is Looping", &isLooping_);
    RegisterGameObjectRef("Target Path", &targetPathID_);
}

void SplineFollowerComponent::Initialize() {
    cachedPath_ = nullptr;
    currentDistance_ = 0.0f;
    speedMultiplier_ = 1.0f;
}

void SplineFollowerComponent::OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) {
    if (targetPathID_ != 0) {
        auto it = idMap.find(targetPathID_);
        if (it != idMap.end()) {
            targetPathID_ = it->second;
        }
    }
}

void SplineFollowerComponent::Start() {
    if (!gameObject_) {
        return;
    }
    auto* scene = gameObject_->GetScene();
    if (scene && targetPathID_ != 0) {
        if (auto obj = scene->FindGameObjectByID(targetPathID_)) {
            cachedPath_ = obj->GetComponent<Irufemi::SplineComponent>();
        }
    }

    // 初回姿勢（始点位置）を即座にTransformへ反映する
    SnapToDistance(currentDistance_);
}

void SplineFollowerComponent::SnapToDistance(float dist) {
    currentDistance_ = dist;
    if (cachedPath_ && !cachedPath_->GetWaypoints().empty()) {
        float totalLength = cachedPath_->GetTotalLength();
        if (isLooping_ && totalLength > 0.0f) {
            // イントロ助走用の負の距離（-55.0m 等）は終端へラップさせず、
            // 終端（totalLength）を超過したときのみ始点（0.0m）へループさせる
            if (currentDistance_ >= totalLength) {
                currentDistance_ = std::fmod(currentDistance_, totalLength);
            }
        } else if (currentDistance_ > totalLength) {
            currentDistance_ = totalLength;
        }

        // レール上の座標と接線（進行方向）を距離ベースで取得
        Irufemi::Vector3 basePos = cachedPath_->GetPointAtDistance(currentDistance_);
        Irufemi::Vector3 tangent = cachedPath_->GetTangentAtDistance(currentDistance_);

        auto transform = GetTransform();
        if (transform) {
            transform->SetWorldPosition(basePos);

            // 進行方向に向くように回転を設定 (Z前方)
            float yaw = std::atan2(tangent.x, tangent.z);
            float pitch = std::asin(std::clamp(-tangent.y, -1.0f, 1.0f));
            transform->SetWorldRotation({pitch, yaw, 0.0f});
        }
    }
}

void SplineFollowerComponent::Update() {
    if (!gameObject_) {
        return;
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    float deltaTime = engine->GetGameDeltaTime();
    if (deltaTime <= 0.0f) {
        return;
    }

    if (cachedPath_ && !cachedPath_->GetWaypoints().empty()) {
        // 進行度を前進させる (m/s) : 演出用速度倍率を適用
        float effectiveSpeed = speed_ * speedMultiplier_;
        SnapToDistance(currentDistance_ + effectiveSpeed * deltaTime);
    }
}
