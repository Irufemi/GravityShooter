#include "RailMechanics/RailShooterEnemyComponent.h"
#include <cstdint>
#include "RailMechanics/State/RailShooterEnemyStateApproach.h"
#include "RailMechanics/Strategy/EnemyAttackStrategyNormal.h"
#include "RailMechanics/Strategy/EnemyAttackStrategyPredictiveSniper.h"
#include "RailMechanics/Strategy/EnemyAttackStrategyDiveBomb.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/MeshRendererComponent.h"
#include "Framework/Component/Collider/ColliderComponent.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Player/TargetableComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "Combat/EnemyBulletComponent.h"
#include "Combat/EnemyBulletManagerComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/System/Core/BaseModel.h"
#include "Framework/Scene/BaseScene.h"
#include "Physics/CollisionManager.h"
#include "Core/Math/MathFunction.h"
#include "Environment/DebrisComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Core/GameLoopManagerComponent.h"
#include "Audio/SoundHelper.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Renderer/Pipeline/PSOManager.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace {
constexpr int32_t kDefaultHp = 100;
constexpr float kSpawnDistanceOffset = 20.0f;
constexpr float kEpsilon = 0.0001f;
constexpr float kShieldEncounterNotifyMargin = 8.0f;
constexpr int32_t kAoeShapeCylinder = 2;
constexpr float kTwoPi = 6.28318530718f;
constexpr float kShootWarningPulseFreq = 55.0f;
const Irufemi::Vector4 kTelegraphFlashRedColor = {1.0f, 0.15f, 0.15f, 0.95f};
const Irufemi::Vector4 kTelegraphFlashWhiteColor = {1.0f, 0.95f, 0.95f, 1.0f};
constexpr float kMaxLeadPredictionTime = 1.2f;
constexpr float kMaxPlayerAccelMagnitude = 60.0f;
constexpr float kPlayerAccelSmoothRate = 8.0f;
constexpr int32_t kSniperBulletDamage = 15;
constexpr int32_t kNormalBulletDamage = 10;
const Irufemi::Vector4 kShieldDeflectFlashColor = {0.35f, 1.8f, 2.5f, 1.0f};
const Irufemi::Vector4 kDamageHitFlashColor = {2.5f, 2.5f, 2.5f, 1.0f};
constexpr float kHitFlashDuration = 0.08f;
} // namespace

RailShooterEnemyComponent::RailShooterEnemyComponent() = default;
RailShooterEnemyComponent::~RailShooterEnemyComponent() = default;

void RailShooterEnemyComponent::OnRegisterProperties() {
    RegisterProperty("BehaviorType", &behaviorType_);
    RegisterProperty("SpawnProgress", &spawnProgress_);
    RegisterProperty("Speed", &speed_);
    RegisterProperty("HP", &maxHp_);
    RegisterProperty("CombatDuration", &combatDuration_);
    RegisterProperty("ShootInterval", &shootInterval_);
    RegisterProperty("TargetDistance", &targetDistance_);
    RegisterProperty("BodyDamage", &bodyDamage_);
    RegisterProperty("BulletScale", &bulletScale_);
    RegisterProperty("BulletSpeed", &bulletSpeed_);
    RegisterProperty("CurrentDistanceOffset", &currentDistanceOffset_);
    RegisterProperty("BaseFormationOffsetX", &baseFormationOffset_.x);
    RegisterProperty("BaseFormationOffsetY", &baseFormationOffset_.y);
    RegisterProperty("SniperTelegraphDuration", &sniperTelegraphDuration_);
    RegisterProperty("SniperLockLeadTime", &sniperLockLeadTime_);
    RegisterProperty("SniperLaserRadius", &sniperLaserRadius_);
    RegisterProperty("SniperLaserLength", &sniperLaserLength_);
    RegisterProperty("SniperLaserColor", &sniperLaserColor_);
    RegisterProperty("ShieldCount", &shieldCount_);
    RegisterProperty("ShieldRadius", &shieldRadius_);
}

