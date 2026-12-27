#include "RailMechanics/RailShooterPlayerComponent.h"
#include <cstdint>
#include "Player/PlayerHealthComponent.h"
#include "Input/GameAction.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/Component/Logic/AnimatorComponent.h"
#include "Core/Math/MathFunction.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Core/AttractDemoManager.h"
#include <algorithm>
#include <cmath>

namespace {

// インスペクタプロパティ範囲
constexpr float kShiftDurationMin = 0.1f;
constexpr float kShiftDurationMax = 0.6f;
constexpr float kSlideBrakeDurationMin = 0.05f;
constexpr float kSlideBrakeDurationMax = 0.8f;
constexpr float kSlideBrakeFrictionMin = 0.5f;
constexpr float kSlideBrakeFrictionMax = 10.0f;
constexpr float kShiftCooldownMin = 0.2f;
constexpr float kShiftCooldownMax = 3.0f;
constexpr float kShiftInvincibilityMin = 0.05f;
constexpr float kShiftInvincibilityMax = 0.5f;
constexpr float kShiftSpeedMultiplierMin = 1.5f;
constexpr float kShiftSpeedMultiplierMax = 5.0f;
constexpr float kShiftMaxRollBonusMin = 0.0f;
constexpr float kShiftMaxRollBonusMax = 0.8f;

// グラビティ・シフト演出・物理パラメータ
constexpr float kShiftShakeIntensity = 0.12f;
constexpr int32_t kShiftShakeFrames = 5;
constexpr float kShiftShakeFrequency = 28.0f;
constexpr float kShiftSpeedDecayCurve = 0.38f;
constexpr float kBrakeSteerFactor = 0.55f;
constexpr float kMinDenominatorEpsilon = 0.001f;

// 体幹ボーン制御（グラビティ・シフト姿勢）
constexpr float kShiftSpine1BasePitch = 0.06f;
constexpr float kShiftSpine1PitchByDirY = 0.06f;
constexpr float kShiftSpine1YawByDirX = 0.10f;
constexpr float kShiftSpine1RollByDirX = 0.08f;
constexpr float kShiftSpine2BasePitch = 0.05f;
constexpr float kShiftSpine2PitchByDirY = 0.05f;
constexpr float kShiftSpine2YawByDirX = 0.08f;
constexpr float kShiftSpine2RollByDirX = 0.06f;
constexpr float kShiftNeckBasePitch = -0.05f;
constexpr float kShiftNeckPitchByDirY = 0.04f;
constexpr float kShiftNeckYawByDirX = 0.09f;
constexpr float kShiftNeckRollByDirX = 0.04f;

// 体幹ボーン制御（ブレーキ姿勢・補間）
constexpr float kBrakeSpine1Pitch = -0.08f;
constexpr float kBrakeSpine1Yaw = 0.04f;
constexpr float kBrakeSpine1Roll = 0.03f;
constexpr float kBrakeSpine2Pitch = -0.06f;
constexpr float kBrakeSpine2Yaw = 0.03f;
constexpr float kBrakeSpine2Roll = 0.02f;
constexpr float kBrakeNeckPitch = 0.05f;
constexpr float kBrakeNeckYaw = 0.04f;
constexpr float kShiftBodyPoseLerpSpeed = 22.0f;
constexpr float kBrakeBodyPoseLerpSpeed = 10.0f;
constexpr float kBodyPoseResidualThreshold = 0.005f;

// ステート遷移しきい値
constexpr float kBoostInputThreshold = 0.8f;
constexpr float kBoostSpeedRatio = 0.80f;
constexpr float kBrakeInputMax = 0.1f;
constexpr float kBrakeSpeedMin = 3.0f;
constexpr float kCruiseSpeedMin = 0.3f;

// 入力しきい値
constexpr float kAnalogStickDeadZone = 0.1f;
constexpr float kInputThreshold = 0.1f;

// 姿勢制御・ホバリングパラメータ
constexpr float kMaxHumanoidShiftRoll = 0.65f;
constexpr float kShiftMaxPitchBonus = 0.08f;
constexpr float kShiftRollPitchLerpSpeed = 22.0f;
constexpr float kBoostRollPitchLerpSpeed = 14.0f;
constexpr float kNormalRollPitchLerpSpeed = 10.0f;
constexpr float kYawLerpSpeed = 8.0f;
constexpr float kHoverPitchFreq = 0.85f;
constexpr float kHoverPitchAmp = 0.02f;
constexpr float kHoverRollFreq = 0.65f;
constexpr float kHoverRollAmp = 0.025f;

} // namespace

