#include "RailMechanics/SplineFollowerComponent.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Math/MathFunction.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kBankLookAheadDistance = 2.0f;
constexpr float kMinBankSampleDistance = 0.1f;

float WrapAngleRadians(float angle) {
    if (!std::isfinite(angle)) {
        return 0.0f;
    }
    float wrapped = std::fmod(angle + Irufemi::Math::PI, Irufemi::Math::TwoPI);
    if (wrapped < 0.0f) {
        wrapped += Irufemi::Math::TwoPI;
    }
    return wrapped - Irufemi::Math::PI;
}
} // namespace

void SplineFollowerComponent::OnRegisterProperties() {
    RegisterProperty("Speed", &speed_);
    RegisterProperty("Is Looping", &isLooping_);
    RegisterProperty("Enable Curve Banking", &enableCurveBanking_);
    RegisterProperty("Banking Strength", &bankingStrength_);
    RegisterProperty("Max Bank Angle (Deg)", &maxBankAngleDeg_);
    RegisterProperty("Banking Smooth Speed", &bankingSmoothSpeed_);
    RegisterProperty("Enable Rotation Smoothing", &enableRotationSmoothing_);
    RegisterProperty("Rotation Smooth Speed", &rotationSmoothSpeed_);
    RegisterGameObjectRef("Target Path", &targetPathID_);
}

void SplineFollowerComponent::Initialize() {
    cachedPathObj_.reset();
    currentDistance_ = 0.0f;
    speedMultiplier_ = 1.0f;
    currentBankRoll_ = 0.0f;
    currentPitch_ = 0.0f;
    currentYaw_ = 0.0f;
}

void SplineFollowerComponent::OnDestroy() {
    cachedPathObj_.reset();
}

Irufemi::SplineComponent* SplineFollowerComponent::GetCachedPath() const {
    if (auto obj = cachedPathObj_.lock(); obj && !obj->IsDestroyed()) {
        return obj->GetComponent<Irufemi::SplineComponent>();
    }
    return nullptr;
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
            cachedPathObj_ = obj;
        }
    }

    // 初回姿勢（始点位置）を即座にTransformへ反映する
    SnapToDistance(currentDistance_);
}

float SplineFollowerComponent::ComputeTargetBankRoll(float dist) const {
    auto* cachedPath = GetCachedPath();
    if (!enableCurveBanking_ || !cachedPath || cachedPath->GetWaypoints().empty()) {
        return 0.0f;
    }

    const float totalLength = cachedPath->GetTotalLength();
    if (totalLength <= kMinBankSampleDistance) {
        return 0.0f;
    }

    // イントロ助走用の負の距離区間では無理な曲率評価を避け、水平を維持する
    if (dist < 0.0f) {
        return 0.0f;
    }

    float nextDist = dist + kBankLookAheadDistance;
    float sampleDist = kBankLookAheadDistance;
    if (isLooping_) {
        nextDist = std::fmod(nextDist, totalLength);
    } else {
        if (nextDist > totalLength) {
            nextDist = totalLength;
            sampleDist = nextDist - dist;
        }
    }

    if (sampleDist < kMinBankSampleDistance) {
        return 0.0f;
    }

    const Irufemi::Vector3 tangentNow = cachedPath->GetTangentAtDistance(dist);
    const Irufemi::Vector3 tangentAhead = cachedPath->GetTangentAtDistance(nextDist);

    const float yawNow = std::atan2(tangentNow.x, tangentNow.z);
    const float yawAhead = std::atan2(tangentAhead.x, tangentAhead.z);
    const float deltaYaw = WrapAngleRadians(yawAhead - yawNow);
    const float curvature = deltaYaw / sampleDist; // rad/m

    const float maxBankRad = Irufemi::Math::ToRadian((std::max)(0.0f, maxBankAngleDeg_));
    // 左手座標系（+Z前方・+X右）で右カーブ（deltaYaw > 0）時に右翼を下げる（負のZ回転）
    return std::clamp(-curvature * bankingStrength_, -maxBankRad, maxBankRad);
}

void SplineFollowerComponent::UpdatePoseAtDistance(float dist, float dt, bool immediate) {
    currentDistance_ = dist;
    auto* cachedPath = GetCachedPath();
    if (cachedPath && !cachedPath->GetWaypoints().empty()) {
        float totalLength = cachedPath->GetTotalLength();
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
        Irufemi::Vector3 basePos = cachedPath->GetPointAtDistance(currentDistance_);
        Irufemi::Vector3 tangent = cachedPath->GetTangentAtDistance(currentDistance_);

        const float targetBankRoll = ComputeTargetBankRoll(currentDistance_);
        if (immediate || dt <= 0.0f || bankingSmoothSpeed_ <= 0.0f) {
            currentBankRoll_ = targetBankRoll;
        } else {
            const float smoothAlpha = 1.0f - std::exp(-bankingSmoothSpeed_ * dt);
            currentBankRoll_ += (targetBankRoll - currentBankRoll_) * smoothAlpha;
        }

        auto transform = GetTransform();
        if (transform) {
            transform->SetWorldPosition(basePos);

            // 進行方向に向くように回転を設定 (Z前方 + カーブ曲率バンク角)
            const float targetYaw = std::atan2(tangent.x, tangent.z);
            const float targetPitch = std::asin(std::clamp(-tangent.y, -1.0f, 1.0f));
            if (immediate || !enableRotationSmoothing_ || dt <= 0.0f || rotationSmoothSpeed_ <= 0.0f) {
                currentPitch_ = targetPitch;
                currentYaw_ = targetYaw;
            } else {
                const float rotAlpha = 1.0f - std::exp(-rotationSmoothSpeed_ * dt);
                currentPitch_ += (targetPitch - currentPitch_) * rotAlpha;
                currentYaw_ = WrapAngleRadians(currentYaw_ + WrapAngleRadians(targetYaw - currentYaw_) * rotAlpha);
            }
            transform->SetWorldRotation({currentPitch_, currentYaw_, currentBankRoll_});
        }
    }
}

void SplineFollowerComponent::SnapToDistance(float dist) {
    UpdatePoseAtDistance(dist, 0.0f, true);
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

    if (auto* cachedPath = GetCachedPath(); cachedPath && !cachedPath->GetWaypoints().empty()) {
        // 進行度を前進させる (m/s) : 演出用速度倍率を適用
        float effectiveSpeed = speed_ * speedMultiplier_;
        UpdatePoseAtDistance(currentDistance_ + effectiveSpeed * deltaTime, deltaTime, false);
    }
}