void RailShooterEnemyComponent::Initialize() {
    // 雑魚敵の初期化:
    // 行動フェーズ（接近/交戦/突撃/離脱）は State パターン、攻撃パターン（通常/予測スナイパー/ダイブ）は
    // Strategy パターンへ委譲し、敵バリエーションの追加を疎結合に行える構成としている。
    if (!gameObject_) {
        return;
    }
    hp_ = (maxHp_ > 0) ? maxHp_ : kDefaultHp;
    isActive_ = true;
    cachedPlayerObj_.reset();
    cachedPlayerComp_ = nullptr;
    SetBehaviorType(static_cast<EnemyBehaviorType>(behaviorType_));
    ChangeState(std::make_unique<RailShooterEnemyStateApproach>());
    diveRollAngle_ = 0.0f;
    hasLastPlayerPos_ = false;
    hasLastPlayerVelocity_ = false;
    playerVelocity_ = {0.0f, 0.0f, 0.0f};
    lastPlayerVelocity_ = {0.0f, 0.0f, 0.0f};
    playerAcceleration_ = {0.0f, 0.0f, 0.0f};
    cachedPlayerFlightState_ = static_cast<int32_t>(PlayerFlightState::Cruise);
    playerFollower_ = nullptr;
    cachedSpline_ = nullptr;
    baseFormationOffset_ = {0.0f, 0.0f};
    currentLocalOffset_ = {0.0f, 0.0f};
    currentDistanceOffset_ = targetDistance_ + kSpawnDistanceOffset;
    isAimLocked_ = false;
    lockedAimDir_ = {0.0f, 0.0f, -1.0f};
    lockedTargetPos_ = {0.0f, 0.0f, 0.0f};
    ReleaseAllShields();
    hasNotifiedShieldEncounter_ = false;

    auto targetable = gameObject_->GetComponent<TargetableComponent>();
    if (!targetable) {
        targetable = gameObject_->AddComponent<TargetableComponent>().get();
        targetable->Initialize();
    }
    if (targetable) {
        targetable->SetTargetablePredicate([this]() { return IsAlive(); });
    }

    // コライダーのサイズ・形状およびレイヤー・マスクはプレハブ（アセット）側を最優先し、未設定時のみフォールバックを設定
    if (auto collider = gameObject_->GetComponent<Irufemi::ColliderComponent>()) {
        if (auto engine = GetEngine()) {
            if (auto cm = engine->GetCollisionManager()) {
                if (collider->GetLayer() == 0) {
                    collider->SetLayer(cm->GetLayerMask("Enemy"));
                }
                if (collider->GetMask() == 0) {
                    collider->SetMask(cm->GetLayerMask("Player") | cm->GetLayerMask("Debris_Player"));
                }
            }
        }
    }

    // スナイパー型エネミーの場合、照準レーザー描画用のGPUバッファをロード画面中に先行ウォームアップ（描画ヒッチ根絶）
    if (behaviorType_ == static_cast<int32_t>(EnemyBehaviorType::PredictiveSniper)) {
        EnsureTelegraphResources();
    }
}

void RailShooterEnemyComponent::SetRailTrackingParams(Irufemi::SplineComponent* spline,
                                                      SplineFollowerComponent* follower, float initialDistOffset,
                                                      float targetDistOffset, const Irufemi::Vector2& formationOffset) {
    cachedSpline_ = spline;
    cachedSplineObj_ = (spline && spline->GetGameObject()) ? spline->GetGameObject()->weak_from_this()
                                                           : std::weak_ptr<Irufemi::GameObject>{};
    playerFollower_ = follower;
    if (follower && follower->GetGameObject()) {
        cachedPlayerObj_ = follower->GetGameObject()->weak_from_this();
    }
    currentDistanceOffset_ = initialDistOffset;
    targetDistance_ = targetDistOffset;
    baseFormationOffset_ = formationOffset;
    currentLocalOffset_ = formationOffset;
}

void RailShooterEnemyComponent::Start() {
    if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
        bulletManager_ = EnemyBulletManagerComponent::GetOrCreate(scene);
    }
}

Irufemi::GameObject* RailShooterEnemyComponent::GetPlayerObject() {
    if (!gameObject_) {
        return nullptr;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return nullptr;
    }
    if (auto cached = cachedPlayerObj_.lock()) {
        if (!cached->IsDestroyed() && cached->GetScene() == scene) {
            return cached.get();
        }
    }
    cachedPlayerComp_ = nullptr;
    auto player = scene->FindGameObject("Player");
    if (!player) {
        player = scene->FindGameObject("PlayerCart");
    }
    if (player) {
        cachedPlayerObj_ = player;
        cachedPlayerComp_ = player->GetComponentInChildren<RailShooterPlayerComponent>();
    }
    return player.get();
}

