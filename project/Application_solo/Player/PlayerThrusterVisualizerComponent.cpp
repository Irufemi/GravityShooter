#include "Player/PlayerThrusterVisualizerComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Effects/EffectManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Camera/CameraComponent.h"
#include "Framework/Component/Renderer/PrimitiveRendererComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Core/Math/MathFunction.h"
#include "Core/System/IrufemiEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

namespace {
constexpr int32_t kGravityDistortionEffectType = 29; // kPostProcessMode_GravityDistortion

constexpr float kGravityShiftScaleMultiplier = 1.75f;
constexpr float kBoostScaleMultiplier = 1.25f;
constexpr float kGravityShiftAuraFlashGlow = 3.2f;
constexpr float kThrusterScaleLerpSpeed = 12.0f;

const Irufemi::Vector4 kShiftRiftPlaneColor = {0.0f, 0.85f, 1.0f, 0.0f};
constexpr float kShiftRiftSeedIncrement = 1.37f;
constexpr float kShiftRiftSeedModulo = 100.0f;
constexpr float kMinDurationSec = 0.001f;
constexpr float kMinHalfTanFov = 0.05f;
constexpr float kShiftRiftMinDepth = 0.15f;
constexpr float kShiftRiftFallbackParam3 = 0.001f;
constexpr float kShiftRiftMaxRadiusUvRatio = 0.90f;
constexpr float kShiftRiftSlitModeRollOffset = 10.0f;

constexpr float kFovOffsetEpsilonRad = 0.0001f;
constexpr float kShiftFovBoostDeg = 4.5f; // 視認性を損なわない控えめなスピード感FOV
constexpr float kBoostFovBoostDeg = 1.8f;
constexpr float kShiftFovLerpSpeed = 24.0f;
constexpr float kNormalFovLerpSpeed = 6.5f;

const Irufemi::Vector4 kShiftVignetteColor = {0.015f, 0.18f, 0.30f, 0.85f};
constexpr float kShiftVignetteRadius = 0.78f;
constexpr float kShiftVignetteSoftness = 0.36f;

constexpr float kThrottleAuraGlowScale = 0.55f;
constexpr float kGravityShiftTargetGlow = 2.4f;
constexpr float kBoostTargetGlow = 1.0f;
constexpr float kGravityShiftGlowLerpSpeed = 22.0f;
constexpr float kNormalGlowLerpSpeed = 8.0f;
constexpr float kAuraGlowIntensityScale = 0.35f;
} // namespace

void PlayerThrusterVisualizerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Nozzle Offset", &nozzleOffset_);
    RegisterProperty("Min Scale Z", &minScaleZ_);
    RegisterProperty("Max Scale Z", &maxScaleZ_);
}

void PlayerThrusterVisualizerComponent::Initialize() {
    currentScaleZ_ = minScaleZ_;
    targetScaleZ_ = minScaleZ_;
    isThrusterActive_ = false;
    healthComp_ = nullptr;
    effectMaskComp_ = nullptr;
    currentThrottle_ = 0.0f;
    currentAuraGlowFactor_ = 0.0f;
    hasCachedBaseRimColor_ = false;
    isBoosting_ = false;
    isGravityShifting_ = false;
    isWarpEntry_ = true;
    isDynamicallySpawnedThruster_ = false;
    mainCameraObj_.reset();
    baseCameraFovRad_ = 0.0f;
    hasCachedBaseFov_ = false;
    currentFovOffsetRad_ = 0.0f;
    shiftRiftObj_.reset();
    shiftRiftMask_ = nullptr;
    isShiftRiftActive_ = false;
    shiftRiftElapsed_ = 0.0f;
    shiftRiftRollAngle_ = 0.0f;
    shiftRiftWorldPos_ = {0.0f, 0.0f, 0.0f};
    lastParentWorldPos_ = {0.0f, 0.0f, 0.0f};
    hasLastParentWorldPos_ = false;
    shiftVignetteTimer_ = 0.0f;
    hasCachedBaseVignette_ = false;
    didEnableVignetteMode_ = false;
}