void RailShooterPlayerComponent::Initialize() {
    shiftTimer_ = 0.0f;
    slideBrakeTimer_ = 0.0f;
    shiftCooldownTimer_ = 0.0f;
    shiftDir_ = {1.0f, 0.0f, 0.0f};
    lastMoveDir_ = {1.0f, 0.0f, 0.0f};
    currentSpine1Euler_ = {0.0f, 0.0f, 0.0f};
    currentSpine2Euler_ = {0.0f, 0.0f, 0.0f};
    currentNeckEuler_ = {0.0f, 0.0f, 0.0f};
    hasActiveShiftBodyPose_ = false;
    animatorComp_ = nullptr;
    healthComp_ = nullptr;
}

void RailShooterPlayerComponent::Start() {
    if (gameObject_) {
        animatorComp_ = gameObject_->GetComponent<Irufemi::AnimatorComponent>();
        healthComp_ = gameObject_->GetComponent<PlayerHealthComponent>();
    }
}

void RailShooterPlayerComponent::OnRegisterProperties() {
    RegisterProperty("XYSpeed", &xySpeed_);
    RegisterProperty("MoveLimitMin", &moveLimitMin_);
    RegisterProperty("MoveLimitMax", &moveLimitMax_);
    RegisterProperty("Acceleration", &acceleration_);
    RegisterProperty("Friction", &friction_);
    RegisterProperty("MaxSpeed", &maxSpeed_);
    RegisterProperty("MaxRollAngle", &maxRollAngle_);
    RegisterProperty("MaxPitchAngle", &maxPitchAngle_);
    RegisterProperty("BaseFlightPitch", &baseFlightPitch_);
    RegisterProperty("MaxYawAngle", &maxYawAngle_);
    RegisterProperty("HoverAmplitude", &hoverAmplitude_);
    RegisterProperty("HoverFrequency", &hoverFrequency_);
    RegisterPropertyRange("Shift Duration", &shiftDuration_, kShiftDurationMin, kShiftDurationMax);
    RegisterPropertyRange("Slide Brake Duration", &slideBrakeDuration_, kSlideBrakeDurationMin, kSlideBrakeDurationMax);
    RegisterPropertyRange("Slide Brake Friction", &slideBrakeFriction_, kSlideBrakeFrictionMin, kSlideBrakeFrictionMax);
    RegisterPropertyRange("Shift Cooldown", &shiftCooldown_, kShiftCooldownMin, kShiftCooldownMax);
    RegisterPropertyRange("Shift Invincibility", &shiftInvincibilityDuration_, kShiftInvincibilityMin,
                          kShiftInvincibilityMax);
    RegisterPropertyRange("Shift Speed Multiplier", &shiftSpeedMultiplier_, kShiftSpeedMultiplierMin,
                          kShiftSpeedMultiplierMax);
    RegisterPropertyRange("Shift Max Roll Bonus", &shiftMaxRollBonus_, kShiftMaxRollBonusMin, kShiftMaxRollBonusMax);
}

bool RailShooterPlayerComponent::RemoveOnStateChangeListener(ListenerId id) {
    auto it = std::remove_if(stateChangeListeners_.begin(), stateChangeListeners_.end(),
                             [id](const StateListenerEntry& entry) { return entry.id == id; });
    if (it != stateChangeListeners_.end()) {
        stateChangeListeners_.erase(it, stateChangeListeners_.end());
        return true;
    }
    return false;
}

bool RailShooterPlayerComponent::RemoveOnThrottleChangeListener(ListenerId id) {
    auto it = std::remove_if(throttleChangeListeners_.begin(), throttleChangeListeners_.end(),
                             [id](const ThrottleListenerEntry& entry) { return entry.id == id; });
    if (it != throttleChangeListeners_.end()) {
        throttleChangeListeners_.erase(it, throttleChangeListeners_.end());
        return true;
    }
    return false;
}

