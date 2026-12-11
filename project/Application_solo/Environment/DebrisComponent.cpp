#include "Environment/DebrisComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Combat/IDamageable.h"
#include "Combat/IShieldHolder.h"
#include "Player/TargetableComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Effects/EffectManagerComponent.h"
#include "Core/Math/Random/Random.h"
#include "Core/Math/MathFunction.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/Renderer/PrimitiveRendererComponent.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Renderer/Object/3D/Primitive/Primitive3DObject.h"
#include <array>
#include <cmath>
#include <windows.h>
#include <iostream>
#include "Core/Utility/Log.h"
#include "Physics/CollisionManager.h"
#include "Audio/SoundHelper.h"

// 共通パラメータ（速度・ダメージ・オーラ色・軌道係数等）は個体ごとに重複保持せず、
// DebrisManagerComponent 側の一元設定を参照する（メモリ節約＆ImGuiからの一括調整対応）。
float DebrisComponent::GetPullSpeed() const {
    return manager_ ? manager_->GetDebrisPullSpeed() : 10.0f;
}
float DebrisComponent::GetThrowSpeed() const {
    return manager_ ? manager_->GetDebrisThrowSpeed() : 50.0f;
}
float DebrisComponent::GetOrbitSpeed() const {
    return manager_ ? manager_->GetDebrisOrbitSpeed() : 2.0f;
}
float DebrisComponent::GetBossDamage() const {
    return manager_ ? manager_->GetDebrisDamage() : 10.0f;
}
float DebrisComponent::GetEnemyDamage() const {
    return manager_ ? manager_->GetDebrisEnemyDamage() : 100.0f;
}
float DebrisComponent::GetCameraShakeIntensity() const {
    return manager_ ? manager_->GetCameraShakeIntensity() : 0.5f;
}
int DebrisComponent::GetCameraShakeDurationFrames() const {
    return manager_ ? manager_->GetCameraShakeDurationFrames() : 10;
}
Irufemi::Vector4 DebrisComponent::GetPlayerAuraColor() const {
    return manager_ ? manager_->GetPlayerAuraColor() : Irufemi::Vector4{0.0f, 0.8f, 1.0f, 0.4f};
}
Irufemi::Vector4 DebrisComponent::GetBossAuraColor() const {
    return manager_ ? manager_->GetBossAuraColor() : Irufemi::Vector4{0.8f, 0.0f, 0.6f, 0.4f};
}
float DebrisComponent::GetCatchDistanceSq() const {
    return manager_ ? manager_->GetCatchDistanceSq() : 2.0f;
}
float DebrisComponent::GetBossShieldRadius() const {
    return manager_ ? manager_->GetBossShieldRadius() : 8.0f;
}
float DebrisComponent::GetPullYOffset() const {
    return manager_ ? manager_->GetDebrisPullYOffset() : 2.0f;
}
float DebrisComponent::GetOrbitScaleMultiplier() const {
    return manager_ ? manager_->GetOrbitScaleMultiplier() : 0.45f;
}
float DebrisComponent::GetThrownScaleMultiplier() const {
    return manager_ ? manager_->GetThrownScaleMultiplier() : 1.05f;
}
float DebrisComponent::GetOrbitAuraScaleRatio() const {
    return manager_ ? manager_->GetOrbitAuraScaleRatio() : 0.58f;
}
float DebrisComponent::GetPullAuraScaleRatio() const {
    return manager_ ? manager_->GetPullAuraScaleRatio() : 0.62f;
}
float DebrisComponent::GetThrownAuraScaleRatio() const {
    return manager_ ? manager_->GetThrownAuraScaleRatio() : 0.72f;
}
float DebrisComponent::GetOrbitSideXScale() const {
    return manager_ ? manager_->GetOrbitSideXScale() : 1.08f;
}
float DebrisComponent::GetOrbitFrontZScale() const {
    return manager_ ? manager_->GetOrbitFrontZScale() : 0.85f;
}
float DebrisComponent::GetOrbitBackZScale() const {
    return manager_ ? manager_->GetOrbitBackZScale() : 0.55f;
}

void DebrisComponent::CaptureBaseScaleIfNeeded() {
    if (hasBaseScale_) {
        return;
    }
    if (auto transform = GetTransform()) {
        Irufemi::Vector3 s = transform->GetScale();
        if (std::abs(s.x) > 0.001f && std::abs(s.y) > 0.001f && std::abs(s.z) > 0.001f) {
            baseScale_ = s;
        } else if (manager_) {
            baseScale_ = manager_->GetDebrisBaseScale();
        }
        hasBaseScale_ = true;
    }
}

void DebrisComponent::ApplyScaleMultiplier(float multiplier) {
    CaptureBaseScaleIfNeeded();
    currentScaleMultiplier_ = multiplier;
    if (auto transform = GetTransform()) {
        transform->SetScale({baseScale_.x * multiplier, baseScale_.y * multiplier, baseScale_.z * multiplier});
    }
}

void DebrisComponent::OnRegisterProperties() {
    RegisterProperty("Hit Effect Key", &hitEffectKey_);
    RegisterProperty("Explosion Model Path", &explosionModelPath_);
}

void DebrisComponent::Initialize() {
    // 必要なコンポーネントのキャッシュや初期化のみ行う
}

void DebrisComponent::OnEnable() {
    // プールから貸し出されて有効化された際の初期設定（状態リセット＋ロックオン条件の登録）
    state_ = DebrisState::Idle;
    targetObject_.reset();
    idleTimeY_ = Irufemi::Random::GeneratorFloat(0.0f, 100.0f); // ランダムな位相で開始

    // BossOrbiting（ボスシールド）状態のときのみ自機ロックオン対象になるよう述語を登録
    if (gameObject_) {
        if (auto targetable = gameObject_->GetComponent<TargetableComponent>()) {
            targetable->SetTargetType(TargetType::BossShield);
            targetable->SetTargetablePredicate([this]() { return state_ == DebrisState::BossOrbiting; });
        }
    }

    if (auto transform = GetTransform()) {
        baseIdleY_ = transform->GetPosition().y;
    }
}