void PlayerThrusterVisualizerComponent::Start() {
    if (!gameObject_) {
        return;
    }

    // 自機ヘルス・EffectMaskをキャッシュ
    healthComp_ = gameObject_->GetComponent<PlayerHealthComponent>();
    effectMaskComp_ = gameObject_->GetComponent<Irufemi::EffectMaskComponent>();
    if (effectMaskComp_) {
        baseRimColor_ = effectMaskComp_->GetCustomParams().color1;
        hasCachedBaseRimColor_ = true;
    }

    // 1. まずシーン上でPlayer配下（PlayerVFXRoot -> PlayerThrusterRoot
    // 等）に事前アタッチされている常設エフェクトを再帰探索
    std::shared_ptr<Irufemi::GameObject> thruster = nullptr;
    std::function<void(const Irufemi::GameObject&)> findThruster = [&](const Irufemi::GameObject& node) {
        for (const auto& child : node.GetChildren()) {
            if (!child || child->IsDestroyed()) {
                continue;
            }
            if (child->GetName() == "PlayerThrusterRoot" ||
                child->GetSourcePrefabPath().find("player_gravity_aura_effect") != std::string::npos) {
                thruster = child;
                isDynamicallySpawnedThruster_ = false;
                return;
            }
            findThruster(*child);
            if (thruster) {
                return;
            }
        }
    };
    findThruster(*gameObject_);

    // 事前アタッチが見つからないシーンのみ EffectManager 経由でフォールバック生成
    if (!thruster) {
        if (auto fxMgr = EffectManagerComponent::GetInstance()) {
            thruster = fxMgr->PlayAttachedEffect("Thruster", gameObject_->shared_from_this(), nozzleOffset_);
            if (thruster) {
                isDynamicallySpawnedThruster_ = true;
            }
        }
    }

    if (thruster) {
        thrusterObj_ = thruster;
        if (auto t = thruster->GetComponent<Irufemi::TransformComponent>()) {
            t->SetPosition(nozzleOffset_);
            t->CheckAndComputeMatrix();
        }
        if (!isThrusterActive_) {
            thruster->SetIsActive(false);
            auto emitters = thruster->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>();
            for (auto pe : emitters) {
                pe->Stop();
            }
        }
    }

    // 2. RailShooterPlayerComponent のイベントを購読 (Observer パターン)
    if (auto playerComp = gameObject_->GetComponent<RailShooterPlayerComponent>()) {
        isWarpEntry_ = (playerComp->GetCurrentFlightState() == PlayerFlightState::WarpEntry);
        std::weak_ptr<Irufemi::GameObject> weakSelf = gameObject_->shared_from_this();
        throttleListenerId_ = playerComp->AddOnThrottleChangeListener([this, weakSelf](float throttle) {
            if (!weakSelf.expired()) {
                OnThrottleChanged(throttle);
            }
        });
        stateListenerId_ = playerComp->AddOnStateChangeListener(
            [this, weakSelf](PlayerFlightState newState, PlayerFlightState oldState) {
                if (!weakSelf.expired()) {
                    OnStateChanged(newState, oldState);
                }
            });
    }

    // 3. 回避用3D局所重力歪曲ノードを Start() 時点で事前生成・非アクティブ待機（実行時ヒッチ・遅延生成を排除）
    EnsureShiftRiftObject();
}

void PlayerThrusterVisualizerComponent::OnDestroy() {
    CleanupFlightCameraFeedback();

    if (shiftRiftObj_) {
        shiftRiftObj_->Destroy();
        shiftRiftObj_.reset();
        shiftRiftMask_ = nullptr;
    }

    // リスナーの明示的な購読解除 (Unsubscribe)
    if (gameObject_) {
        if (auto playerComp = gameObject_->GetComponent<RailShooterPlayerComponent>()) {
            if (throttleListenerId_ != 0) {
                playerComp->RemoveOnThrottleChangeListener(throttleListenerId_);
                throttleListenerId_ = 0;
            }
            if (stateListenerId_ != 0) {
                playerComp->RemoveOnStateChangeListener(stateListenerId_);
                stateListenerId_ = 0;
            }
        }
    }
    isThrusterActive_ = false;
    if (auto thruster = thrusterObj_.lock()) {
        auto emitters = thruster->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>();
        for (auto pe : emitters) {
            pe->Stop();
        }
        if (isDynamicallySpawnedThruster_) {
            thruster->Destroy();
        }
        thrusterObj_.reset();
    }
}