bool RailShooterPlayerComponent::RemoveOnShiftRejectedListener(ListenerId id) {
    auto it = std::remove_if(shiftRejectedListeners_.begin(), shiftRejectedListeners_.end(),
                             [id](const ShiftRejectedListenerEntry& entry) { return entry.id == id; });
    if (it != shiftRejectedListeners_.end()) {
        shiftRejectedListeners_.erase(it, shiftRejectedListeners_.end());
        return true;
    }
    return false;
}

void RailShooterPlayerComponent::SetState(PlayerFlightState newState) {
    if (currentState_ == newState) {
        return;
    }
    PlayerFlightState oldState = currentState_;
    currentState_ = newState;

    // リスナーへの通知（Observerパターン: 通知中の追加・削除によるイテレータ無効化防止のためコピーで反復）
    const auto listeners = stateChangeListeners_;
    for (const auto& entry : listeners) {
        if (entry.callback) {
            entry.callback(newState, oldState);
        }
    }
}

void RailShooterPlayerComponent::TriggerGravityShift(const Irufemi::Vector3& shiftDir) {
    // グラビティ・シフト（能動回避ダッシュ）の発動処理:
    // 移動速度ブースト・短時間の無敵付与・カメラキックシェイクを連動させ、回避成功時の手触りを強調する。
    shiftDir_ = shiftDir;
    shiftTimer_ = shiftDuration_;
    slideBrakeTimer_ = 0.0f;
    shiftCooldownTimer_ = shiftCooldown_;

    // 能動回避用の短時間無敵を付与（被弾赤点滅は発生させない）
    if (gameObject_) {
        if (auto health = gameObject_->GetComponent<PlayerHealthComponent>()) {
            health->GrantEvasionInvincibility(shiftInvincibilityDuration_);
        }

        // 重力加速の立ち上がりを伝えるシャープキックシェイク
        if (auto scene = gameObject_->GetScene()) {
            if (auto mainCam = scene->FindGameObject("MainCamera")) {
                if (auto shake = mainCam->GetComponent<Irufemi::CameraShakeComponent>()) {
                    shake->PlayShake(kShiftShakeIntensity, kShiftShakeFrames, kShiftShakeFrequency);
                }
            }
        }
    }

    // TODO: グラビティ・シフト専用の短尺SEアセット（se_gravity_shift.mp3 等、0.25s前後）を用意して接続する

    SetState(PlayerFlightState::GravityShift);
}

void RailShooterPlayerComponent::ClearShiftBodyPose() {
    if (!hasActiveShiftBodyPose_) {
        return;
    }
    hasActiveShiftBodyPose_ = false;
    currentSpine1Euler_ = {0.0f, 0.0f, 0.0f};
    currentSpine2Euler_ = {0.0f, 0.0f, 0.0f};
    currentNeckEuler_ = {0.0f, 0.0f, 0.0f};
    if (animatorComp_) {
        animatorComp_->ClearBoneRotationOffset("mixamorig:Spine1");
        animatorComp_->ClearBoneRotationOffset("mixamorig:Spine2");
        animatorComp_->ClearBoneRotationOffset("mixamorig:Neck");
    }
}