void DebrisComponent::OnDisable() {
    // 非アクティブ化（プール返却など）時に Manager の状態別更新リストから確実に除外する
    if (manager_) {
        manager_->UnregisterDebris(this, state_);
    }
}

void DebrisComponent::OnDestroy() {
    // 破棄時にダングリングポインタが残らないよう Manager の状態別リストから除外する
    if (manager_) {
        manager_->UnregisterDebris(this, state_);
    }
}

void DebrisComponent::DestroyAsShield() {
    // ボスシールドとして破壊された際の解除処理:
    // ボス側のシールド配列から自身を外したうえで、プール返却＋仮想データ削除を遅延キューへ積む。
    if (state_ != DebrisState::BossOrbiting) {
        return;
    }

    // シールド保持アクター（ボス／シールド持ち敵）からシールドを解除する
    if (auto holderTarget = targetObject_.lock()) {
        if (auto shieldHolder = holderTarget->GetComponentByInterface<IShieldHolder>()) {
            if (gameObject_) {
                shieldHolder->RemoveShield(gameObject_->shared_from_this());
            }
        }
    }

    // シールドを消滅させる
    if (manager_ && gameObject_) {
        manager_->MarkForRelease(gameObject_->shared_from_this());
        if (virtualId_ >= 0) {
            manager_->MarkForDestroy(virtualId_, variationIndex_);
        }
    } else if (gameObject_) {
        gameObject_->SetIsActive(false);
    }
}

void DebrisComponent::OnCollisionEnter(Irufemi::GameObject* otherObj) {
    // 投擲中（Thrown）の衝突判定のみ処理する。
    // 自機・発射元を除外し、ConsumeHitAuthority() で同一フレーム内の多重ヒットを防ぎながら
    // シールド破壊／敵・ボスダメージ／地形衝突を振り分けて破砕・プール返却を行う。
    if (state_ != DebrisState::Thrown) {
        return;
    }
    if (!otherObj) {
        return;
    }

    // 1. オーナー（発射元自機）との相互除外 (Unreal Engine の IgnoreActor / Instigator パターン)
    if (auto owner = ownerObject_.lock()) {
        if (otherObj == owner.get()) {
            return;
        }
    }

    // 2. 自機レイヤー（Player）に属するオブジェクト（自機パーツ・コライダー）との衝突も完全に除外
    if (auto engine = GetEngine()) {
        if (auto cm = engine->GetCollisionManager()) {
            if (auto otherCol = otherObj->GetComponent<Irufemi::ColliderComponent>()) {
                uint32_t playerMask = cm->GetLayerMask("Player");
                if ((otherCol->GetLayer() & playerMask) != 0) {
                    return;
                }
            }
        }
    }

    bool hit = false;
    bool isEnvironmentHit = false;
    if (auto debrisComp = otherObj->GetComponent<DebrisComponent>()) {
        if (debrisComp->GetState() == DebrisState::BossOrbiting) {
            // 有効な衝突対象であることが確定した瞬間のみ、原子的（Atomic）に権限を消費
            if (!ConsumeHitAuthority()) {
                return;
            }
            debrisComp->DestroyAsShield();
            hit = true;
        }
    } else if (auto damageable = otherObj->GetComponentByInterface<IDamageable>()) {
        // 有効なダメージ対象であることが確定した瞬間のみ権限を消費
        if (!ConsumeHitAuthority()) {
            return;
        }
        using DamageGetter = float (DebrisComponent::*)() const;
        static const std::unordered_map<DamageableType, DamageGetter> kDamageGetters = {
            {DamageableType::Boss, &DebrisComponent::GetBossDamage},
            {DamageableType::Enemy, &DebrisComponent::GetEnemyDamage},
        };
        float damage = 1.0f;
        if (auto it = kDamageGetters.find(damageable->GetDamageableType()); it != kDamageGetters.end()) {
            damage = (this->*(it->second))();
        }
        damageable->TakeDamage(damage);
        hit = true;
    } else if (auto collider = otherObj ? otherObj->GetComponent<Irufemi::ColliderComponent>() : nullptr) {
        auto cm = GetEngine() ? GetEngine()->GetCollisionManager() : nullptr;
        // 建造物（Environmentレイヤー）との衝突検知
        // 衝突した場合は破砕エフェクトを再生し、プールへ返却（回収）する
        if (cm) {
            uint32_t envMask = cm->GetLayerMask("Environment");
            if ((collider->GetLayer() & envMask) != 0) {
                if (!ConsumeHitAuthority()) {
                    return;
                }
                hit = true;
                isEnvironmentHit = true;
            }
        }
    }

    if (hit) {
        // 敵・シールド直撃時はヒットストップ＋強シェイク＋破砕SE、壁衝突時はヒットストップ無し＋微小シェイクに分離
        if (isEnvironmentHit) {
            SoundHelper::Play(GameSE::DebrisShatter, 0.45f, 0.85f);
            if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
                if (auto mainCam = scene->FindGameObject("MainCamera")) {
                    if (auto shake = mainCam->GetComponent<Irufemi::CameraShakeComponent>()) {
                        shake->PlayShakeSeconds(0.12f, 0.08f, 14.0f);
                    }
                }
            }
        } else {
            SoundHelper::Play(GameSE::DebrisShatter, 0.85f, 1.0f);
            if (auto engine = GetEngine()) {
                engine->TriggerHitStop(0.04f);

                // 【Juice】衝突のインパクトを演出するカメラシェイク
                if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
                    if (auto mainCam = scene->FindGameObject("MainCamera")) {
                        if (auto shake = mainCam->GetComponent<Irufemi::CameraShakeComponent>()) {
                            shake->PlayShake(GetCameraShakeIntensity(), GetCameraShakeDurationFrames());
                        }
                    }
                }
            }
        }

        if (auto t = GetTransform()) {
            PlayBreakEffect(t->GetWorldPosition());
        }
        if (manager_) {
            manager_->MarkForRelease(gameObject_->shared_from_this());
            if (virtualId_ >= 0) {
                manager_->MarkForDestroy(virtualId_, variationIndex_);
            }
        } else {
            gameObject_->SetIsActive(false);
        }
    }
}