void RailShooterEnemyComponent::Update() {
    // レールスプライン基準の敵位置・姿勢更新:
    // プレイヤーの現在レール進行距離（playerDist）に対する相対距離オフセット（currentDistanceOffset_）と
    // Frenet-Serret 局所基底（Right/Up）からワールド座標を算出し、カーブ区間でも自然な編隊飛行を維持する。
    if (!gameObject_ || !isActive_) {
        return;
    }

    float dt = GetEngine() ? GetEngine()->GetGameDeltaTime() : 0.0f;
    if (dt <= 0.0f) {
        return;
    }

    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    // 被弾ヒットフラッシュタイマーの更新 (Juice)
    if (hitFlashTimer_ > 0.0f) {
        hitFlashTimer_ -= dt;
        if (hitFlashTimer_ <= 0.0f) {
            hitFlashTimer_ = 0.0f;
            if (auto maskComp = gameObject_->GetComponent<Irufemi::EffectMaskComponent>()) {
                auto params = maskComp->GetCustomParams();
                params.color1 = originalOutlineColor_;
                maskComp->SetCustomParams(params);
            }
        }
    }

    // 生ポインタキャッシュの所有者生存確認（破棄済みなら無効化して UAF を防ぐ）
    auto lockedPlayerObj = cachedPlayerObj_.lock();
    if (!lockedPlayerObj || lockedPlayerObj->IsDestroyed()) {
        playerFollower_ = nullptr;
        cachedPlayerComp_ = nullptr;
    }
    auto lockedSplineObj = cachedSplineObj_.lock();
    if (!lockedSplineObj || lockedSplineObj->IsDestroyed()) {
        cachedSpline_ = nullptr;
    }

    // スプライン追従情報が未解決の場合はプレイヤーから自動解決
    if (!playerFollower_ || !cachedSpline_) {
        auto* playerObj = GetPlayerObject();
        if (playerObj && !playerObj->IsDestroyed()) {
            cachedPlayerObj_ = playerObj->weak_from_this();
            lockedPlayerObj = cachedPlayerObj_.lock();
            if (!playerFollower_) {
                playerFollower_ = playerObj->GetComponent<SplineFollowerComponent>();
            }
            if (playerFollower_ && !cachedSpline_) {
                cachedSpline_ = playerFollower_->GetCachedPath();
                if (cachedSpline_ && cachedSpline_->GetGameObject()) {
                    cachedSplineObj_ = cachedSpline_->GetGameObject()->weak_from_this();
                    lockedSplineObj = cachedSplineObj_.lock();
                }
            }
        }
    }

    // フォールバック（スプラインが無い場合のみ直線前進）
    if (!playerFollower_ || !cachedSpline_) {
        Irufemi::Vector3 myPos = transform->GetWorldPosition();
        myPos.z -= speed_ * dt;
        transform->SetWorldPosition(myPos);
        return;
    }

    // プレイヤーの実効移動速度・平滑化加速度およびスロットル状態を計測
    Irufemi::Vector3 currentPlayerPos = {0.0f, 0.0f, 0.0f};
    auto playerObj = GetPlayerObject();
    if (playerObj && playerObj->GetTransform()) {
        currentPlayerPos = playerObj->GetTransform()->GetWorldPosition();
        if (hasLastPlayerPos_ && dt > kEpsilon) {
            playerVelocity_ = {(currentPlayerPos.x - lastPlayerPos_.x) / dt,
                               (currentPlayerPos.y - lastPlayerPos_.y) / dt,
                               (currentPlayerPos.z - lastPlayerPos_.z) / dt};

            if (hasLastPlayerVelocity_) {
                Irufemi::Vector3 rawAccel = {(playerVelocity_.x - lastPlayerVelocity_.x) / dt,
                                             (playerVelocity_.y - lastPlayerVelocity_.y) / dt,
                                             (playerVelocity_.z - lastPlayerVelocity_.z) / dt};
                const float accelMag =
                    std::sqrt(rawAccel.x * rawAccel.x + rawAccel.y * rawAccel.y + rawAccel.z * rawAccel.z);
                if (accelMag > kMaxPlayerAccelMagnitude && accelMag > kEpsilon) {
                    const float scale = kMaxPlayerAccelMagnitude / accelMag;
                    rawAccel.x *= scale;
                    rawAccel.y *= scale;
                    rawAccel.z *= scale;
                }
                const float smoothAlpha = 1.0f - std::exp(-kPlayerAccelSmoothRate * dt);
                playerAcceleration_.x += (rawAccel.x - playerAcceleration_.x) * smoothAlpha;
                playerAcceleration_.y += (rawAccel.y - playerAcceleration_.y) * smoothAlpha;
                playerAcceleration_.z += (rawAccel.z - playerAcceleration_.z) * smoothAlpha;
            } else {
                playerAcceleration_ = {0.0f, 0.0f, 0.0f};
            }
            lastPlayerVelocity_ = playerVelocity_;
            hasLastPlayerVelocity_ = true;
        } else {
            playerVelocity_ = {0.0f, 0.0f, 0.0f};
            playerAcceleration_ = {0.0f, 0.0f, 0.0f};
            hasLastPlayerVelocity_ = false;
        }
        lastPlayerPos_ = currentPlayerPos;
        hasLastPlayerPos_ = true;

        if (!cachedPlayerComp_) {
            cachedPlayerComp_ = playerObj->GetComponentInChildren<RailShooterPlayerComponent>();
        }
        if (cachedPlayerComp_) {
            cachedPlayerFlightState_ = static_cast<int32_t>(cachedPlayerComp_->GetCurrentFlightState());
        }
    }

    float playerDist = playerFollower_->GetCurrentDistance();

    if (currentState_) {
        currentState_->Update(this, dt);
    }

    // レールスプライン上の位置と局所直交基底（Frenet-Serret）を計算
    float enemyRailDist = playerDist + currentDistanceOffset_;
    float totalLength = cachedSpline_->GetTotalLength();
    if (enemyRailDist < 0.0f) {
        enemyRailDist = 0.0f;
    }
    if (totalLength > 0.0f && enemyRailDist > totalLength) {
        enemyRailDist = totalLength;
    }

    Irufemi::Vector3 railCenter = cachedSpline_->GetPointAtDistance(enemyRailDist);
    Irufemi::Vector3 tangent = cachedSpline_->GetTangentAtDistance(enemyRailDist);

    // 局所基底の算出（Right, Up）
    Irufemi::Vector3 upWorld = {0.0f, 1.0f, 0.0f};
    Irufemi::Vector3 right = Irufemi::Math::Cross(upWorld, tangent);
    float lenR = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
    if (lenR > kEpsilon) {
        right.x /= lenR;
        right.y /= lenR;
        right.z /= lenR;
    } else {
        right = {1.0f, 0.0f, 0.0f};
    }
    Irufemi::Vector3 up = Irufemi::Math::Normalize(Irufemi::Math::Cross(tangent, right));

    // 最終ワールド座標の決定
    Irufemi::Vector3 finalPos = railCenter;
    finalPos.x += right.x * currentLocalOffset_.x + up.x * currentLocalOffset_.y;
    finalPos.y += right.y * currentLocalOffset_.x + up.y * currentLocalOffset_.y;
    finalPos.z += right.z * currentLocalOffset_.x + up.z * currentLocalOffset_.y;
    transform->SetWorldPosition(finalPos);

    // 自機と対面（-tangent）する姿勢制御（Dive中はロール角を加算）
    Irufemi::Vector3 lookDir = {-tangent.x, -tangent.y, -tangent.z};
    float yaw = std::atan2(lookDir.x, lookDir.z);
    float pitch = std::asin(std::clamp(-lookDir.y, -1.0f, 1.0f));
    float currentRoll = (GetStateType() == EnemyAIState::Dive) ? diveRollAngle_ : 0.0f;
    transform->SetWorldRotation(Irufemi::Vector3{pitch, yaw, currentRoll});

    // 初回シールド持ち敵が交戦距離付近へ入った瞬間（最新座標反映後）に戦術スポットライト演出を即時通知
    if (!hasNotifiedShieldEncounter_ && HasActiveShield() &&
        (GetStateType() == EnemyAIState::Combat ||
         currentDistanceOffset_ <= targetDistance_ + kShieldEncounterNotifyMargin)) {
        hasNotifiedShieldEncounter_ = true;
        if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
            for (const auto& obj : scene->GetGameObjectsSnapshot()) {
                if (!obj) {
                    continue;
                }
                if (auto loopMgr = obj->GetComponent<GameLoopManagerComponent>()) {
                    loopMgr->TryTriggerFirstShieldEncounter(gameObject_->shared_from_this(), GetActiveShields());
                    break;
                }
            }
        }
    }
}

