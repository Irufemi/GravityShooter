#include "Resource/Model/Animator.h"
#include "Core/System/IrufemiEngine.h"
#include "Resource/Model/AnimationManager.h"
#include "Resource/Model/Data/SkeletonData.h"
#include "Framework/UI/DebugUI.h"
#include "Core/Math/Math.h"
#include <cmath>
#include <algorithm>

#if defined USE_IMGUI
#include <imgui.h>
#endif

namespace Irufemi {

Animator::Animator() {}
Animator::~Animator() {}

void Animator::Initialize(IrufemiEngine* engine) {
    engine_ = engine;
}

void Animator::Play(const std::string& filename, bool loop, float fadeDuration) {
    if (!engine_ || !engine_->GetAnimationManager()) {
        return;
    }

    auto newAnim = engine_->GetAnimationManager()->LoadAnimationFile(filename);
    if (!newAnim) {
        return;
    }

    // 再生中の別アニメーションから遷移しフェード時間が指定されていればクロスフェードを開始する
    if (currentAnimation_ && fadeDuration > 0.0f && currentAnimationName_ != filename) {
        previousAnimation_ = currentAnimation_;
        previousAnimationName_ = currentAnimationName_;
        previousAnimationTime_ = animationTime_;
        previousIsLooping_ = isLooping_;
        fadeTimer_ = 0.0f;
        fadeDuration_ = fadeDuration;
        isBlending_ = true;
    } else {
        isBlending_ = false;
        previousAnimation_.reset();
        previousIsLooping_ = false;
    }

    currentAnimation_ = newAnim;
    currentAnimationName_ = filename;
    animationTime_ = 0.0f;
    isLooping_ = loop;
    deltaRootTranslation_ = {0.0f, 0.0f, 0.0f};
    deltaRootRotation_ = {0.0f, 0.0f, 0.0f, 1.0f};
}

void Animator::Update(SkeletonPose& targetPose) {
    if (!engine_) {
        return;
    }
    UpdateWithDeltaTime(targetPose, engine_->GetGameDeltaTime());
}

void Animator::EvaluatePose(SkeletonPose& targetPose) {
    UpdateWithDeltaTime(targetPose, 0.0f);
}

void Animator::UpdateWithDeltaTime(SkeletonPose& targetPose, float rawDeltaTime) {
    if (!currentAnimation_ || !engine_) {
        return;
    }

    // --- 1. ベースレイヤーの時刻進行とルートモーション抽出 ---
    float deltaTime = rawDeltaTime * playbackSpeed_;
    float prevTime = animationTime_;
    animationTime_ += deltaTime;

    if (currentAnimation_->duration > 0.0f) {
        if (isLooping_) {
            if (animationTime_ >= currentAnimation_->duration) {
                // ループ周回時: [prevTime, duration] と [0.0f, newTime] の両区間の移動量を正しく合算
                float newTime = std::fmod(animationTime_, currentAnimation_->duration);

                Irufemi::Vector3 dTrans1{}, dTrans2{};
                Irufemi::Quaternion dRot1{}, dRot2{};
                ExtractRootMotion(currentAnimation_.get(), targetPose.data, prevTime, currentAnimation_->duration,
                                  dTrans1, dRot1);
                ExtractRootMotion(currentAnimation_.get(), targetPose.data, 0.0f, newTime, dTrans2, dRot2);

                deltaRootTranslation_ = dTrans1 + dTrans2;
                deltaRootRotation_ = Irufemi::Math::Multiply(dRot1, dRot2);

                animationTime_ = newTime;
            } else {
                ExtractRootMotion(currentAnimation_.get(), targetPose.data, prevTime, animationTime_,
                                  deltaRootTranslation_, deltaRootRotation_);
            }
        } else {
            animationTime_ = (std::min)(animationTime_, currentAnimation_->duration);
            ExtractRootMotion(currentAnimation_.get(), targetPose.data, prevTime, animationTime_, deltaRootTranslation_,
                              deltaRootRotation_);
        }
    } else {
        deltaRootTranslation_ = {0.0f, 0.0f, 0.0f};
        deltaRootRotation_ = {0.0f, 0.0f, 0.0f, 1.0f};
    }

    // クロスフェード中は旧アニメーションと新アニメーションを補間適用し、完了時にブレンドを終了する
    if (isBlending_ && previousAnimation_) {
        fadeTimer_ += rawDeltaTime;                          // フェードは等速(playbackSpeedに依存しない)
        float prevDeltaTime = rawDeltaTime * playbackSpeed_; // ブレンド元の旧アニメーションも同一の再生速度で進行
        previousAnimationTime_ += prevDeltaTime;
        if (previousAnimation_->duration > 0.0f) {
            if (previousIsLooping_) {
                previousAnimationTime_ = std::fmod(previousAnimationTime_, previousAnimation_->duration);
            } else {
                previousAnimationTime_ = (std::min)(previousAnimationTime_, previousAnimation_->duration);
            }
        }

        float weight = (fadeDuration_ > 0.0f) ? (fadeTimer_ / fadeDuration_) : 1.0f;
        if (weight >= 1.0f) {
            isBlending_ = false;
            previousAnimation_.reset();
            previousIsLooping_ = false;
            AnimationManager::ApplyAnimation(targetPose, *currentAnimation_, animationTime_,
                                             false); // Rootは適用しない(外部で移動)
        } else {
            // ブレンド適用
            AnimationManager::BlendAnimation(targetPose, *previousAnimation_, previousAnimationTime_,
                                             *currentAnimation_, animationTime_, weight, false);
        }
    } else {
        // 通常の適用
        AnimationManager::ApplyAnimation(targetPose, *currentAnimation_, animationTime_, false);
    }

    // --- 2. レイヤードアニメーションの評価（Layer 1以上: UE5 Layered blend per bone 準拠） ---
    for (size_t i = 1; i < layers_.size(); ++i) {
        auto& layer = layers_[i];
        if (!layer.isPlaying && !layer.isBlending) {
            continue;
        }

        const float layerDeltaTime = deltaTime * layer.playbackSpeed;
        if (layer.animation && layer.animation->duration > 0.0f) {
            layer.time += layerDeltaTime;
            if (layer.isLooping) {
                if (layer.time >= layer.animation->duration) {
                    layer.time = std::fmod(layer.time, layer.animation->duration);
                }
            } else if (layer.time >= layer.animation->duration) {
                layer.time = layer.animation->duration;
                layer.isPlaying = false;
            }
        }

        // ブレンド中（クロスフェード／フェードアウト）の旧アニメーション時刻も進行させる
        if (layer.isBlending && layer.previousAnimation && layer.previousAnimation->duration > 0.0f) {
            layer.previousTime += layerDeltaTime;
            if (layer.previousIsLooping) {
                if (layer.previousTime >= layer.previousAnimation->duration) {
                    layer.previousTime = std::fmod(layer.previousTime, layer.previousAnimation->duration);
                }
            } else {
                layer.previousTime = (std::min)(layer.previousTime, layer.previousAnimation->duration);
            }
        }

        const float currentLayerWeight = layer.weight;
        float blendRatio = 1.0f;
        if (layer.isBlending) {
            layer.fadeTimer += rawDeltaTime;
            blendRatio =
                (layer.fadeDuration > 0.0f) ? std::clamp(layer.fadeTimer / layer.fadeDuration, 0.0f, 1.0f) : 1.0f;
            if (blendRatio >= 1.0f) {
                layer.isBlending = false;
                layer.previousAnimation.reset();
                layer.previousIsLooping = false;
            }
        }

        const BoneMask* maskPtr = layer.mask.IsValid() ? &layer.mask : nullptr;
        auto applyLayerPose = [&](const Animation& anim, float time, float weight) {
            if (weight <= 0.0f) {
                return;
            }
            if (layer.blendMode == LayerBlendMode::Additive) {
                AnimationManager::ApplyAdditiveAnimation(targetPose, anim, time, maskPtr, weight, false);
            } else {
                AnimationManager::ApplyOverlayAnimation(targetPose, anim, time, maskPtr, weight, false);
            }
        };

        if (layer.isBlending && layer.previousAnimation && layer.animation) {
            // レイヤー内クロスフェード: 旧アニメーション → 新アニメーションへ滑らかに遷移
            if (layer.blendMode == LayerBlendMode::Additive) {
                applyLayerPose(*layer.previousAnimation, layer.previousTime, currentLayerWeight * (1.0f - blendRatio));
                applyLayerPose(*layer.animation, layer.time, currentLayerWeight * blendRatio);
            } else {
                // Override 合成で (1-w)B + w((1-r)P + rC) を一時ポーズ確保なしで厳密計算
                const float currW = currentLayerWeight * blendRatio;
                const float denom = 1.0f - currW;
                const float prevW =
                    (denom > 1e-6f) ? std::clamp((currentLayerWeight * (1.0f - blendRatio)) / denom, 0.0f, 1.0f) : 0.0f;
                applyLayerPose(*layer.previousAnimation, layer.previousTime, prevW);
                applyLayerPose(*layer.animation, layer.time, currW);
            }
        } else if (layer.isBlending && layer.previousAnimation && !layer.animation) {
            // レイヤーフェードアウト
            applyLayerPose(*layer.previousAnimation, layer.previousTime, currentLayerWeight * (1.0f - blendRatio));
        } else if (layer.animation) {
            // 通常適用
            applyLayerPose(*layer.animation, layer.time, currentLayerWeight);
        }
    }

    // --- 3. プロシージャル・ボーンオフセットの適用（Aim Offset / 前傾チルト用） ---
    if (targetPose.data) {
        for (const auto& [boneName, rotOffset] : boneRotationOffsets_) {
            auto it = targetPose.data->jointMap.find(boneName);
            if (it != targetPose.data->jointMap.end()) {
                AnimationManager::ApplyBoneRotationOffset(targetPose, it->second, rotOffset);
            }
        }
    }

    // 計算済みローカル姿勢から全ジョイントのスケルトン空間行列を更新する
    AnimationManager::SkeletonUpdate(targetPose);
}

void Animator::ExtractRootMotion(const Animation* anim, const SkeletonData* skeleton, float prevTime, float currTime,
                                 Irufemi::Vector3& outDeltaTrans, Irufemi::Quaternion& outDeltaRot) {
    outDeltaTrans = {0.0f, 0.0f, 0.0f};
    outDeltaRot = {0.0f, 0.0f, 0.0f, 1.0f};
    if (!anim || !skeleton) {
        return;
    }

    if (anim->nodeAnimations.empty()) {
        return;
    }

    // ルートノードの取得（SkeletonData::root を直接使用して O(1) アクセス）
    if (skeleton->root < 0 || static_cast<size_t>(skeleton->root) >= skeleton->joints.size()) {
        return;
    }
    const std::string& rootNodeName = skeleton->joints[skeleton->root].name;

    auto rootIt = anim->nodeAnimations.find(rootNodeName);
    if (rootIt == anim->nodeAnimations.end()) {
        return;
    }

    const NodeAnimation& rootAnim = rootIt->second;

    // 前フレーム時刻と現フレーム時刻のルート移動・回転差分を算出する
    if (!rootAnim.translate.keyframes.empty()) {
        Irufemi::Vector3 prevPos = AnimationManager::CalculateValue(rootAnim.translate, prevTime);
        Irufemi::Vector3 currPos = AnimationManager::CalculateValue(rootAnim.translate, currTime);
        outDeltaTrans = currPos - prevPos;
    }
    if (!rootAnim.rotate.keyframes.empty()) {
        Irufemi::Quaternion prevRot = AnimationManager::CalculateValue(rootAnim.rotate, prevTime);
        Irufemi::Quaternion currRot = AnimationManager::CalculateValue(rootAnim.rotate, currTime);
        // Quaternionの差分 (prevRot^-1 * currRot)
        outDeltaRot = Irufemi::Math::Multiply(Irufemi::Math::Inverse(prevRot), currRot);
    }
}

void Animator::Debug([[maybe_unused]] const char* objName) {
#if defined USE_IMGUI
    std::string name = std::string("Animator: ") + (objName ? objName : "Unnamed");
    if (ImGui::TreeNode(name.c_str())) {
        ImGui::Text("Current Animation: %s", currentAnimationName_.c_str());
        ImGui::SliderFloat("Playback Speed", &playbackSpeed_, 0.0f, 3.0f);
        ImGui::Checkbox("Loop", &isLooping_);
        if (currentAnimation_ && engine_ && engine_->GetDebugUI()) {
            engine_->GetDebugUI()->DebugAnimationControl(*currentAnimation_, animationTime_);
        }
        if (ImGui::Button("Reset Time")) {
            animationTime_ = 0.0f;
        }
        if (isBlending_ && fadeDuration_ > 0.0f) {
            ImGui::ProgressBar(std::clamp(fadeTimer_ / fadeDuration_, 0.0f, 1.0f), ImVec2(0.0f, 0.0f), "Blending...");
        }
        ImGui::TreePop();
    }
#endif
}

void Animator::PlayLayer(LayerIndex layerIndex, const std::string& filename, bool loop, float fadeDuration,
                         float startTime, float playbackSpeed) {
    if (layerIndex == 0) {
        Play(filename, loop, fadeDuration);
        return;
    }

    if (layerIndex >= kMaxLayers || !engine_ || !engine_->GetAnimationManager()) {
        return;
    }

    auto newAnim = engine_->GetAnimationManager()->LoadAnimationFile(filename);
    if (!newAnim) {
        return;
    }

    if (layers_.size() <= layerIndex) {
        layers_.resize(layerIndex + 1);
    }

    // 指定レイヤーに再生中アニメーションがあればクロスフェード情報を退避して切り替える
    auto& layer = layers_[layerIndex];
    if (layer.animation && fadeDuration > 0.0f && layer.animationName != filename) {
        layer.previousAnimation = layer.animation;
        layer.previousTime = layer.time;
        layer.previousIsLooping = layer.isLooping;
        layer.fadeTimer = 0.0f;
        layer.fadeDuration = fadeDuration;
        layer.isBlending = true;
    } else {
        layer.isBlending = false;
        layer.previousAnimation.reset();
        layer.previousIsLooping = false;
    }

    layer.animation = newAnim;
    layer.animationName = filename;
    layer.time = (startTime >= 0.0f) ? startTime : 0.0f;
    layer.weight = 1.0f;
    layer.playbackSpeed = (playbackSpeed > 0.0f) ? playbackSpeed : 1.0f;
    layer.isLooping = loop;
    layer.isPlaying = true;
}

void Animator::StopLayer(LayerIndex layerIndex, float fadeDuration) {
    if (layerIndex == 0) {
        currentAnimation_.reset();
        currentAnimationName_.clear();
        return;
    }

    // フェード時間が指定されている場合は旧アニメーションを退避してフェードアウトさせる
    if (layerIndex < layers_.size()) {
        auto& layer = layers_[layerIndex];
        if (fadeDuration <= 0.0f) {
            layer.isPlaying = false;
            layer.isBlending = false;
            layer.previousAnimation.reset();
            layer.previousIsLooping = false;
            layer.animation.reset();
            layer.animationName.clear();
        } else {
            layer.previousAnimation = layer.animation;
            layer.previousTime = layer.time;
            layer.previousIsLooping = layer.isLooping;
            layer.fadeTimer = 0.0f;
            layer.fadeDuration = fadeDuration;
            layer.isBlending = true;
            layer.animation.reset();
            layer.animationName.clear();
        }
    }
}

void Animator::SetLayerMask(LayerIndex layerIndex, const BoneMask& mask) {
    if (layerIndex >= kMaxLayers) {
        return;
    }
    if (layers_.size() <= layerIndex) {
        layers_.resize(layerIndex + 1);
    }
    layers_[layerIndex].mask = mask;
}

void Animator::SetLayerWeight(LayerIndex layerIndex, float weight) {
    if (layerIndex >= kMaxLayers) {
        return;
    }
    if (layers_.size() <= layerIndex) {
        layers_.resize(layerIndex + 1);
    }
    layers_[layerIndex].weight = std::clamp(weight, 0.0f, 1.0f);
}

void Animator::SetLayerBlendMode(LayerIndex layerIndex, LayerBlendMode mode) {
    if (layerIndex >= kMaxLayers) {
        return;
    }
    if (layers_.size() <= layerIndex) {
        layers_.resize(layerIndex + 1);
    }
    layers_[layerIndex].blendMode = mode;
}

Animator::LayerBlendMode Animator::GetLayerBlendMode(LayerIndex layerIndex) const {
    if (layerIndex < layers_.size()) {
        return layers_[layerIndex].blendMode;
    }
    return LayerBlendMode::Override;
}

bool Animator::IsLayerPlaying(LayerIndex layerIndex) const {
    if (layerIndex == 0) {
        return currentAnimation_ != nullptr;
    }
    if (layerIndex < layers_.size()) {
        return layers_[layerIndex].isPlaying && layers_[layerIndex].animation != nullptr;
    }
    return false;
}

void Animator::SetBoneRotationOffset(const std::string& boneName, const Quaternion& offsetRotation) {
    boneRotationOffsets_[boneName] = offsetRotation;
}

void Animator::ClearBoneRotationOffset(const std::string& boneName) {
    boneRotationOffsets_.erase(boneName);
}

void Animator::ClearAllBoneRotationOffsets() {
    boneRotationOffsets_.clear();
}

} // namespace Irufemi