void RailShooterPlayerComponent::UpdateShiftBodyPose(float dt) {
    if (!animatorComp_ && gameObject_) {
        animatorComp_ = gameObject_->GetComponent<Irufemi::AnimatorComponent>();
    }
    if (!healthComp_ && gameObject_) {
        healthComp_ = gameObject_->GetComponent<PlayerHealthComponent>();
    }
    if (!animatorComp_) {
        return;
    }

    // 姿勢レイヤー優先度調停（Damage > Evasion > Locomotion）:
    // 被弾のけぞり中は体幹3関節の制御権を PlayerDamageVisualizerComponent へ譲り、競合によるガクつきを根絶する
    if (healthComp_ && healthComp_->IsDamageInvincible()) {
        hasActiveShiftBodyPose_ = false;
        currentSpine1Euler_ = {0.0f, 0.0f, 0.0f};
        currentSpine2Euler_ = {0.0f, 0.0f, 0.0f};
        currentNeckEuler_ = {0.0f, 0.0f, 0.0f};
        return;
    }

    const bool isShifting = (shiftTimer_ > 0.0f);
    const bool isBraking = (!isShifting && slideBrakeTimer_ > 0.0f);

    if (!isShifting && !isBraking && !hasActiveShiftBodyPose_) {
        return;
    }

    Irufemi::Vector3 targetSpine1 = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 targetSpine2 = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 targetNeck = {0.0f, 0.0f, 0.0f};

    if (isShifting) {
        // スライド滑走中：横倒しにならない範囲で進行方向へ軽く肩を入れ、自然なしなりを作る
        const float dirX = shiftDir_.x;
        const float dirY = shiftDir_.y;
        targetSpine1 = {kShiftSpine1BasePitch - dirY * kShiftSpine1PitchByDirY, dirX * kShiftSpine1YawByDirX,
                        -dirX * kShiftSpine1RollByDirX};
        targetSpine2 = {kShiftSpine2BasePitch - dirY * kShiftSpine2PitchByDirY, dirX * kShiftSpine2YawByDirX,
                        -dirX * kShiftSpine2RollByDirX};
        targetNeck = {kShiftNeckBasePitch + dirY * kShiftNeckPitchByDirY, -dirX * kShiftNeckYawByDirX,
                      dirX * kShiftNeckRollByDirX};
        hasActiveShiftBodyPose_ = true;
    } else if (isBraking) {
        // GRAVITY DAZE 風の制動余韻：慣性で滑りながらスッと胸を起こして通常滑空へ戻す
        const float brakeRatio = (slideBrakeDuration_ > kMinDenominatorEpsilon)
                                     ? std::clamp(slideBrakeTimer_ / slideBrakeDuration_, 0.0f, 1.0f)
                                     : 0.0f;
        const float dirX = shiftDir_.x;
        targetSpine1 = {kBrakeSpine1Pitch * brakeRatio, dirX * kBrakeSpine1Yaw * brakeRatio,
                        -dirX * kBrakeSpine1Roll * brakeRatio};
        targetSpine2 = {kBrakeSpine2Pitch * brakeRatio, dirX * kBrakeSpine2Yaw * brakeRatio,
                        -dirX * kBrakeSpine2Roll * brakeRatio};
        targetNeck = {kBrakeNeckPitch * brakeRatio, -dirX * kBrakeNeckYaw * brakeRatio, 0.0f};
        hasActiveShiftBodyPose_ = true;
    }

    const float lerpSpeed = isShifting ? kShiftBodyPoseLerpSpeed : kBrakeBodyPoseLerpSpeed;
    const float blend = 1.0f - std::exp(-lerpSpeed * dt);
    currentSpine1Euler_ = {std::lerp(currentSpine1Euler_.x, targetSpine1.x, blend),
                           std::lerp(currentSpine1Euler_.y, targetSpine1.y, blend),
                           std::lerp(currentSpine1Euler_.z, targetSpine1.z, blend)};
    currentSpine2Euler_ = {std::lerp(currentSpine2Euler_.x, targetSpine2.x, blend),
                           std::lerp(currentSpine2Euler_.y, targetSpine2.y, blend),
                           std::lerp(currentSpine2Euler_.z, targetSpine2.z, blend)};
    currentNeckEuler_ = {std::lerp(currentNeckEuler_.x, targetNeck.x, blend),
                         std::lerp(currentNeckEuler_.y, targetNeck.y, blend),
                         std::lerp(currentNeckEuler_.z, targetNeck.z, blend)};

    // 十分ゼロへ収束したらオフセットをクリア（被弾のけぞり等との不要な干渉を防止）
    const float residual = std::abs(currentSpine1Euler_.x) + std::abs(currentSpine1Euler_.y) +
                           std::abs(currentSpine1Euler_.z) + std::abs(currentSpine2Euler_.x) +
                           std::abs(currentSpine2Euler_.y) + std::abs(currentSpine2Euler_.z);
    if (!isShifting && !isBraking && residual < kBodyPoseResidualThreshold) {
        ClearShiftBodyPose();
        return;
    }

    animatorComp_->SetBoneRotationOffset("mixamorig:Spine1", Irufemi::Math::ToQuaternionFromEuler(currentSpine1Euler_));
    animatorComp_->SetBoneRotationOffset("mixamorig:Spine2", Irufemi::Math::ToQuaternionFromEuler(currentSpine2Euler_));
    animatorComp_->SetBoneRotationOffset("mixamorig:Neck", Irufemi::Math::ToQuaternionFromEuler(currentNeckEuler_));
}