void DebrisComponent::UpdateAuraVisuals() {
    // 現在の DebrisState に応じて、本体の発光アウトライン（EffectMask）と
    // 子オブジェクト DebrisAura（エネルギー被膜球）の色・透明度・スケールをデータテーブルから一括適用する。
    if (!gameObject_) {
        return;
    }

    enum class AuraScaleSource { Fixed, Pull, Orbit, Thrown };
    struct DebrisAuraVisualPreset {
        bool enableOutline;
        int outlineEffectType;
        Irufemi::Vector4 outlineColor;
        float outlineParam1;
        bool enableAuraSphere;
        bool useBossBaseColor;
        Irufemi::Vector3 colorScale;
        Irufemi::Vector3 colorMin;
        float fixedAlpha; ///< > 0 なら固定アルファ、<= 0 なら (std::max)(base.w, -fixedAlpha)
        AuraScaleSource scaleSource;
        float fixedScaleMult;
    };

    static constexpr int kGlowingOutlineEffectType =
        static_cast<int>(PostProcessMode::BandeDessineeOutline);
    // DebrisState の定義順 (Idle, Pulled, Orbiting, BossOrbiting, Thrown) に対応したデータテーブル
    static constexpr std::array<DebrisAuraVisualPreset, 5> kVisualPresets = {{
        // Idle: 未回収（個別スロットを解放し、バッチ既定の無機質な岩石＋黒インク線へ戻す）
        {false,
         0,
         {0.0f, 0.0f, 0.0f, 0.0f},
         0.0f,
         false,
         false,
         {1.0f, 1.0f, 1.0f},
         {0.0f, 0.0f, 0.0f},
         0.0f,
         AuraScaleSource::Fixed,
         1.0f},
        // Pulled: 自機支配下（引き寄せ中・タイトなシアンエネルギー被膜で圧縮感を演出）
        {true,
         kGlowingOutlineEffectType,
         {0.20f, 1.45f, 1.75f, 1.0f},
         2.2f,
         true,
         false,
         {1.0f, 1.25f, 1.30f},
         {0.15f, 1.00f, 1.25f},
         0.34f,
         AuraScaleSource::Pull,
         1.0f},
        // Orbiting: 自機支配下（周回中・10個保持でも照準を遮らない繊細でタイトな被膜）
        {true,
         kGlowingOutlineEffectType,
         {0.20f, 1.45f, 1.75f, 1.0f},
         2.2f,
         true,
         false,
         {1.0f, 1.15f, 1.20f},
         {0.12f, 0.90f, 1.15f},
         0.28f,
         AuraScaleSource::Orbit,
         1.0f},
        // BossOrbiting: 敵・ボスシールド（高輝度マゼンタ発光アウトライン＋鮮明なマゼンタ被膜）
        {true,
         kGlowingOutlineEffectType,
         {1.80f, 0.22f, 1.35f, 1.0f},
         2.6f,
         true,
         true,
         {1.55f, 1.0f, 1.65f},
         {1.25f, 0.20f, 1.00f},
         -0.65f,
         AuraScaleSource::Fixed,
         1.18f},
        // Thrown: 自機支配下（投擲解放中・エネルギー解放に合わせ少し強めの発光被膜）
        {true,
         kGlowingOutlineEffectType,
         {0.20f, 1.45f, 1.75f, 1.0f},
         2.2f,
         true,
         false,
         {1.0f, 1.35f, 1.40f},
         {0.18f, 1.10f, 1.35f},
         0.42f,
         AuraScaleSource::Thrown,
         1.0f},
    }};

    const size_t stateIdx = static_cast<size_t>(state_);
    const auto& preset = (stateIdx < kVisualPresets.size()) ? kVisualPresets[stateIdx] : kVisualPresets[0];

    // 1. 本体のアウトライン（EffectMaskComponent / Per-Instance Override）を状態テーブルに連動
    if (auto maskComp = gameObject_->GetComponent<Irufemi::EffectMaskComponent>()) {
        if (preset.enableOutline) {
            maskComp->SetCustomEffectType(preset.outlineEffectType);
            maskComp->SetEnableEffectMask(true);
            auto params = maskComp->GetCustomParams();
            params.color1 = preset.outlineColor;
            params.param1 = preset.outlineParam1;
            maskComp->SetCustomParams(params);
        } else {
            maskComp->SetEnableEffectMask(false);
        }
    }

    // 2. 子オブジェクト DebrisAura（エネルギー被膜球）の色・輝度・スケールを状態テーブルから適用
    for (auto& child : gameObject_->GetChildren()) {
        if (child && child->GetName() == "DebrisAura") {
            const bool isActive = preset.enableAuraSphere;
            Irufemi::Vector4 auraColor = {0.6f, 0.2f, 1.0f, 0.4f};
            float auraScaleMult = preset.fixedScaleMult;

            if (isActive) {
                const Irufemi::Vector4 base = preset.useBossBaseColor ? GetBossAuraColor() : GetPlayerAuraColor();
                const float alpha =
                    (preset.fixedAlpha > 0.0f) ? preset.fixedAlpha : (std::max)(base.w, -preset.fixedAlpha);
                auraColor = {
                    (std::max)(base.x * preset.colorScale.x, preset.colorMin.x),
                    (std::max)(base.y * preset.colorScale.y, preset.colorMin.y),
                    (std::max)(base.z * preset.colorScale.z, preset.colorMin.z),
                    alpha,
                };
                if (preset.scaleSource == AuraScaleSource::Pull) {
                    auraScaleMult = GetPullAuraScaleRatio();
                } else if (preset.scaleSource == AuraScaleSource::Orbit) {
                    auraScaleMult = GetOrbitAuraScaleRatio();
                } else if (preset.scaleSource == AuraScaleSource::Thrown) {
                    auraScaleMult = GetThrownAuraScaleRatio();
                }
            }

            child->SetIsActive(isActive);

            if (isActive && manager_) {
                if (auto auraTransform = child->GetTransform()) {
                    const auto& baseScale = manager_->GetAuraScale();
                    auraTransform->SetScale(
                        {baseScale.x * auraScaleMult, baseScale.y * auraScaleMult, baseScale.z * auraScaleMult});
                }
            }

            if (auto auraModel = child->GetComponent<Irufemi::PrimitiveRendererComponent>()) {
                if (auto primitive = dynamic_cast<Irufemi::Primitive3DObject*>(auraModel->GetRenderable())) {
                    primitive->SetColor(auraColor);
                }
            }
        }
    }
}