void RailShooterEnemyComponent::EnsureTelegraphResources() {
    if (telegraphCylinder_) {
        return;
    }
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    telegraphCylinder_ = std::make_unique<Irufemi::Primitive3DObject>();
    telegraphCylinder_->Initialize(Irufemi::PrimitiveType::Cylinder);
    telegraphCylinder_->SetColor(sniperLaserColor_);
    telegraphCylinder_->SetCastShadows(false);
    telegraphCylinder_->SetCullingEnabled(false);
    telegraphCylinder_->SetIsTransparent(true);

    auto dxCommon = engine->GetDirectXCommon();
    if (dxCommon) {
        aoeParamsBuffer_.Initialize(dxCommon);
        aoeParamsData_ = Irufemi::AOEParams();
        aoeParamsData_.shapeType = kAoeShapeCylinder; // Cylinder用
        aoeParamsData_.warningRatio = 0.0f;
        aoeParamsBuffer_.UpdateAll(aoeParamsData_);
    }
}

void RailShooterEnemyComponent::ResetTelegraph() {
    isAimLocked_ = false;
    lockedAimDir_ = {0.0f, 0.0f, -1.0f};
    lockedTargetPos_ = {0.0f, 0.0f, 0.0f};
}

void RailShooterEnemyComponent::OnDisable() {
    ResetTelegraph();
    ReleaseAllShields();
    hasNotifiedShieldEncounter_ = false;
}