void RailShooterPlayerComponent::UpdateStateTransitions(float inputLen, float currentSpeed) {
    if (currentState_ == PlayerFlightState::Dying || currentState_ == PlayerFlightState::WarpEntry) {
        return; // 死亡状態およびワープ進入中は固定
    }

    if (shiftTimer_ > 0.0f) {
        SetState(PlayerFlightState::GravityShift);
        return;
    }

    PlayerFlightState nextState = currentState_;

    // 入力および速度に基づくステートマシン遷移判定
    if (inputLen > kBoostInputThreshold && currentSpeed > maxSpeed_ * kBoostSpeedRatio) {
        nextState = PlayerFlightState::Boost;
    } else if (inputLen < kBrakeInputMax && currentSpeed > kBrakeSpeedMin) {
        nextState = PlayerFlightState::Brake;
    } else if (currentSpeed > kCruiseSpeedMin) {
        nextState = PlayerFlightState::Cruise;
    } else {
        nextState = PlayerFlightState::Idle;
    }

    if (nextState != currentState_) {
        SetState(nextState);
    }
}

void RailShooterPlayerComponent::Update() {
    // レール上のローカルXY回避移動・加減速慣性・バンク姿勢・飛行ステート遷移を一括更新する。
    // （レール前進そのものは親 PlayerCart の SplineFollowerComponent が担い、自機は相対平面内の操作に専念する）
    if (!gameObject_) {
        return;
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    // 1フレームの経過時間
    float deltaTime = engine->GetGameDeltaTime();
    if (deltaTime <= 0.0f) {
        return;
    }

    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    // 撃破状態（Dying）の場合は入力と通常姿勢制御をスキップ
    if (currentState_ == PlayerFlightState::Dying) {
        ClearShiftBodyPose();
        return;
    }

    // --- ワープ進入射出シーケンス（特異点突破・急制動滑り込み） ---
    if (currentState_ == PlayerFlightState::WarpEntry) {
        // StageIntroDirectorComponent が位置・姿勢・ラジアルブラー・SEを一元制御するため、
        // ここでの直接的なトランスフォーム上書きをスキップして競合を防止する。
        // StageIntroDirectorComponent 完了時に通常操縦ステート（Idle）へ移行される。
        return;
    }

    // --- キー入力による上下左右の回避運動 ---
    auto* input = engine->GetInputManager();
    if (!input) {
        return;
    }
    Irufemi::Vector3 moveDir = {0.0f, 0.0f, 0.0f};

    bool allowInput = inputEnabled_ && !AttractDemoManager::IsAttractModeActive();
    if (allowInput) {
        // WASD または 矢印キーで移動方向を入力 (長押し判定)
        if (input->IsKeyDown('W') || input->IsKeyDown(VK_UP)) {
            moveDir.y += 1.0f;
        }
        if (input->IsKeyDown('S') || input->IsKeyDown(VK_DOWN)) {
            moveDir.y -= 1.0f;
        }
        if (input->IsKeyDown('A') || input->IsKeyDown(VK_LEFT)) {
            moveDir.x -= 1.0f;
        }
        if (input->IsKeyDown('D') || input->IsKeyDown(VK_RIGHT)) {
            moveDir.x += 1.0f;
        }

        // ゲームパッド（左スティック）の入力
        float padX = input->GetLeftStickX();
        float padY = input->GetLeftStickY();
        if (std::abs(padX) > kAnalogStickDeadZone) {
            moveDir.x += padX;
        }
        if (std::abs(padY) > kAnalogStickDeadZone) {
            moveDir.y += padY;
        }
    }

    // 斜め移動したときに移動速度が速くならないように、ベクトルの長さを1に抑える
    float len = std::sqrt(moveDir.x * moveDir.x + moveDir.y * moveDir.y);
    if (len > 1.0f) {
        moveDir.x /= len;
        moveDir.y /= len;
        len = 1.0f;
    }

    if (len > kInputThreshold) {
        lastMoveDir_ = {moveDir.x / len, moveDir.y / len, 0.0f};
    }

    // --- グラビティ・シフト（重力位相スライド）のクールダウン・発動判定 ---
    if (shiftCooldownTimer_ > 0.0f) {
        shiftCooldownTimer_ = (std::max)(0.0f, shiftCooldownTimer_ - deltaTime);
    }

    if (allowInput && InputHelper::IsActionPressed(input, GameAction::GravityShift)) {
        if (shiftTimer_ <= 0.0f && shiftCooldownTimer_ <= 0.0f) {
            Irufemi::Vector3 dir =
                (len > kInputThreshold) ? Irufemi::Vector3{moveDir.x / len, moveDir.y / len, 0.0f} : lastMoveDir_;
            TriggerGravityShift(dir);
        } else if (shiftTimer_ <= 0.0f && shiftCooldownTimer_ > 0.0f) {
            // クールダウン中の入力拒否をHUD等へ通知
            auto listenersCopy = shiftRejectedListeners_;
            for (const auto& entry : listenersCopy) {
                if (entry.callback) {
                    entry.callback();
                }
            }
        }
    }

    // --- 慣性と速度の計算 ---
    if (shiftTimer_ > 0.0f) {
        // 1. グラビティ・シフト滑走フェーズ：鋭い初速で空間を切り裂き、終了時に低摩擦制動余韻へ接続
        shiftTimer_ = (std::max)(0.0f, shiftTimer_ - deltaTime);
        float duration = (std::max)(shiftDuration_, kMinDenominatorEpsilon);
        float progress = 1.0f - (shiftTimer_ / duration);
        float speedCurve = 1.0f - kShiftSpeedDecayCurve * progress * progress;
        float shiftSpeed = maxSpeed_ * shiftSpeedMultiplier_ * speedCurve;
        currentVelocity_.x = shiftDir_.x * shiftSpeed;
        currentVelocity_.y = shiftDir_.y * shiftSpeed;

        if (shiftTimer_ <= 0.0f) {
            slideBrakeTimer_ = slideBrakeDuration_;
        }
    } else if (slideBrakeTimer_ > 0.0f) {
        // 2. GRAVITY DAZE 風の低摩擦ドリフト制動余韻フェーズ：
        //    急停止せず慣性を残して「シュゥゥ…」と滑らかに減速（入力があれば弧を描いて切り返し可能）
        slideBrakeTimer_ = (std::max)(0.0f, slideBrakeTimer_ - deltaTime);
        float brakeDecay = std::exp(-slideBrakeFriction_ * deltaTime);
        currentVelocity_.x *= brakeDecay;
        currentVelocity_.y *= brakeDecay;

        if (len > kInputThreshold) {
            currentVelocity_.x += moveDir.x * acceleration_ * kBrakeSteerFactor * deltaTime;
            currentVelocity_.y += moveDir.y * acceleration_ * kBrakeSteerFactor * deltaTime;
        }
    } else if (len > kInputThreshold) {
        // 入力がある場合、加速度を足して加速
        currentVelocity_.x += moveDir.x * acceleration_ * deltaTime;
        currentVelocity_.y += moveDir.y * acceleration_ * deltaTime;

        // 最高速度でクリップ
        float vLen = std::sqrt(currentVelocity_.x * currentVelocity_.x + currentVelocity_.y * currentVelocity_.y);
        if (vLen > maxSpeed_) {
            currentVelocity_.x = (currentVelocity_.x / vLen) * maxSpeed_;
            currentVelocity_.y = (currentVelocity_.y / vLen) * maxSpeed_;
        }
    } else {
        // 入力がない場合、摩擦（減衰）で急制動（フレームレート完全非依存の指数減衰）
        float decay = std::exp(-friction_ * deltaTime);
        currentVelocity_.x *= decay;
        currentVelocity_.y *= decay;
    }

    // レール中心からのズレ幅（オフセット値）を更新
    currentOffset_.x += currentVelocity_.x * deltaTime;
    currentOffset_.y += currentVelocity_.y * deltaTime;

    // 指定した画面内の限界範囲（クランプ範囲）を超えないように制限し、壁へ押し付ける速度成分を投影消去
    currentOffset_.x = std::clamp(currentOffset_.x, moveLimitMin_.x, moveLimitMax_.x);
    currentOffset_.y = std::clamp(currentOffset_.y, moveLimitMin_.y, moveLimitMax_.y);
    if ((currentOffset_.x <= moveLimitMin_.x && currentVelocity_.x < 0.0f) ||
        (currentOffset_.x >= moveLimitMax_.x && currentVelocity_.x > 0.0f)) {
        currentVelocity_.x = 0.0f;
    }
    if ((currentOffset_.y <= moveLimitMin_.y && currentVelocity_.y < 0.0f) ||
        (currentOffset_.y >= moveLimitMax_.y && currentVelocity_.y > 0.0f)) {
        currentVelocity_.y = 0.0f;
    }

    // --- 現在の速度とスロットル開度の算出 ---
    float currentSpeed = currentVelocity_.Length();
    float throttle =
        (maxSpeed_ > kMinDenominatorEpsilon) ? std::clamp(currentSpeed / maxSpeed_, 0.0f, 1.0f) : 0.0f;

    // 1. ステート遷移の更新（Stateパターン）
    UpdateStateTransitions(len, currentSpeed);

    // 2. スロットル値のObserver通知（スラスターやカメラ用: イテレータ無効化防止のためコピーで反復）
    const auto throttleListeners = throttleChangeListeners_;
    for (const auto& entry : throttleListeners) {
        if (entry.callback) {
            entry.callback(throttle);
        }
    }

    // --- 3軸姿勢制御（Pitch / Yaw / Roll）の計算 ---
    const bool isShifting = (currentState_ == PlayerFlightState::GravityShift);
    const float speedNormBase = isShifting ? (maxSpeed_ * shiftSpeedMultiplier_) : maxSpeed_;
    const float normVx =
        (speedNormBase > kMinDenominatorEpsilon) ? std::clamp(currentVelocity_.x / speedNormBase, -1.0f, 1.0f) : 0.0f;
    const float normVy =
        (speedNormBase > kMinDenominatorEpsilon) ? std::clamp(currentVelocity_.y / speedNormBase, -1.0f, 1.0f) : 0.0f;

    // 1. ロール（左右移動時の動的バンク：人型が横倒しにならない約37度以内に制限）
    const float effectiveMaxRoll =
        isShifting ? (std::min)(maxRollAngle_ + shiftMaxRollBonus_, kMaxHumanoidShiftRoll) : maxRollAngle_;
    float targetRoll = -normVx * effectiveMaxRoll;
    // 2. ピッチ（上下移動入力によるノーズアップ/ノーズダウン: 上昇時に体を起こす）
    const float effectiveMaxPitch = isShifting ? (maxPitchAngle_ + kShiftMaxPitchBonus) : maxPitchAngle_;
    float targetPitch = baseFlightPitch_ - normVy * effectiveMaxPitch;

    // 3. ヨー（左右移動時のスリップ角・首振り）
    float targetYaw = normVx * maxYawAngle_;

    // フレームレート非依存のLerp補間
    float rollPitchLerpSpeed = kNormalRollPitchLerpSpeed;
    if (isShifting) {
        rollPitchLerpSpeed = kShiftRollPitchLerpSpeed;
    } else if (currentState_ == PlayerFlightState::Boost) {
        rollPitchLerpSpeed = kBoostRollPitchLerpSpeed;
    }
    float rollPitchLerpFactor = 1.0f - std::exp(-rollPitchLerpSpeed * deltaTime);
    float yawLerpFactor = 1.0f - std::exp(-kYawLerpSpeed * deltaTime);

    rollAngle_ = std::lerp(rollAngle_, targetRoll, rollPitchLerpFactor);
    pitchAngle_ = std::lerp(pitchAngle_, targetPitch, rollPitchLerpFactor);
    yawAngle_ = std::lerp(yawAngle_, targetYaw, yawLerpFactor);

    // --- 多軸ホバリング（リサージュ曲線による有機的な呼吸感） ---
    hoverTimer_ += deltaTime * hoverFrequency_;
    float hoverY = std::sin(hoverTimer_) * hoverAmplitude_;
    float hoverPitchWobble = std::sin(hoverTimer_ * kHoverPitchFreq) * kHoverPitchAmp;
    float hoverRollWobble = std::cos(hoverTimer_ * kHoverRollFreq) * kHoverRollAmp;

    // --- ローカル座標・3軸回転の適用 ---
    float currentZ = transform->GetPosition().z;
    transform->SetPosition({currentOffset_.x, currentOffset_.y + hoverY, currentZ});
    transform->SetRotation({pitchAngle_ + hoverPitchWobble, yawAngle_, rollAngle_ + hoverRollWobble});

    // --- 人型プロシージャル体幹ボーン制御（スライド前傾→ブレーキ起こし） ---
    UpdateShiftBodyPose(deltaTime);
}
