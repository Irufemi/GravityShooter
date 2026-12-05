#include "Player/PlayerThrusterVisualizerComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Effects/EffectManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Core/System/IrufemiEngine.h"
#include <algorithm>
#include <cmath>
#include <functional>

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
    isDynamicallySpawnedThruster_ = false;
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
}

void PlayerThrusterVisualizerComponent::OnDestroy() {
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

            // 3. 自機撃破・死亡時は GameObject 自体を即座にシーンから完全破棄（業界標準のライフサイクル保証）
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
    (void)oldState;
    isBoosting_ = (newState == PlayerFlightState::Boost);
    if (newState == PlayerFlightState::Dying) {
        // 撃破時は重力オーラを即座に完全停止
        SetThrusterActive(false);
    } else if (newState == PlayerFlightState::Boost) {
        targetScaleZ_ = maxScaleZ_ * 1.25f; // 高速移動時は重力航跡をやや伸長
    }
}

void PlayerThrusterVisualizerComponent::UpdateGravityAuraGlow(float dt) {
    if (!effectMaskComp_ && gameObject_) {
        effectMaskComp_ = gameObject_->GetComponent<Irufemi::EffectMaskComponent>();
    }
    if (!effectMaskComp_) {
        return;
    }

    // 被弾無敵点滅中は PlayerHealthComponent の警告赤点滅を優先し、競合を回避
    if (healthComp_ && healthComp_->IsInvincible()) {
        return;
    }

    if (!hasCachedBaseRimColor_) {
        baseRimColor_ = effectMaskComp_->GetCustomParams().color1;
        hasCachedBaseRimColor_ = true;
    }

    const float targetGlow = isBoosting_ ? 1.0f : (currentThrottle_ * 0.55f);
    const float lerpFactor = 1.0f - std::exp(-8.0f * dt);
    currentAuraGlowFactor_ = std::lerp(currentAuraGlowFactor_, targetGlow, lerpFactor);

    // 移動速度に連動して全身シアンリム発光の輝度を控えめに増減（1.0x 〜 1.35x）
    const float intensityMul = 1.0f + 0.35f * currentAuraGlowFactor_;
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

    if (!isThrusterActive_) {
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

    // フレームレート非依存の滑らかなスケール補間
    float lerpFactor = 1.0f - std::exp(-12.0f * dt);
    currentScaleZ_ = std::lerp(currentScaleZ_, targetScaleZ_, lerpFactor);

    if (auto thruster = thrusterObj_.lock()) {
        if (auto transform = thruster->GetComponent<Irufemi::TransformComponent>()) {
            // 全身ボリューム放出の自然な軌道トレイルを維持するためスケールは等倍固定
            transform->SetScale({1.0f, 1.0f, 1.0f});
        }
    }

    // 全身重力リム発光の控えめな強弱を更新（dt > 0 保証済み）
    UpdateGravityAuraGlow(dt);
}