void DebrisComponent::ResetForPool() {
    // プール返却・再利用時の完全初期化処理:
    // 状態別リストからの登録解除、スケール復元、各種タイマー・参照のリセット、
    // 投擲トレイル破棄、コリジョンマスク無効化（mask = 0）を一括で行う。
    if (manager_) {
        manager_->UnregisterDebris(this, state_);
    }

    // VirtualEntityManagerComponent::Demote() が現在のTransformスケールを仮想インスタンスへ書き戻すため、
    // プール返却時に必ず元のフィールド配置スケールへ厳密復元し、Idle瓦礫の縮小汚染を防止する
    if (hasBaseScale_) {
        if (auto transform = GetTransform()) {
            transform->SetScale(baseScale_);
        }
    }
    hasBaseScale_ = false;
    currentScaleMultiplier_ = 1.0f;
    orbitBounceTimer_ = 0.0f;
    isOrbitBounceActive_ = false;
    thrownScaleTimer_ = 0.0f;
    thrownStartScaleMultiplier_ = GetOrbitScaleMultiplier();
    hasHaloSlot_ = false;
    orbitSlotPhaseOffset_ = 0.0f;
    orbitTier_ = 0;
    hasTargetOrbitAngle_ = false;
    hasOrbitAnchor_ = false;

    state_ = DebrisState::Idle;
    targetObject_.reset();
    ownerObject_.reset();
    orbitAngle_ = 0.0f;
    currentOrbitRadius_ = orbitRadius_;
    bossOrbitRadiusOverride_ = -1.0f;
    pullTimer_ = 0.0f;
    hasLastTargetPos_ = false;
    throwDirection_ = {0.0f, 0.0f, 0.0f};
    throwOrigin_ = {0.0f, 0.0f, 0.0f};

    ResetHitAuthority();
    UpdateAuraVisuals();

    if (auto trail = trailObj_.lock()) {
        trail->Destroy();
        trailObj_.reset();
    }

    if (auto collider = gameObject_ ? gameObject_->GetComponent<Irufemi::ColliderComponent>() : nullptr) {
        auto* cm = GetEngine() ? GetEngine()->GetCollisionManager() : nullptr;
        if (cm) {
            uint32_t neutralLayer = cm->GetLayerMask("Debris_Neutral");
            collider->SetLayer(neutralLayer);
            collider->SetMask(0);
        }
    }
}