void PlayerThrusterVisualizerComponent::SetThrusterActive(bool active) {
    isThrusterActive_ = active;
    if (auto thruster = thrusterObj_.lock()) {
        if (!active) {
            // 1. 全エミッターを停止（Stop()内で即座にGPUバッファへemit=0をフラッシュ）
            auto emitters = thruster->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>();
            for (auto pe : emitters) {
                pe->Stop();
            }

            // 2. スラスター本体および全子ノードのスケールを即座にゼロへ潰し、描画を視覚的にも完全遮断
            if (auto t = thruster->GetComponent<Irufemi::TransformComponent>()) {
                t->SetScale({0.0f, 0.0f, 0.0f});
                t->CheckAndComputeMatrix();
            }
            auto allTransforms = thruster->GetComponentsInChildren<Irufemi::TransformComponent>();
            for (auto childT : allTransforms) {
                if (childT) {
                    childT->SetScale({0.0f, 0.0f, 0.0f});
                    childT->CheckAndComputeMatrix();
                }
            }
            currentScaleZ_ = 0.0f;
            targetScaleZ_ = 0.0f;

            // 3. 自機撃破・死亡時は GameObject 自体を即座にシーンから破棄する
            if (healthComp_ && healthComp_->IsDead()) {
                thruster->Destroy();
                thrusterObj_.reset();
            } else {
                thruster->SetIsActive(false);
            }
        } else {
            thruster->SetIsActive(true);
            if (auto t = thruster->GetComponent<Irufemi::TransformComponent>()) {
                t->SetScale({1.0f, 1.0f, 1.0f});
                t->CheckAndComputeMatrix();
            }
            auto allTransforms = thruster->GetComponentsInChildren<Irufemi::TransformComponent>();
            for (auto childT : allTransforms) {
                if (childT) {
                    childT->SetScale({1.0f, 1.0f, 1.0f});
                    childT->CheckAndComputeMatrix();
                }
            }
            auto emitters = thruster->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>();
            for (auto pe : emitters) {
                pe->Restart(false);
            }
        }
    }
}

void PlayerThrusterVisualizerComponent::OnThrottleChanged(float throttle) {
    currentThrottle_ = std::clamp(throttle, 0.0f, 1.0f);
    // スロットル（0.0〜1.0）に応じて目標の重力航跡スケールを決定
    targetScaleZ_ = std::lerp(minScaleZ_, maxScaleZ_, currentThrottle_);
}

void PlayerThrusterVisualizerComponent::OnStateChanged(PlayerFlightState newState, PlayerFlightState oldState) {
    isWarpEntry_ = (newState == PlayerFlightState::WarpEntry);
    isBoosting_ = (newState == PlayerFlightState::Boost);
    isGravityShifting_ = (newState == PlayerFlightState::GravityShift);

    if (newState == PlayerFlightState::Dying) {
        // 撃破時は重力オーラおよびFOV・3D局所歪曲を即座に完全停止・復元
        CleanupFlightCameraFeedback();
        SetThrusterActive(false);
    } else if (newState == PlayerFlightState::GravityShift && oldState != PlayerFlightState::GravityShift) {
        targetScaleZ_ = maxScaleZ_ * kGravityShiftScaleMultiplier; // 重力位相スライド時は重力航跡を瞬間伸長
        currentAuraGlowFactor_ =
            kGravityShiftAuraFlashGlow; // 発動瞬間の高輝度シアンリムフラッシュ（視認性を損なわない輪郭発光）

        // 案①: 進行方向へ引き伸ばした楕円スリット3D局所重力歪曲を発動地点へ配置
        // ＆ 画面縁シアン重力ビネットをトリガー（画面中央の視認性は100%クリア維持）
        if (!isWarpEntry_ && !(healthComp_ && healthComp_->IsDead())) {
            TriggerShiftRiftDistortion();
            if (!(healthComp_ && healthComp_->IsDamageInvincible())) {
                if (auto engine = GetEngine()) {
                    if (auto ppm = engine->GetPostProcessManager()) {
                        if (!hasCachedBaseVignette_) {
                            const auto& vp = ppm->GetVignetteParams();
                            baseVignetteColor_ = vp.color;
                            baseVignetteRadius_ = vp.radius;
                            baseVignetteSoftness_ = vp.softness;
                            hasCachedBaseVignette_ = true;
                            if (!ppm->HasActiveMode(Irufemi::PostProcessMode::Vignette,
                                                    Irufemi::PostProcessManager::Layer::PreUI)) {
                                ppm->AddActiveMode(Irufemi::PostProcessMode::Vignette,
                                                   Irufemi::PostProcessManager::Layer::PreUI);
                                didEnableVignetteMode_ = true;
                            }
                        }
                        shiftVignetteTimer_ = shiftVignetteDuration_;
                    }
                }
            }
        }
    } else if (newState == PlayerFlightState::Boost) {
        targetScaleZ_ = maxScaleZ_ * kBoostScaleMultiplier; // 高速移動時は重力航跡をやや伸長
    }
}