void RailShooterEnemyComponent::DeployShields(int32_t count, float radius) {
    ReleaseAllShields();
    hasNotifiedShieldEncounter_ = false;
    shieldCount_ = count;
    shieldRadius_ = radius;
    if (count <= 0 || !gameObject_) {
        return;
    }

    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    DebrisManagerComponent* debrisMgr = nullptr;
    if (auto dmObj = scene->FindGameObject("DebrisManager")) {
        debrisMgr = dmObj->GetComponent<DebrisManagerComponent>();
    }
    if (!debrisMgr) {
        return;
    }

    for (int32_t i = 0; i < count; ++i) {
        auto debrisObj = debrisMgr->GetDebris();
        if (!debrisObj) {
            continue;
        }
        if (auto debrisComp = debrisObj->GetComponent<DebrisComponent>()) {
            float angle = (kTwoPi * static_cast<float>(i)) / static_cast<float>(count);
            debrisComp->SetTarget(gameObject_->shared_from_this());
            debrisComp->SetOrbitParams(angle, radius);
            debrisComp->SetBossOrbitRadiusOverride(radius);
            debrisComp->SetState(DebrisState::BossOrbiting);
        }
        shields_.push_back(debrisObj);
    }
}

void RailShooterEnemyComponent::ReleaseAllShields() {
    for (auto& w : shields_) {
        if (auto debris = w.lock()) {
            if (auto debrisComp = debris->GetComponent<DebrisComponent>()) {
                if (debrisComp->GetState() == DebrisState::BossOrbiting) {
                    debrisComp->SetState(DebrisState::Idle);
                }
            }
        }
    }
    shields_.clear();
}

void RailShooterEnemyComponent::RemoveShield(std::shared_ptr<Irufemi::GameObject> shield) {
    // IShieldHolder 実装: ボスと同一インターフェースでプレイヤーからのシールド強奪・破壊に対応する
    if (!shield) {
        return;
    }
    std::erase_if(shields_, [&shield](const std::weak_ptr<Irufemi::GameObject>& w) {
        auto s = w.lock();
        return !s || s == shield;
    });
}