void DebrisComponent::SetState(DebrisState newState, bool forceVisualUpdate) {
    // ガレキの5状態FSM（Idle / Pulled / Orbiting / BossOrbiting / Thrown）の状態遷移中枢:
    // 1. Manager の状態別更新リストを旧状態 -> 新状態へ移籍
    // 2. オーラ・アウトライン演出を新状態へ切替
    // 3. コンポーネント付け外しを行わず、コリジョンレイヤー＆マスク切替のみで当たり判定を制御
    // 4. 状態固有パラメータの初期化および投擲トレイルの着脱
    if (state_ == newState && !forceVisualUpdate) {
        return;
    }
    if (manager_) {
        manager_->UnregisterDebris(this, state_);
    }
    state_ = newState;
    if (newState != DebrisState::BossOrbiting) {
        bossOrbitRadiusOverride_ = -1.0f;
    }
    if (manager_) {
        manager_->RegisterDebris(this, state_);
    }

    UpdateAuraVisuals();

    if (auto collider = gameObject_ ? gameObject_->GetComponent<Irufemi::ColliderComponent>() : nullptr) {
        auto* cm = GetEngine() ? GetEngine()->GetCollisionManager() : nullptr;
        if (cm) {
            uint32_t neutralLayer = cm->GetLayerMask("Debris_Neutral");
            uint32_t playerLayer = cm->GetLayerMask("Debris_Player");
            uint32_t enemyLayer = cm->GetLayerMask("Debris_Enemy");

            uint32_t maskEnemy = cm->GetLayerMask("Enemy");
            uint32_t maskPlayer = cm->GetLayerMask("Player");
            uint32_t maskEnvironment = cm->GetLayerMask("Environment");

            struct StateCollisionConfig {
                uint32_t layer;
                uint32_t mask;
                bool resetAuthority;
            };

            // 状態連動コリジョン設定テーブル:
            // Idle/Pulled は mask=0 で衝突無効、Thrown 時のみ敵・地形・ボスシールドへ当たり判定を有効化する。
            const std::unordered_map<DebrisState, StateCollisionConfig> kStateConfigs = {
                {DebrisState::Idle, {neutralLayer, 0, false}},
                {DebrisState::Pulled, {neutralLayer, 0, false}},
                {DebrisState::Orbiting, {playerLayer, maskEnemy, false}},
                {DebrisState::Thrown, {playerLayer, maskEnemy | maskEnvironment | enemyLayer, true}},
                {DebrisState::BossOrbiting, {enemyLayer, maskPlayer | playerLayer, false}},
            };

            if (auto it = kStateConfigs.find(state_); it != kStateConfigs.end()) {
                collider->SetLayer(it->second.layer);
                collider->SetMask(it->second.mask);
                if (it->second.resetAuthority) {
                    ResetHitAuthority(); // 投擲開始時に判定権限（Arming）を確実にリセット
                }
            }
        }
    }

    if (state_ == DebrisState::Pulled) {
        CaptureBaseScaleIfNeeded();
        ApplyScaleMultiplier(1.0f);
        pullTimer_ = 0.0f;
        hasPullStartOffset_ = false;
        hasLastTargetPos_ = false;
        isOrbitBounceActive_ = false;
        hasHaloSlot_ = false;
        hasTargetOrbitAngle_ = false;
        hasOrbitAnchor_ = false;
    } else if (state_ == DebrisState::Orbiting) {
        CaptureBaseScaleIfNeeded();
        orbitBounceTimer_ = 0.0f;
        isOrbitBounceActive_ = true;
        ApplyScaleMultiplier(GetOrbitScaleMultiplier());
    } else if (state_ == DebrisState::Idle) {
        if (hasBaseScale_) {
            ApplyScaleMultiplier(1.0f);
        }
        isOrbitBounceActive_ = false;
    }

    if (state_ == DebrisState::BossOrbiting) {
        if (hasBaseScale_) {
            ApplyScaleMultiplier(1.0f);
        }
        isOrbitBounceActive_ = false;
        bossOrbitAngleX_ = Irufemi::Random::GeneratorFloat(0.0f, Irufemi::Math::PI * 2.0f);
        bossOrbitAngleY_ = Irufemi::Random::GeneratorFloat(0.0f, Irufemi::Math::PI * 2.0f);
        bossOrbitAngleZ_ = Irufemi::Random::GeneratorFloat(0.0f, Irufemi::Math::PI * 2.0f);
        bossOrbitSpeedX_ = Irufemi::Random::GeneratorFloat(-1.2f, 1.2f);
        bossOrbitSpeedY_ = Irufemi::Random::GeneratorFloat(-3.0f, 3.0f);
        bossOrbitSpeedZ_ = Irufemi::Random::GeneratorFloat(-1.2f, 1.2f);
        bossOrbitRadiusOffset_ = Irufemi::Random::GeneratorFloat(-1.0f, 1.0f);
    }

    if (state_ == DebrisState::Thrown && gameObject_) {
        CaptureBaseScaleIfNeeded();
        isOrbitBounceActive_ = false;
        thrownScaleTimer_ = 0.0f;
        thrownStartScaleMultiplier_ = currentScaleMultiplier_;
        if (auto transform = GetTransform()) {
            throwOrigin_ = transform->GetWorldPosition();
        }
        // 投擲時にトレイルエフェクトを動的結合 (Niagara SpawnAttached方式)
        if (trailObj_.expired()) {
            if (auto fxMgr = EffectManagerComponent::GetInstance()) {
                auto trail = fxMgr->PlayAttachedEffect("DebrisTrail", gameObject_->shared_from_this());
                if (trail) {
                    trailObj_ = trail;
                }
            }
        }
    } else {
        if (auto trail = trailObj_.lock()) {
            trail->Destroy();
            trailObj_.reset();
        }
    }
}

std::shared_ptr<Irufemi::Component> DebrisComponent::Clone() {
    auto clone = std::make_shared<DebrisComponent>();
    clone->CopyPropertiesFrom(this);
    clone->state_ = this->state_;
    clone->virtualId_ = this->virtualId_;
    clone->variationIndex_ = this->variationIndex_;
    clone->manager_ = this->manager_;
    clone->targetObject_ = this->targetObject_;
    clone->ownerObject_ = this->ownerObject_;
    return clone;
}

Irufemi::Vector3 DebrisComponent::ComputeHaloWorldOffset(const Irufemi::TransformComponent* targetTransform,
                                                         float angle, float radius, int tier, float bobPhase) const {
    if (!targetTransform) {
        return {0.0f, 0.0f, 0.0f};
    }

    // 自機のロール・ピッチ（バンキング傾き）による振れを遮断し、水平面（Up = {0, 1, 0}）を安定キープ
    Irufemi::Vector3 rawFwd = targetTransform->GetWorldForward();
    Irufemi::Vector3 forward = {rawFwd.x, 0.0f, rawFwd.z};
    float len = std::sqrt(forward.x * forward.x + forward.z * forward.z);
    forward =
        (len > 0.001f) ? Irufemi::Vector3{forward.x / len, 0.0f, forward.z / len} : Irufemi::Vector3{0.0f, 0.0f, 1.0f};
    Irufemi::Vector3 right = {forward.z, 0.0f, -forward.x};
    Irufemi::Vector3 up = {0.0f, 1.0f, 0.0f};

    // GRAVITY DAZE 風 2段 Halo リング ＋ カメラ背面(-Z)扁平圧縮によるアクションコリドー保護
    const float sideX = GetOrbitSideXScale();
    const float rawX = std::cos(angle) * radius;
    const float rawZ = std::sin(angle) * radius;
    const float zScale = (rawZ < 0.0f) ? GetOrbitBackZScale() : GetOrbitFrontZScale();
    const float baseY = (tier == 0) ? 0.85f : 1.35f;
    const float bobY = std::sin(bobPhase) * 0.16f;

    const Irufemi::Vector3 localOffset = {rawX * sideX, baseY + bobY, rawZ * zScale};
    return right * localOffset.x + up * localOffset.y + forward * localOffset.z;
}