void PlayerThrusterVisualizerComponent::EnsureShiftRiftObject() {
    if (shiftRiftObj_ && shiftRiftMask_) {
        return;
    }
    if (!gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    auto riftObj = std::make_shared<Irufemi::GameObject>("PlayerGravityShiftRift");
    riftObj->SetIsSerializable(false);
    riftObj->SetHideInHierarchy(true);

    auto prim = riftObj->AddComponent<Irufemi::PrimitiveRendererComponent>();
    auto maskComp = riftObj->AddComponent<Irufemi::EffectMaskComponent>();

    scene->AddGameObject(riftObj);
    if (!prim->GetRenderable()) {
        prim->Initialize();
    }
    prim->SetShape(Irufemi::PrimitiveType::Plane);
    prim->SetTexture("");
    prim->SetEnableLighting(false);
    prim->SetColor(kShiftRiftPlaneColor);
    prim->SetIsTransparent(true);

    maskComp->SetCustomEffectType(kGravityDistortionEffectType);
    maskComp->SetEnableEffectMask(false);
    riftObj->SetIsActive(false);

    shiftRiftObj_ = riftObj;
    shiftRiftMask_ = maskComp.get();
}

void PlayerThrusterVisualizerComponent::TriggerShiftRiftDistortion() {
    EnsureShiftRiftObject();
    if (!shiftRiftObj_ || !shiftRiftMask_ || !gameObject_) {
        return;
    }
    auto transform = gameObject_->GetTransform();
    if (!transform) {
        return;
    }

    // 進行方向ベクトルから楕円スリットの回転角（スクリーンXY平面）を算出
    Irufemi::Vector3 dir = {1.0f, 0.0f, 0.0f};
    if (auto playerComp = gameObject_->GetComponent<RailShooterPlayerComponent>()) {
        dir = playerComp->GetLastShiftDirection();
    }
    shiftRiftRollAngle_ = std::atan2(dir.y, dir.x);
    shiftRiftSeed_ = std::fmod(shiftRiftSeed_ + kShiftRiftSeedIncrement, kShiftRiftSeedModulo);
    shiftRiftWorldPos_ = transform->GetWorldPosition();
    shiftRiftElapsed_ = 0.0f;
    isShiftRiftActive_ = true;

    if (auto parent = gameObject_->GetParent()) {
        if (auto pt = parent->GetTransform()) {
            lastParentWorldPos_ = pt->GetWorldPosition();
            hasLastParentWorldPos_ = true;
        }
    }

    shiftRiftObj_->SetIsActive(true);
    shiftRiftMask_->SetCustomEffectType(kGravityDistortionEffectType);
    shiftRiftMask_->SetEnableEffectMask(true);

    // 発火フレームに即時パラメータを同期（1フレーム遅延を防止）
    UpdateShiftRiftDistortion(0.0f);
}

void PlayerThrusterVisualizerComponent::UpdateShiftRiftDistortion(float dt) {
    if (!isShiftRiftActive_ || !shiftRiftObj_ || !shiftRiftMask_) {
        return;
    }

    shiftRiftElapsed_ += dt;
    if (shiftRiftElapsed_ >= shiftRiftDuration_) {
        isShiftRiftActive_ = false;
        shiftRiftElapsed_ = 0.0f;
        shiftRiftMask_->SetEnableEffectMask(false);
        shiftRiftObj_->SetIsActive(false);
        return;
    }

    // レール前進移動量（親台車の移動差分）を加算し、高速スクロール中でも視界内に裂け目を留める
    Irufemi::Vector3 cartDelta = {0.0f, 0.0f, 0.0f};
    if (gameObject_) {
        if (auto parent = gameObject_->GetParent()) {
            if (auto pt = parent->GetTransform()) {
                const Irufemi::Vector3 currParentPos = pt->GetWorldPosition();
                if (hasLastParentWorldPos_) {
                    cartDelta = currParentPos - lastParentWorldPos_;
                }
                lastParentWorldPos_ = currParentPos;
                hasLastParentWorldPos_ = true;
            }
        }
    }
    shiftRiftWorldPos_ = shiftRiftWorldPos_ + cartDelta;

    auto engine = GetEngine();
    auto camMgr = engine ? engine->GetCameraManager() : nullptr;
    auto camera = camMgr ? camMgr->GetActiveCamera() : nullptr;
    auto riftTransform = shiftRiftObj_->GetTransform();
    if (!camera || !riftTransform) {
        return;
    }

    const float progress = std::clamp(shiftRiftElapsed_ / (std::max)(shiftRiftDuration_, kMinDurationSec), 0.0f, 1.0f);

    // 正方形ビルボードPlane（内接円外をシェーダーで無加工バイパスするため、四角いエッジ見切れが1pxも発生しない）
    const float diameter = shiftRiftWorldRadius_ * 2.0f;
    riftTransform->SetWorldPosition(shiftRiftWorldPos_);
    riftTransform->SetWorldRotation(camera->GetRotate());
    riftTransform->SetWorldScale({diameter, diameter, 1.0f});

    const Irufemi::Matrix4x4 viewMat = camera->GetViewMatrix();
    const Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();
    const float halfTanFov = (std::max)(std::tan(camera->GetFovY() * 0.5f), kMinHalfTanFov);

    const Irufemi::Vector3 viewPos = Irufemi::Math::Transform(shiftRiftWorldPos_, viewMat);
    const float depth = viewPos.z;

    Irufemi::PostProcessManager::CustomEffectParams cParams{};
    if (depth <= kShiftRiftMinDepth) {
        cParams.param1 = 0.0f;
        cParams.param3 = kShiftRiftFallbackParam3;
        shiftRiftMask_->SetCustomParams(cParams);
        return;
    }

    const Irufemi::Vector3 clipPos = Irufemi::Math::Transform(shiftRiftWorldPos_, viewProj);
    const float centerU = (clipPos.x + 1.0f) * 0.5f;
    const float centerV = (1.0f - clipPos.y) * 0.5f;

    // 正方形Planeの内接円に対応する等方UV最大半径を厳密算出
    const float radiusUV = shiftRiftWorldRadius_ / (2.0f * depth * halfTanFov);
    const float maxRadiusUV = radiusUV * kShiftRiftMaxRadiusUvRatio;

    cParams.color1 = {centerU, centerV, progress, shiftRiftSeed_};
    cParams.param1 = shiftRiftIntensity_;
    cParams.param2 = maxRadiusUV;
    cParams.param3 =
        kShiftRiftSlitModeRollOffset + shiftRiftRollAngle_; // >= 2.0f で不定形・進行方向スリット重力裂け目モード有効
    cParams.param4 = shiftRiftChromatic_;
    shiftRiftMask_->SetCustomParams(cParams);
}

Irufemi::CameraComponent* PlayerThrusterVisualizerComponent::ResolveMainCameraComponent() {
    auto camObj = mainCameraObj_.lock();
    if (!camObj && gameObject_) {
        if (auto scene = gameObject_->GetScene()) {
            camObj = scene->FindGameObject("MainCamera");
            mainCameraObj_ = camObj;
        }
    }
    return camObj ? camObj->GetComponent<Irufemi::CameraComponent>() : nullptr;
}

void PlayerThrusterVisualizerComponent::CleanupFlightCameraFeedback() {
    if (hasCachedBaseFov_ && currentFovOffsetRad_ > kFovOffsetEpsilonRad) {
        if (auto cam = ResolveMainCameraComponent()) {
            cam->SetFovAngleY(baseCameraFovRad_);
        }
    }
    currentFovOffsetRad_ = 0.0f;

    if (isShiftRiftActive_) {
        isShiftRiftActive_ = false;
        shiftRiftElapsed_ = 0.0f;
        if (shiftRiftMask_) {
            shiftRiftMask_->SetEnableEffectMask(false);
        }
        if (shiftRiftObj_) {
            shiftRiftObj_->SetIsActive(false);
        }
    }

    if (hasCachedBaseVignette_) {
        if (auto engine = GetEngine()) {
            if (auto ppm = engine->GetPostProcessManager()) {
                auto& vp = ppm->EditVignetteParams();
                vp.color = baseVignetteColor_;
                vp.radius = baseVignetteRadius_;
                vp.softness = baseVignetteSoftness_;
                if (didEnableVignetteMode_) {
                    ppm->RemoveActiveMode(Irufemi::PostProcessMode::Vignette);
                }
            }
        }
        hasCachedBaseVignette_ = false;
        didEnableVignetteMode_ = false;
    }
    shiftVignetteTimer_ = 0.0f;
}

void PlayerThrusterVisualizerComponent::UpdateFlightCameraFeedback(float dt) {
    // 導入ワープ中や死亡中は StageIntroDirector / PlayerDeathStates がカメラを制御するため干渉しない
    if (isWarpEntry_ || (healthComp_ && healthComp_->IsDead())) {
        return;
    }

    float targetFovBoostDeg = 0.0f;
    if (isGravityShifting_) {
        targetFovBoostDeg = kShiftFovBoostDeg;
    } else if (isBoosting_) {
        targetFovBoostDeg = kBoostFovBoostDeg;
    }
    const float targetFovOffsetRad = Irufemi::Math::ToRadian(targetFovBoostDeg);

    // 1. カメラFOVの滑らかな動的連動
    if (targetFovOffsetRad > kFovOffsetEpsilonRad || currentFovOffsetRad_ > kFovOffsetEpsilonRad) {
        if (auto cam = ResolveMainCameraComponent()) {
            if (!hasCachedBaseFov_) {
                baseCameraFovRad_ = cam->GetFovAngleY();
                hasCachedBaseFov_ = true;
            }
            const float fovSpeed = isGravityShifting_ ? kShiftFovLerpSpeed : kNormalFovLerpSpeed;
            const float fovBlend = 1.0f - std::exp(-fovSpeed * dt);
            currentFovOffsetRad_ = std::lerp(currentFovOffsetRad_, targetFovOffsetRad, fovBlend);
            if (currentFovOffsetRad_ < kFovOffsetEpsilonRad && targetFovOffsetRad == 0.0f) {
                currentFovOffsetRad_ = 0.0f;
            }
            cam->SetFovAngleY(baseCameraFovRad_ + currentFovOffsetRad_);
        }
    }

    // 2. 案①: 楕円スリット3D局所重力歪曲の更新
    UpdateShiftRiftDistortion(dt);

    // 3. 回避時・画面縁シアン重力ビネットの減衰補間（被弾時は被弾演出を優先して即時終了）
    if (shiftVignetteTimer_ > 0.0f || hasCachedBaseVignette_) {
        if (healthComp_ && healthComp_->IsDamageInvincible()) {
            if (didEnableVignetteMode_) {
                if (auto engine = GetEngine()) {
                    if (auto ppm = engine->GetPostProcessManager()) {
                        ppm->RemoveActiveMode(Irufemi::PostProcessMode::Vignette);
                    }
                }
                didEnableVignetteMode_ = false;
            }
            shiftVignetteTimer_ = 0.0f;
            hasCachedBaseVignette_ = false;
            return;
        }
        if (auto engine = GetEngine()) {
            if (auto ppm = engine->GetPostProcessManager()) {
                shiftVignetteTimer_ = (std::max)(0.0f, shiftVignetteTimer_ - dt);
                auto& vp = ppm->EditVignetteParams();
                if (shiftVignetteTimer_ > 0.0f) {
                    const float t = shiftVignetteTimer_ / (std::max)(shiftVignetteDuration_, kMinDurationSec);
                    const float w = t * t; // 鋭い立ち上がり＋滑らかな減衰
                    vp.color = {std::lerp(baseVignetteColor_.x, kShiftVignetteColor.x, w),
                                std::lerp(baseVignetteColor_.y, kShiftVignetteColor.y, w),
                                std::lerp(baseVignetteColor_.z, kShiftVignetteColor.z, w),
                                std::lerp(baseVignetteColor_.w, kShiftVignetteColor.w, w)};
                    vp.radius = std::lerp(baseVignetteRadius_, kShiftVignetteRadius, w);
                    vp.softness = std::lerp(baseVignetteSoftness_, kShiftVignetteSoftness, w);
                } else if (hasCachedBaseVignette_) {
                    vp.color = baseVignetteColor_;
                    vp.radius = baseVignetteRadius_;
                    vp.softness = baseVignetteSoftness_;
                    if (didEnableVignetteMode_) {
                        ppm->RemoveActiveMode(Irufemi::PostProcessMode::Vignette);
                        didEnableVignetteMode_ = false;
                    }
                    hasCachedBaseVignette_ = false;
                }
            }
        }
    }
}

void PlayerThrusterVisualizerComponent::UpdateGravityAuraGlow(float dt) {
    if (!effectMaskComp_ && gameObject_) {
        effectMaskComp_ = gameObject_->GetComponent<Irufemi::EffectMaskComponent>();
    }
    if (!effectMaskComp_) {
        return;
    }

    // 被弾無敵点滅中は PlayerHealthComponent の警告赤点滅を優先し、競合を回避（回避無敵時はシアン発光を許可）
    if (healthComp_ && healthComp_->IsDamageInvincible()) {
        return;
    }

    if (!hasCachedBaseRimColor_) {
        baseRimColor_ = effectMaskComp_->GetCustomParams().color1;
        hasCachedBaseRimColor_ = true;
    }

    float targetGlow = currentThrottle_ * kThrottleAuraGlowScale;
    if (isGravityShifting_) {
        targetGlow = kGravityShiftTargetGlow;
    } else if (isBoosting_) {
        targetGlow = kBoostTargetGlow;
    }
    const float glowLerpSpeed = isGravityShifting_ ? kGravityShiftGlowLerpSpeed : kNormalGlowLerpSpeed;
    const float lerpFactor = 1.0f - std::exp(-glowLerpSpeed * dt);
    currentAuraGlowFactor_ = std::lerp(currentAuraGlowFactor_, targetGlow, lerpFactor);

    // 移動速度・重力シフトに連動して全身シアンリム発光の輝度を増減（通常 1.0x〜1.35x / シフト時最大 ~1.84x）
    const float intensityMul = 1.0f + kAuraGlowIntensityScale * currentAuraGlowFactor_;
    auto params = effectMaskComp_->GetCustomParams();
    params.color1 = {baseRimColor_.x * intensityMul, baseRimColor_.y * intensityMul, baseRimColor_.z * intensityMul,
                     baseRimColor_.w};
    effectMaskComp_->SetCustomParams(params);
}

void PlayerThrusterVisualizerComponent::Update() {
    // 自機が存在しない、非アクティブ、または親が休眠している場合は即座に完全停止
    if (!gameObject_ || !gameObject_->GetIsActive()) {
        if (isThrusterActive_) {
            SetThrusterActive(false);
        }
        return;
    }

    // 自機が死亡・撃破状態（PlayerHealthComponent::IsDead）なら自動的に完全消火
    if (healthComp_ && healthComp_->IsDead()) {
        if (isThrusterActive_) {
            SetThrusterActive(false);
        }
        return;
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    float dt = engine->GetGameDeltaTime();
    if (dt <= 0.0f) {
        return;
    }

    // スラスター本体の補間更新（スラスター有効時のみ）
    if (isThrusterActive_) {
        float lerpFactor = 1.0f - std::exp(-kThrusterScaleLerpSpeed * dt);
        currentScaleZ_ = std::lerp(currentScaleZ_, targetScaleZ_, lerpFactor);

        if (auto thruster = thrusterObj_.lock()) {
            if (auto transform = thruster->GetComponent<Irufemi::TransformComponent>()) {
                // 全身ボリューム放出の自然な軌道トレイルを維持するためスケールは等倍固定
                transform->SetScale({1.0f, 1.0f, 1.0f});
            }
        }
    }

    // 全身重力リム発光・カメラFOV・3D重力裂け目・シアンビネットはスラスター状態から分離して独立更新
    UpdateGravityAuraGlow(dt);
    UpdateFlightCameraFeedback(dt);
}
