#include "Framework/Component/Logic/AnimatorComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/Math/MathFunction.h"
#include "Core/Utility/JsonUtility.h"

namespace Irufemi {

namespace {
std::shared_ptr<SkinnedMeshRendererComponent> FindSkinnedRendererShared(GameObject* gameObject) {
    if (!gameObject || gameObject->IsDestroyed()) {
        return nullptr;
    }
    for (const auto& comp : gameObject->GetComponents()) {
        if (auto found = std::dynamic_pointer_cast<SkinnedMeshRendererComponent>(comp)) {
            return found;
        }
    }
    return nullptr;
}
} // namespace

AnimatorComponent::AnimatorComponent() {
    animator_ = std::make_unique<Animator>();
}

AnimatorComponent::~AnimatorComponent() {}

void AnimatorComponent::Initialize() {
    OnSpawned();
}

void AnimatorComponent::OnSpawned() {
    if (!animator_) {
        return;
    }
    if (GetGameObject() && GetGameObject()->GetScene()) {
        animator_->Initialize(GetGameObject()->GetScene()->GetEngine());
    }
}

void AnimatorComponent::Start() {
    if (!animator_) {
        return;
    }
    if (GetGameObject() && GetGameObject()->GetScene()) {
        animator_->Initialize(GetGameObject()->GetScene()->GetEngine());
    }

    if (!defaultAnimation_.empty()) {
        Play(defaultAnimation_, true);
    }
}

void AnimatorComponent::OnDestroy() {
    cachedRenderer_.reset();
}

void AnimatorComponent::Play(const std::string& animationName, bool loop, float fadeDuration) {
    if (!animator_) {
        return;
    }
    defaultAnimation_ = animationName;
    currentLoadedAnimation_ = animationName;
    isAnimationDirty_ = false;
    float actualFade = (fadeDuration >= 0.0f) ? fadeDuration : defaultFadeDuration_;
    ApplyClipOffsetForAnimation(animationName);
    animator_->Play(animationName, loop, actualFade);
}

void AnimatorComponent::SyncRenderState() {
    if (!animator_) {
        return;
    }
    if (isAnimationDirty_) {
        if (defaultAnimation_ != currentLoadedAnimation_ && !defaultAnimation_.empty()) {
            Play(defaultAnimation_, true);
        } else {
            isAnimationDirty_ = false;
        }
    }

    auto renderer = cachedRenderer_.lock();
    if (!renderer && GetGameObject()) {
        renderer = FindSkinnedRendererShared(GetGameObject());
        cachedRenderer_ = renderer;
    }
    if (!renderer || !renderer->GetRawObject()) {
        return;
    }

    // コンポーネント登録順によらず、先にレンダラーのスケルトンリソース初期化を確定させる
    renderer->SyncRenderState();

    SkeletonPose* pose = renderer->GetRawObject()->GetInternalSkeletonPose();
    if (pose && pose->data) {
        animator_->EvaluatePose(*pose);
        renderer->SetPoseOverride(pose);
        // 計算済み初期ポーズで AnimatedMeshObject::Update() と Compute スキニング予約を再同期
        renderer->SyncRenderState();
    }
}

void AnimatorComponent::Update() {
    if (!animator_) {
        return;
    }
    // エディタ等で文字列が変更された場合のみイベント駆動で再ロード（毎フレームの文字列比較を排除）
    if (isAnimationDirty_) {
        if (defaultAnimation_ != currentLoadedAnimation_) {
            Play(defaultAnimation_, true); // デフォルトループで再ロード
        } else {
            isAnimationDirty_ = false;
        }
    }

    animator_->SetPlaybackSpeed(playbackSpeed_);

    // 同じGameObjectについている SkinnedMeshRenderer を探す（弱参照キャッシュ化）
    auto renderer = cachedRenderer_.lock();
    if (!renderer && GetGameObject()) {
        renderer = FindSkinnedRendererShared(GetGameObject());
        cachedRenderer_ = renderer;
    }

    if (renderer && renderer->GetRawObject()) {
        SkeletonPose* pose = renderer->GetRawObject()->GetInternalSkeletonPose();
        if (pose && pose->data) {
            animator_->Update(*pose);

            // ルートモーションをGameObjectのTransformに適用する
            if (applyRootMotion_ && GetGameObject()) {
                auto transform = GetTransform();
                if (transform) {
                    Irufemi::Vector3 deltaTrans = animator_->GetDeltaRootTranslation();
                    Irufemi::Quaternion deltaRot = animator_->GetDeltaRootRotation();

                    // キャラクターの現在の回転を考慮してワールド空間へベクトル変換
                    const Irufemi::Quaternion& currentQuat = transform->GetRotationQuat();
                    Irufemi::Vector3 worldDelta = Irufemi::Math::RotateVector(deltaTrans, currentQuat);
                    transform->SetPosition(Irufemi::Math::Add(transform->GetPosition(), worldDelta));

                    // 回転ルートモーションの合成（クォータニオン乗算）
                    Irufemi::Quaternion newQuat = Irufemi::Math::Multiply(currentQuat, deltaRot);
                    transform->SetRotationQuat(newQuat);
                }
            }

            // SkinnedMeshRenderer に対して計算済みのポーズを描画に使うよう指示
            renderer->SetPoseOverride(pose);
        }
    }
}

void AnimatorComponent::PlayLayer(uint32_t layerIndex, const std::string& animationName, bool loop, float fadeDuration,
                                  float startTime, float playbackSpeed) {
    if (animator_) {
        if (layerIndex == 0) {
            ApplyClipOffsetForAnimation(animationName);
        }
        float fade = (fadeDuration >= 0.0f) ? fadeDuration : defaultFadeDuration_;
        animator_->PlayLayer(layerIndex, animationName, loop, fade, startTime, playbackSpeed);
    }
}

void AnimatorComponent::StopLayer(uint32_t layerIndex, float fadeDuration) {
    if (animator_) {
        animator_->StopLayer(layerIndex, fadeDuration);
    }
}

void AnimatorComponent::SetLayerMask(uint32_t layerIndex, const BoneMask& mask) {
    if (animator_) {
        animator_->SetLayerMask(layerIndex, mask);
    }
}

void AnimatorComponent::SetLayerWeight(uint32_t layerIndex, float weight) {
    if (animator_) {
        animator_->SetLayerWeight(layerIndex, weight);
    }
}

void AnimatorComponent::SetLayerBlendMode(uint32_t layerIndex, Animator::LayerBlendMode mode) {
    if (animator_) {
        animator_->SetLayerBlendMode(layerIndex, mode);
    }
}

bool AnimatorComponent::IsLayerPlaying(uint32_t layerIndex) const {
    if (animator_) {
        return animator_->IsLayerPlaying(layerIndex);
    }
    return false;
}

void AnimatorComponent::SetBoneRotationOffset(const std::string& boneName, const Quaternion& offsetRotation) {
    if (animator_) {
        animator_->SetBoneRotationOffset(boneName, offsetRotation);
    }
}

void AnimatorComponent::ClearBoneRotationOffset(const std::string& boneName) {
    if (animator_) {
        animator_->ClearBoneRotationOffset(boneName);
    }
}

void AnimatorComponent::ClearAllBoneRotationOffsets() {
    if (animator_) {
        animator_->ClearAllBoneRotationOffsets();
    }
}

void AnimatorComponent::ApplyClipOffsetForAnimation(const std::string& animationName) {
    if (!animator_ || rootBoneName_.empty()) {
        return;
    }

    // 1. 個別登録されたオフセットがあれば適用
    auto it = animationRotationOffsets_.find(animationName);
    if (it != animationRotationOffsets_.end()) {
        Quaternion q = Math::ToQuaternionFromEuler(it->second);
        animator_->SetBoneRotationOffset(rootBoneName_, q);
        return;
    }

    // 2. デフォルトアニメーションオフセットが非ゼロなら適用
    if (defaultAnimationOffsetRotation_.x != 0.0f || defaultAnimationOffsetRotation_.y != 0.0f ||
        defaultAnimationOffsetRotation_.z != 0.0f) {
        Quaternion q = Math::ToQuaternionFromEuler(defaultAnimationOffsetRotation_);
        animator_->SetBoneRotationOffset(rootBoneName_, q);
        return;
    }

    // 3. なければクリア
    animator_->ClearBoneRotationOffset(rootBoneName_);
}

void AnimatorComponent::SetAnimationRotationOffset(const std::string& animName, const Vector3& rotOffset) {
    animationRotationOffsets_[animName] = rotOffset;
    if (currentLoadedAnimation_ == animName || defaultAnimation_ == animName) {
        ApplyClipOffsetForAnimation(animName);
    }
}

Vector3 AnimatorComponent::GetAnimationRotationOffset(const std::string& animName) const {
    auto it = animationRotationOffsets_.find(animName);
    if (it != animationRotationOffsets_.end()) {
        return it->second;
    }
    return {0.0f, 0.0f, 0.0f};
}

nlohmann::json AnimatorComponent::Serialize() {
    nlohmann::json j = Component::Serialize();
    if (!animationRotationOffsets_.empty()) {
        nlohmann::json offsetsObj = nlohmann::json::object();
        for (const auto& [name, rot] : animationRotationOffsets_) {
            offsetsObj[name] = JsonUtility::ToJson(rot);
        }
        j["Animation Offsets"] = offsetsObj;
    }
    return j;
}

void AnimatorComponent::Deserialize(const nlohmann::json& j) {
    Component::Deserialize(j);
    if (!defaultAnimation_.empty()) {
        isAnimationDirty_ = true;
    }
    if (j.contains("Animation Offsets") && j["Animation Offsets"].is_object()) {
        animationRotationOffsets_.clear();
        for (auto it = j["Animation Offsets"].begin(); it != j["Animation Offsets"].end(); ++it) {
            animationRotationOffsets_[it.key()] = JsonUtility::ToVector3(it.value());
        }
    }
}

void AnimatorComponent::OnRegisterProperties() {
    RegisterProperty("Default Animation", &defaultAnimation_)
        .SetTooltip("The name of the initial animation to play")
        .OnChanged([this]() { isAnimationDirty_ = true; });

    RegisterProperty("Playback Speed", &playbackSpeed_).SetTooltip("Animation playback speed multiplier");

    RegisterProperty("Apply Root Motion", &applyRootMotion_)
        .SetTooltip("Apply animation root motion to GameObject transform");

    RegisterProperty("Fade Duration", &defaultFadeDuration_).SetTooltip("Crossfade transition duration in seconds");

    RegisterProperty("Default Animation Offset Rotation", &defaultAnimationOffsetRotation_)
        .SetTooltip("Root bone rotation offset (Euler: Pitch, Yaw, Roll) applied during default animation playback");

    RegisterProperty("Root Bone Name", &rootBoneName_)
        .SetTooltip("Bone name to which procedural rotation offsets are applied (default: mixamorig:Hips)");
}

} // namespace Irufemi