bool DebrisComponent::UpdatePullMovement(const Irufemi::TransformComponent* targetTransform, float sharedOrbitPhase,
                                         float pullSpeed, float catchDistSq, float deltaTime) {
    (void)pullSpeed;
    (void)catchDistSq;
    auto transform = GetTransform();
    if (!transform || !targetTransform) {
        return false;
    }

    const Irufemi::Vector3 targetPos = targetTransform->GetWorldPosition();

    // 初回フレームで自機基準の相対開始位置とカーブ方向を確定（自機の前進移動量に完全追従）
    if (!hasPullStartOffset_) {
        pullStartOffset_ = transform->GetWorldPosition() - targetPos;
        pullTimer_ = 0.0f;
        pullArcSign_ = (Irufemi::Random::GeneratorFloat(-1.0f, 1.0f) >= 0.0f) ? 1.0f : -1.0f;
        hasPullStartOffset_ = true;
    }

    pullTimer_ += deltaTime;
    idleTimeY_ += deltaTime * 2.2f;

    constexpr float kChargeDuration = 0.06f; // ① 初動「ため・重力捕捉」
    constexpr float kTravelDuration = 0.24f; // ② 急加速カーブ吸引
    constexpr float kTotalDuration = kChargeDuration + kTravelDuration;

    const float startDist = Irufemi::Math::Length(pullStartOffset_);
    const float slotAngle = sharedOrbitPhase + orbitSlotPhaseOffset_;
    const Irufemi::Vector3 endOffset =
        ComputeHaloWorldOffset(targetTransform, slotAngle, orbitRadius_, orbitTier_, idleTimeY_);

    Irufemi::Vector3 currentOffset = pullStartOffset_;

    if (pullTimer_ < kChargeDuration) {
        // ① 初動の「ため」: 重い質量が慣性に逆らって一瞬グッと浮き上がる（元サイズ1.0x維持で重量感を演出）
        float u = pullTimer_ / kChargeDuration;
        float liftY = std::sin(u * Irufemi::Math::PI * 0.5f) * 0.65f;
        float pushOut = 1.0f + 0.035f * std::sin(u * Irufemi::Math::PI);
        currentOffset = {
            pullStartOffset_.x * pushOut,
            pullStartOffset_.y * pushOut + liftY,
            pullStartOffset_.z * pushOut,
        };
        ApplyScaleMultiplier(1.0f);
    } else {
        // ② 予約された2段Haloスロット座標へ直接カーブ吸引（着地時の位置・高さ段差ゼロ）
        float t = std::clamp((pullTimer_ - kChargeDuration) / kTravelDuration, 0.0f, 1.0f);
        float accel = t * t * (0.4f + 0.6f * t); // EaseInQuad と EaseInCubic の中間カーブ
        float scaleSmooth = t * t * (3.0f - 2.0f * t);
        ApplyScaleMultiplier(std::lerp(1.0f, GetOrbitScaleMultiplier(), scaleSmooth));

        Irufemi::Vector3 startWithLift = {pullStartOffset_.x, pullStartOffset_.y + 0.65f, pullStartOffset_.z};
        currentOffset = {
            std::lerp(startWithLift.x, endOffset.x, accel),
            std::lerp(startWithLift.y, endOffset.y, accel),
            std::lerp(startWithLift.z, endOffset.z, accel),
        };

        // 重力流に沿う緩やかな横・上アーク膨らみ（t=1.0 で厳密に0へ収束）
        float arc = std::sin(t * Irufemi::Math::PI);
        float horizLen = std::hypot(pullStartOffset_.x - endOffset.x, pullStartOffset_.z - endOffset.z);
        if (horizLen > 0.001f) {
            float dx = (pullStartOffset_.x - endOffset.x) / horizLen;
            float dz = (pullStartOffset_.z - endOffset.z) / horizLen;
            float perpX = -dz;
            float perpZ = dx;
            float sideArc = (std::min)(startDist * 0.14f, 3.0f) * arc * pullArcSign_;
            currentOffset.x += perpX * sideArc;
            currentOffset.z += perpZ * sideArc;
        }
        currentOffset.y += (std::min)(startDist * 0.07f, 1.5f) * arc;
    }

    transform->SetWorldPosition(targetPos + currentOffset);

    // 捕縛中の重量感ある回転加速
    Irufemi::Vector3 rot = transform->GetRotation();
    rot.x += deltaTime * 3.2f;
    rot.y += deltaTime * 4.5f;
    transform->SetRotation(rot);

    // ③ 捕縛完了（スロット位置へ100%厳密に着地）
    if (pullTimer_ >= kTotalDuration) {
        orbitAngle_ = slotAngle;
        currentOrbitRadius_ = orbitRadius_;
        pullTimer_ = 0.0f;
        hasPullStartOffset_ = false;
        hasLastTargetPos_ = false;
        return true;
    }

    return false;
}