bool RailShooterEnemyComponent::HasActiveShield() const {
    for (const auto& w : shields_) {
        if (auto s = w.lock()) {
            if (s->GetIsActive() && !s->IsDestroyed()) {
                if (auto dc = s->GetComponent<DebrisComponent>()) {
                    if (dc->GetState() == DebrisState::BossOrbiting) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

std::shared_ptr<Irufemi::GameObject> RailShooterEnemyComponent::GetFirstActiveShield() const {
    for (const auto& w : shields_) {
        if (auto s = w.lock()) {
            if (s->GetIsActive() && !s->IsDestroyed()) {
                if (auto dc = s->GetComponent<DebrisComponent>()) {
                    if (dc->GetState() == DebrisState::BossOrbiting) {
                        return s;
                    }
                }
            }
        }
    }
    return nullptr;
}

std::vector<std::shared_ptr<Irufemi::GameObject>> RailShooterEnemyComponent::GetActiveShields() const {
    std::vector<std::shared_ptr<Irufemi::GameObject>> activeList;
    activeList.reserve(shields_.size());
    for (const auto& w : shields_) {
        if (auto s = w.lock()) {
            if (s->GetIsActive() && !s->IsDestroyed()) {
                if (auto dc = s->GetComponent<DebrisComponent>()) {
                    if (dc->GetState() == DebrisState::BossOrbiting) {
                        activeList.push_back(s);
                    }
                }
            }
        }
    }
    return activeList;
}

void RailShooterEnemyComponent::Draw() {
    if (behaviorType_ != static_cast<int32_t>(EnemyBehaviorType::PredictiveSniper)) {
        return;
    }
    if (!isActive_ || !IsAlive() || GetStateType() != EnemyAIState::Combat) {
        return;
    }
    if (shootTimer_ > sniperTelegraphDuration_ || shootTimer_ <= 0.0f) {
        return;
    }

    EnsureTelegraphResources();
    if (!telegraphCylinder_) {
        return;
    }

    auto engine = GetEngine();
    if (!engine || !engine->GetDirectXCommon()) {
        return;
    }

    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    Irufemi::Vector3 myPos = transform->GetWorldPosition();
    const float warningRatio = (sniperTelegraphDuration_ > kEpsilon)
                                   ? std::clamp(1.0f - (shootTimer_ / sniperTelegraphDuration_), 0.0f, 1.0f)
                                   : 1.0f;

    // ロック固定中は赤と白の超高速パルス点滅で強烈に発射警告
    if (isAimLocked_) {
        float pulse = std::sin(shootTimer_ * kShootWarningPulseFreq);
        Irufemi::Vector4 flashColor = (pulse > 0.0f) ? kTelegraphFlashRedColor : kTelegraphFlashWhiteColor;
        telegraphCylinder_->SetColor(flashColor);
        aoeParamsData_.warningRatio = 1.0f;
    } else {
        telegraphCylinder_->SetColor(sniperLaserColor_);
        aoeParamsData_.warningRatio = warningRatio;
    }

    aoeParamsData_.shapeType = kAoeShapeCylinder; // Cylinder
    uint32_t frameIndex = engine->GetDirectXCommon()->GetCurrentBackBufferIndex();
    aoeParamsBuffer_.Update(aoeParamsData_, frameIndex);

    // シリンダーの姿勢・サイズ設定（高さ方向: Y軸(0, 1, 0)基準）
    Irufemi::Matrix4x4 rotMat = Irufemi::Math::DirectionToDirection({0.0f, 1.0f, 0.0f}, lockedAimDir_);
    Irufemi::Vector3 rotate = Irufemi::Math::ExtractEulerFromMatrix(rotMat);
    Irufemi::Vector3 center = myPos + lockedAimDir_ * (sniperLaserLength_ * 0.5f);

    telegraphCylinder_->SetPosition(center);
    telegraphCylinder_->SetRotate(rotate);
    telegraphCylinder_->SetScale({sniperLaserRadius_, sniperLaserLength_, sniperLaserRadius_});
    telegraphCylinder_->Update();

    telegraphCylinder_->SetCustomPSO("AOEWarning", Irufemi::BlendMode::kBlendModeAdd,
                                     Irufemi::PSOManager::DepthWrite::Disable, Irufemi::PSOManager::CullMode::None);
    telegraphCylinder_->SetCustomCBVAddress(aoeParamsBuffer_.GetGPUVirtualAddress(frameIndex));
    telegraphCylinder_->Draw();
}

Irufemi::Vector3 RailShooterEnemyComponent::ComputePredictiveTargetPos(const Irufemi::Vector3& myPos,
                                                                       const Irufemi::Vector3& playerPos,
                                                                       const Irufemi::Vector3& playerVel) const {
    const float safeBulletSpeed = (std::max)(bulletSpeed_, 1.0f);

    // プレイヤーのスロットル状態（Boost / Brake / GravityShift）に応じた予測重み付け
    float velocityWeight = 1.0f;
    float accelWeight = 0.20f;
    switch (static_cast<PlayerFlightState>(cachedPlayerFlightState_)) {
    case PlayerFlightState::Boost:
        velocityWeight = 1.10f;
        accelWeight = 0.35f;
        break;
    case PlayerFlightState::Brake:
        velocityWeight = 0.85f;
        accelWeight = 0.25f;
        break;
    case PlayerFlightState::GravityShift:
        velocityWeight = 0.90f;
        accelWeight = 0.0f; // 急回避機動中の過剰予測暴走を防止
        break;
    default:
        break;
    }

    auto evaluatePosition = [&](float t) -> Irufemi::Vector3 {
        const float halfT2 = 0.5f * t * t * accelWeight;
        return {playerPos.x + playerVel.x * (t * velocityWeight) + playerAcceleration_.x * halfT2,
                playerPos.y + playerVel.y * (t * velocityWeight) + playerAcceleration_.y * halfT2,
                playerPos.z + playerVel.z * (t * velocityWeight) + playerAcceleration_.z * halfT2};
    };

    // 弾速適応の2回反復収束（Iterative Intercept Time）
    float dx = playerPos.x - myPos.x;
    float dy = playerPos.y - myPos.y;
    float dz = playerPos.z - myPos.z;
    float travelTime =
        std::clamp(std::sqrt(dx * dx + dy * dy + dz * dz) / safeBulletSpeed, 0.0f, kMaxLeadPredictionTime);

    Irufemi::Vector3 predictedPos = evaluatePosition(travelTime);
    dx = predictedPos.x - myPos.x;
    dy = predictedPos.y - myPos.y;
    dz = predictedPos.z - myPos.z;
    travelTime = std::clamp(std::sqrt(dx * dx + dy * dy + dz * dz) / safeBulletSpeed, 0.0f, kMaxLeadPredictionTime);

    return evaluatePosition(travelTime);
}

void RailShooterEnemyComponent::ShootPredictiveAtPlayer(const Irufemi::Vector3& playerPos,
                                                        const Irufemi::Vector3& playerVel) {
    if (!gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }
    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    Irufemi::Vector3 myPos = transform->GetWorldPosition();
    Irufemi::Vector3 dir = lockedAimDir_;

    // 射線ロック固定中でない場合は弾速適応・スロットル傾向加味の未来予測射線を算出
    if (!isAimLocked_) {
        Irufemi::Vector3 predictedTarget = ComputePredictiveTargetPos(myPos, playerPos, playerVel);
        Irufemi::Vector3 diff = {predictedTarget.x - myPos.x, predictedTarget.y - myPos.y, predictedTarget.z - myPos.z};
        float len = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
        if (len > kEpsilon) {
            dir = {diff.x / len, diff.y / len, diff.z / len};
        } else {
            dir = {0.0f, 0.0f, -1.0f};
        }
    }

    if (!bulletManager_) {
        bulletManager_ = EnemyBulletManagerComponent::GetOrCreate(scene);
    }
    if (bulletManager_) {
        // スナイパーは高威力(15)の高速弾
        bulletManager_->FireBullet(myPos, dir, bulletSpeed_, kSniperBulletDamage, bulletScale_);
    }
}

void RailShooterEnemyComponent::ShootAtPlayer(const Irufemi::Vector3& playerPos) {
    if (!gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }
    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    Irufemi::Vector3 myPos = transform->GetWorldPosition();
    Irufemi::Vector3 dir = {playerPos.x - myPos.x, playerPos.y - myPos.y, playerPos.z - myPos.z};
    float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (len > kEpsilon) {
        dir.x /= len;
        dir.y /= len;
        dir.z /= len;
    } else {
        dir = {0.0f, 0.0f, -1.0f};
    }

    if (!bulletManager_) {
        bulletManager_ = EnemyBulletManagerComponent::GetOrCreate(scene);
    }
    if (bulletManager_) {
        bulletManager_->FireBullet(myPos, dir, bulletSpeed_, kNormalBulletDamage, bulletScale_);
    }
}

void RailShooterEnemyComponent::OnCollisionEnter(Irufemi::GameObject* other) {
    if (!other || !gameObject_) {
        return;
    }

    // 同一フレーム内の重複ダメージ防止:
    // 投擲ガレキからの被弾は DebrisComponent 側の IDamageable::TakeDamage にて一元処理されるため、
    // ここでの TakeDamage 呼び出しは行わない（二重ダメージの解消）

    // プレイヤー本体との接触時（体当たり自爆）
    if (auto health = other->GetComponent<PlayerHealthComponent>()) {
        if (!health->IsInvincible()) {
            health->TakeDamage(bodyDamage_);
        }
        // 体当たり後は敵自身も自爆・撃破
        hp_ = 0;
        NotifyDespawn(DespawnReason::CollisionSuicide);
    }
}

void RailShooterEnemyComponent::TakeDamage(float damage) {
    int32_t intDamage = CalculateIntegerDamage(damage);
    if (intDamage > 0) {
        TakeDamage(intDamage);
    }
}

void RailShooterEnemyComponent::TakeDamage(int32_t damage) {
    if (!IsAlive()) {
        return;
    }
    if (!gameObject_ || gameObject_->IsDestroyed()) {
        return;
    }

    // シールド展開中は本体へのダメージを弾き、「まずシールドを剥がす・奪う」ことを明確にフィードバック
    if (HasActiveShield()) {
        // TODO: シールド防御弾き専用のSEアセット（se_shield_deflect.mp3 等）を用意して接続する
        if (auto maskComp = gameObject_->GetComponent<Irufemi::EffectMaskComponent>()) {
            if (!hasCachedOriginalOutline_) {
                originalOutlineColor_ = maskComp->GetCustomParams().color1;
                hasCachedOriginalOutline_ = true;
            }
            auto params = maskComp->GetCustomParams();
            params.color1 = kShieldDeflectFlashColor; // シアン防御フラッシュ
            maskComp->SetCustomParams(params);
            hitFlashTimer_ = kHitFlashDuration;
        }
        return;
    }

    hp_ -= damage;

    // 被弾時の白熱ヒットフラッシュ演出 (Juice)
    if (auto maskComp = gameObject_->GetComponent<Irufemi::EffectMaskComponent>()) {
        if (!hasCachedOriginalOutline_) {
            originalOutlineColor_ = maskComp->GetCustomParams().color1;
            hasCachedOriginalOutline_ = true;
        }
        auto params = maskComp->GetCustomParams();
        params.color1 = kDamageHitFlashColor; // 白熱閃光
        maskComp->SetCustomParams(params);
        hitFlashTimer_ = kHitFlashDuration; // 約5フレーム閃光
    }

    if (hp_ <= 0) {
        hp_ = 0;
        NotifyDespawn(DespawnReason::KilledByPlayer);
    }
}

void RailShooterEnemyComponent::NotifyDespawn(DespawnReason reason) {
    isActive_ = false;
    ResetTelegraph();
    ReleaseAllShields();
    hasNotifiedShieldEncounter_ = false;
    if (onDespawnListener_) {
        onDespawnListener_(gameObject_, reason);
    } else if (onDeathCallback_ &&
               (reason == DespawnReason::KilledByPlayer || reason == DespawnReason::CollisionSuicide)) {
        onDeathCallback_(gameObject_);
    } else if (gameObject_) {
        gameObject_->SetIsActive(false);
        gameObject_->Destroy();
    }
}

void RailShooterEnemyComponent::ChangeState(std::unique_ptr<IRailShooterEnemyState> newState) {
    if (currentState_) {
        currentState_->Exit(this);
    }
    currentState_ = std::move(newState);
    if (currentState_) {
        currentState_->Enter(this);
    }
}

EnemyAIState RailShooterEnemyComponent::GetStateType() const {
    if (currentState_) {
        return currentState_->GetStateType();
    }
    return EnemyAIState::Approach;
}

void RailShooterEnemyComponent::SetBehaviorType(EnemyBehaviorType type) {
    behaviorType_ = static_cast<int32_t>(type);

    using StrategyFactory = std::unique_ptr<IEnemyAttackStrategy> (*)();
    static const std::unordered_map<EnemyBehaviorType, StrategyFactory> kStrategyFactories = {
        {EnemyBehaviorType::StandardGunner,
         []() -> std::unique_ptr<IEnemyAttackStrategy> { return std::make_unique<EnemyAttackStrategyNormal>(); }},
        {EnemyBehaviorType::PredictiveSniper,
         []() -> std::unique_ptr<IEnemyAttackStrategy> {
             return std::make_unique<EnemyAttackStrategyPredictiveSniper>();
         }},
        {EnemyBehaviorType::DiveBomber,
         []() -> std::unique_ptr<IEnemyAttackStrategy> { return std::make_unique<EnemyAttackStrategyDiveBomb>(); }},
    };

    if (auto it = kStrategyFactories.find(type); it != kStrategyFactories.end()) {
        SetAttackStrategy(it->second());
    } else {
        SetAttackStrategy(std::make_unique<EnemyAttackStrategyNormal>());
    }
}

void RailShooterEnemyComponent::SetAttackStrategy(std::unique_ptr<IEnemyAttackStrategy> strategy) {
    attackStrategy_ = std::move(strategy);
}