void DebrisComponent::InitializeOrbitTransition(const Irufemi::TransformComponent* targetTransform) {
    auto transform = GetTransform();
    if (!transform || !targetTransform) {
        return;
    }

    // 無重力慣性アンカーを自機現在位置で初期化し、引き寄せ完了フレームから一切の段差なく周回へ接続
    orbitAnchorPos_ = targetTransform->GetWorldPosition();
    hasOrbitAnchor_ = true;

    if (hasHaloSlot_) {
        currentOrbitRadius_ = orbitRadius_;
        return;
    }

    // Haloスロット未予約の例外経路向けフォールバック逆算
    Irufemi::Vector3 rawFwd = targetTransform->GetWorldForward();
    Irufemi::Vector3 forward = {rawFwd.x, 0.0f, rawFwd.z};
    float len = std::sqrt(forward.x * forward.x + forward.z * forward.z);
    forward =
        (len > 0.001f) ? Irufemi::Vector3{forward.x / len, 0.0f, forward.z / len} : Irufemi::Vector3{0.0f, 0.0f, 1.0f};
    Irufemi::Vector3 right = {forward.z, 0.0f, -forward.x};

    Irufemi::Vector3 diff = transform->GetWorldPosition() - targetTransform->GetWorldPosition();
    float localX = Irufemi::Math::Dot(diff, right);
    float localZ = Irufemi::Math::Dot(diff, forward);

    const float sideX = (std::max)(GetOrbitSideXScale(), 0.1f);
    const float zScale =
        (localZ < 0.0f) ? (std::max)(GetOrbitBackZScale(), 0.1f) : (std::max)(GetOrbitFrontZScale(), 0.1f);
    const float normX = localX / sideX;
    const float normZ = localZ / zScale;

    if (std::abs(normX) > 0.001f || std::abs(normZ) > 0.001f) {
        orbitAngle_ = std::atan2(normZ, normX);
        float currentDist = std::sqrt(normX * normX + normZ * normZ);
        currentOrbitRadius_ = (std::max)(currentDist, 0.5f);
    } else {
        currentOrbitRadius_ = orbitRadius_;
    }
}

void DebrisComponent::UpdatePlayerOrbit(const Irufemi::TransformComponent* targetTransform,
                                        const Irufemi::Vector3& cartDelta, float orbitSpeed, float deltaTime) {
    auto transform = GetTransform();
    if (!transform || !targetTransform) {
        return;
    }

    // 1. 公転角度更新 ＋ 投擲・増減時の滑らかな等間隔リング再整列（最短角補間）
    orbitAngle_ += orbitSpeed * deltaTime;
    if (hasTargetOrbitAngle_) {
        constexpr float kTwoPi = Irufemi::Math::PI * 2.0f;
        float angleDiff = std::fmod(targetOrbitAngle_ - orbitAngle_ + Irufemi::Math::PI, kTwoPi);
        if (angleDiff < 0.0f) {
            angleDiff += kTwoPi;
        }
        angleDiff -= Irufemi::Math::PI;
        float alignBlend = 1.0f - std::exp(-5.0f * deltaTime);
        orbitAngle_ += angleDiff * alignBlend;
    }

    // 2. 無重力ボビング位相 ＆ 半径スムージング
    idleTimeY_ += deltaTime * 2.2f;
    float radiusBlend = 1.0f - std::exp(-8.0f * deltaTime);
    currentOrbitRadius_ = std::lerp(currentOrbitRadius_, orbitRadius_, radiusBlend);

    // 3. GRAVITY DAZE 風 無重力慣性ラグ追従：
    //    高速レール前進分（cartDelta）は即時同期して後方置き去りを防ぎつつ、
    //    自機の左右上下の飛行移動にはわずかな慣性遅れ（Spring Lag）を伴ってフワリと追従させる
    const Irufemi::Vector3 targetPos = targetTransform->GetWorldPosition();
    if (!hasOrbitAnchor_) {
        orbitAnchorPos_ = targetPos;
        hasOrbitAnchor_ = true;
    } else {
        orbitAnchorPos_ = orbitAnchorPos_ + cartDelta;
        const float lagSpeed = (orbitTier_ == 0) ? 9.5f : 11.5f;
        const float lagBlend = 1.0f - std::exp(-lagSpeed * deltaTime);
        orbitAnchorPos_ = {
            std::lerp(orbitAnchorPos_.x, targetPos.x, lagBlend),
            std::lerp(orbitAnchorPos_.y, targetPos.y, lagBlend),
            std::lerp(orbitAnchorPos_.z, targetPos.z, lagBlend),
        };
    }

    // 4. 2段Haloオフセットを合成してワールド位置確定
    const Irufemi::Vector3 worldOffset =
        ComputeHaloWorldOffset(targetTransform, orbitAngle_, currentOrbitRadius_, orbitTier_, idleTimeY_);
    transform->SetWorldPosition(orbitAnchorPos_ + worldOffset);

    // 5. 回収完了スナップバウンス（3D局所重力波紋と同期して高密度圧縮の定着感を演出）
    const float targetOrbitScale = GetOrbitScaleMultiplier();
    if (isOrbitBounceActive_) {
        constexpr float kBounceDuration = 0.14f;
        orbitBounceTimer_ += deltaTime;
        if (orbitBounceTimer_ >= kBounceDuration) {
            isOrbitBounceActive_ = false;
            ApplyScaleMultiplier(targetOrbitScale);
        } else {
            float u = orbitBounceTimer_ / kBounceDuration;
            float bounce = std::sin(u * Irufemi::Math::PI) * (1.0f - u * 0.35f) * 0.11f;
            ApplyScaleMultiplier(targetOrbitScale + bounce);
        }
    } else if (std::abs(currentScaleMultiplier_ - targetOrbitScale) > 0.001f) {
        ApplyScaleMultiplier(targetOrbitScale);
    }

    // 6. 自転（Tumbling）回転の付与：公転に合わせてガレキ本体もタンブリング回転
    Irufemi::Vector3 currentRot = transform->GetRotation();
    currentRot.x += orbitSpeed * 1.5f * deltaTime;
    currentRot.y += orbitSpeed * 2.0f * deltaTime;
    transform->SetRotation(currentRot);
}

void DebrisComponent::UpdateBossShieldOrbit(const Irufemi::Vector3& targetPos, float currentRadiusBase,
                                            float shieldRotationSpeed, float deltaTime) {
    // ボス周囲を3軸ランダム回転行列で球殻状に周回させるシールド軌道更新（各個体で角速度・半径オフセットが異なる）
    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    bossOrbitAngleX_ += bossOrbitSpeedX_ * shieldRotationSpeed * deltaTime;
    bossOrbitAngleY_ += bossOrbitSpeedY_ * shieldRotationSpeed * deltaTime;
    bossOrbitAngleZ_ += bossOrbitSpeedZ_ * shieldRotationSpeed * deltaTime;

    Irufemi::Matrix4x4 rotMatrix =
        Irufemi::Math::MakeRotateXYZMatrix(Irufemi::Vector3{bossOrbitAngleX_, bossOrbitAngleY_, bossOrbitAngleZ_});
    float currentRadius = (bossOrbitRadiusOverride_ > 0.0f)
                              ? (bossOrbitRadiusOverride_ + bossOrbitRadiusOffset_ * 0.25f)
                              : (currentRadiusBase + bossOrbitRadiusOffset_);
    Irufemi::Vector3 baseOffset = {0, 0, currentRadius};
    Irufemi::Vector3 localPos = Irufemi::Math::TransformNormal(baseOffset, rotMatrix);

    Irufemi::Vector3 pos = {targetPos.x + localPos.x, targetPos.y + localPos.y, targetPos.z + localPos.z};
    transform->SetWorldPosition(pos);

    transform->SetRotation({bossOrbitAngleX_ * 2.0f, bossOrbitAngleY_ * 2.0f, bossOrbitAngleZ_ * 2.0f});
}

bool DebrisComponent::UpdateThrownMovement(float throwSpeed, float maxDistSq, float deltaTime,
                                           Irufemi::Vector3& outPos) {
    // 投擲中の直進移動とスケール膨張演出を更新し、発射地点からの飛距離が上限を超えたら true（破砕・回収）を返す
    auto transform = GetTransform();
    if (!transform) {
        return false;
    }

    // 投擲射出時のエネルギー解放膨張（0.12秒で圧縮サイズから元の迫力サイズへ高速復元）
    constexpr float kExpandDuration = 0.12f;
    const float targetThrownScale = GetThrownScaleMultiplier();
    if (thrownScaleTimer_ < kExpandDuration) {
        thrownScaleTimer_ += deltaTime;
        float u = std::clamp(thrownScaleTimer_ / kExpandDuration, 0.0f, 1.0f);
        float inv = 1.0f - u;
        float easeOutCubic = 1.0f - inv * inv * inv;
        ApplyScaleMultiplier(std::lerp(thrownStartScaleMultiplier_, targetThrownScale, easeOutCubic));
    } else if (std::abs(currentScaleMultiplier_ - targetThrownScale) > 0.001f) {
        ApplyScaleMultiplier(targetThrownScale);
    }

    Irufemi::Vector3 pos = transform->GetWorldPosition();
    pos.x += throwDirection_.x * throwSpeed * deltaTime;
    pos.y += throwDirection_.y * throwSpeed * deltaTime;
    pos.z += throwDirection_.z * throwSpeed * deltaTime;
    transform->SetWorldPosition(pos);
    outPos = pos;

    float dx = pos.x - throwOrigin_.x;
    float dy = pos.y - throwOrigin_.y;
    float dz = pos.z - throwOrigin_.z;
    float distSq = dx * dx + dy * dy + dz * dz;
    return distSq > maxDistSq;
}

void DebrisComponent::SetBossOrbitParams(float angleX, float angleY, float angleZ, float speedX, float speedY,
                                         float speedZ, float radiusOffset) {
    bossOrbitAngleX_ = angleX;
    bossOrbitAngleY_ = angleY;
    bossOrbitAngleZ_ = angleZ;
    bossOrbitSpeedX_ = speedX;
    bossOrbitSpeedY_ = speedY;
    bossOrbitSpeedZ_ = speedZ;
    bossOrbitRadiusOffset_ = radiusOffset;
}

void DebrisComponent::PlayBreakEffect(const Irufemi::Vector3& hitPos) {
    // 衝突位置へヒットエフェクトおよび現在のオーラ色を反映したボクセル破砕パーティクルを再生する
    EffectManagerComponent* effectManager = nullptr;
    if (auto go = effectManagerObj_.lock()) {
        effectManager = go->GetComponent<EffectManagerComponent>();
    } else if (gameObject_ && gameObject_->GetScene()) {
        if (auto found = gameObject_->GetScene()->FindGameObject("EffectManager")) {
            effectManagerObj_ = found;
            effectManager = found->GetComponent<EffectManagerComponent>();
        }
    }
    if (effectManager) {
        effectManager->PlayEffect(hitEffectKey_, hitPos);
    }

    auto engine = GetEngine();
    if (auto voxelManager = engine ? engine->GetVoxelParticleManager() : nullptr) {
        Irufemi::VoxelEmitter p{};
        p.particleType = 5; // DebrisExplosive
        p.lifeTime = 1.0f;
        p.gravity = 5.0f;
        p.dispersion = 12.0f;
        p.scale = {0.5f, 0.5f, 0.5f};

        Irufemi::Vector4 aura = (state_ == DebrisState::BossOrbiting) ? GetBossAuraColor() : GetPlayerAuraColor();
        Irufemi::Vector4 rockColor = {1.5f, 1.2f, 1.0f, 1.0f};
        p.startColor = {rockColor.x + aura.x * 2.0f, rockColor.y + aura.y * 2.0f, rockColor.z + aura.z * 2.0f, 1.0f};
        p.endColor = {0.2f, 0.2f, 0.2f, 1.0f};
        p.dissolveEdgeColor = aura;

        voxelManager->PlayExplosion(explosionModelPath_, hitPos, {0, 0, 0}, {0, 0, 0}, {1, 1, 1}, p, {2, 2, 2});
    }
}
