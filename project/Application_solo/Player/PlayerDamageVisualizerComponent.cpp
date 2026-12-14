#include "Player/PlayerDamageVisualizerComponent.h"
#include <cstdint>
#include "Player/PlayerDeathStates.h"
#include "Player/PlayerHealthComponent.h"
#include "Framework/Component/Renderer/MeshRendererComponent.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"
#include "Framework/Component/Logic/AnimatorComponent.h"
#include "Resource/Model/Data/BoneMask.h"
#include "Framework/Component/Effect/ScreenEffectComponent.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Math/Random/Random.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/System/Core/BaseModel.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include "Effects/EffectManagerComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Combat/EnemyBulletManagerComponent.h"
#include "Combat/BossBulletManagerComponent.h"
#include "Player/PlayerThrusterVisualizerComponent.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include <functional>
#include <unordered_map>
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "UI/LockonMarkerUIComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Framework/Component/Collider/ColliderComponent.h"
#include "Physics/CollisionManager.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "Player/TargetableComponent.h"
#include "Core/Math/MathFunction.h"
#include <cmath>
#include <iostream>

using namespace Irufemi;

namespace {
// Voxelプール・爆散解像度設定
constexpr Irufemi::Vector3Int kVoxelGridResolution = {8, 8, 8};
constexpr int32_t kVoxelPoolPreAllocateCount = 2000;

// 被弾リアクション（Additiveレイヤー & プロシージャル3関節スプリング）
constexpr uint32_t kHitReactionLayerIndex = 2;
constexpr float kHitReactionAnimFadeDuration = 0.04f;
constexpr float kHitReactionAnimPlaybackSpeed = 1.2f;
constexpr float kHitRecoilMinSideSignThreshold = 0.35f;
constexpr float kHitRecoilFallbackSideSign = 0.65f;
constexpr float kHitRecoilDuration = 0.34f;
constexpr float kHitRecoilDamping = 9.5f;
constexpr float kHitRecoilFrequency = 20.0f;
constexpr float kHitRecoilSpine2PhaseDelay = 0.03f;
constexpr float kHitRecoilNeckPhaseDelay = 0.06f;
constexpr float kHitRecoilSpine1Pitch = -0.30f;
constexpr float kHitRecoilSpine1Yaw = 0.08f;
constexpr float kHitRecoilSpine1Roll = 0.12f;
constexpr float kHitRecoilSpine2Pitch = -0.24f;
constexpr float kHitRecoilSpine2Yaw = 0.14f;
constexpr float kHitRecoilSpine2Roll = 0.08f;
constexpr float kHitRecoilNeckPitch = -0.28f;
constexpr float kHitRecoilNeckYaw = 0.20f;

// スクリーンUV投影ガード設定
constexpr float kMinProjectionW = 0.001f;
constexpr float kScreenUVMarginMin = 0.05f;
constexpr float kScreenUVMarginMax = 0.95f;

// スーパーノヴァ爆散演出設定
constexpr uint32_t kSupernovaParticleType = 5; // Explosive
constexpr float kSupernovaParticleLifeTime = 2.5f;
constexpr float kSupernovaParticleDispersion = 75.0f;
const Irufemi::Vector3 kSupernovaParticleScale = {0.12f, 0.12f, 0.12f};
const Irufemi::Vector4 kSupernovaStartColor = {6.0f, 7.5f, 10.0f, 1.0f};
const Irufemi::Vector4 kSupernovaEndColor = {0.1f, 0.5f, 1.2f, 0.0f};
const Irufemi::Vector4 kSupernovaDissolveEdgeColor = {1.5f, 2.5f, 4.0f, 1.0f};
constexpr float kSupernovaImpactPitch = 0.75f;
constexpr float kSupernovaDebrisPitch = 0.95f;
constexpr float kSupernovaShakeIntensity = 2.0f;
constexpr float kSupernovaShakeDurationSeconds = 1.4f;
constexpr float kSupernovaShakeFrequency = 38.0f;
} // namespace

PlayerDamageVisualizerComponent::PlayerDamageVisualizerComponent() = default;
PlayerDamageVisualizerComponent::~PlayerDamageVisualizerComponent() {
    UnregisterHealthListeners();
}

void PlayerDamageVisualizerComponent::OnDestroy() {
    UnregisterHealthListeners();
}

PlayerHealthComponent* PlayerDamageVisualizerComponent::ResolveHealthComponent() const {
    return gameObject_ ? gameObject_->GetComponent<PlayerHealthComponent>() : nullptr;
}

void PlayerDamageVisualizerComponent::UnregisterHealthListeners() {
    if (auto* healthComp = ResolveHealthComponent()) {
        if (damageTakenListenerId_ != 0) {
            healthComp->RemoveOnDamageTakenListener(damageTakenListenerId_);
        }
        if (playerDiedListenerId_ != 0) {
            healthComp->RemoveOnPlayerDiedListener(playerDiedListenerId_);
        }
    }
    damageTakenListenerId_ = 0;
    playerDiedListenerId_ = 0;
}

void PlayerDamageVisualizerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Flash Interval", &flashInterval_);
    RegisterProperty("Flash Duration", &flashDuration_);
    RegisterProperty("Shake Intensity", &shakeIntensity_);
    RegisterProperty("Hit Reaction Animation Path", &hitReactionAnimPath_)
        .SetTooltip("Optional Additive hit reaction animation path (empty = procedural 3-joint spring recoil)");
}

void PlayerDamageVisualizerComponent::Initialize() {
    flashTimer_ = 0.0f;
    flashRemaining_ = 0.0f;
    isFlashing_ = false;
    colorCached_ = false;
    isHitReactionLayerInitialized_ = false;
    isHitRecoiling_ = false;
    hitRecoilTimer_ = 0.0f;
    hitRecoilSideSign_ = 1.0f;
    phase_ = DeathSequencePhase::None;
    phaseTimer_ = 0.0f;
    onDeathSequenceCompleted_ = nullptr;
    deathScreenUV_ = {0.5f, 0.5f};
    deathWorldPos_ = {0.0f, 0.0f, 0.0f};
    deathWorldRot_ = {0.0f, 0.0f, 0.0f};
    deathWorldRotQuat_ = {0.0f, 0.0f, 0.0f, 1.0f};

    // --- シーン初期化時のオーディオ事前ロード（ゼロヒッチ保証） ---
    if (GetEngine()) {
        SoundHelper::PreloadAll();
    }
}

void PlayerDamageVisualizerComponent::ResolveVoxelModelPath() {
    if (!gameObject_) {
        return;
    }
    if (auto skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
        if (!skinned->GetModelFilename().empty()) {
            voxelModelPath_ = skinned->GetModelFilename();
            return;
        }
    }
    if (auto mesh = gameObject_->GetComponent<Irufemi::MeshRendererComponent>()) {
        if (!mesh->GetModelName().empty()) {
            voxelModelPath_ = mesh->GetModelName();
            return;
        }
    }
    if (voxelModelPath_.empty()) {
        voxelModelPath_ = "resources/model/PlayerCharacter/T-Pose.gltf";
    }
}

void PlayerDamageVisualizerComponent::Start() {
    if (!gameObject_) {
        return;
    }

    screenEffectComp_ = gameObject_->GetComponent<Irufemi::ScreenEffectComponent>();
    animatorComp_ = gameObject_->GetComponent<Irufemi::AnimatorComponent>();
    cachedTargetModel_ = GetTargetModel();

    // 現在の描画モデル（T-Pose.gltf / PlayerCraft.obj等）を動的解決し、Voxelプールを事前確保
    ResolveVoxelModelPath();
    if (auto engine = GetEngine()) {
        if (auto voxelManager = engine->GetVoxelParticleManager()) {
            if (!voxelModelPath_.empty()) {
                voxelManager->ReservePool(voxelModelPath_, kVoxelGridResolution, kVoxelPoolPreAllocateCount);
            }
        }
    }

    if (auto scene = gameObject_->GetScene()) {
        if (auto mainCam = scene->FindGameObject("MainCamera")) {
            mainCameraObj_ = mainCam;
            cameraShakeComp_ = mainCam->GetComponent<Irufemi::CameraShakeComponent>();
        }
    }

    UnregisterHealthListeners();
    if (auto* healthComp = ResolveHealthComponent()) {
        // 被弾イベントリスナーを登録
        damageTakenListenerId_ = healthComp->AddOnDamageTakenListener([this](int32_t damage) {
            (void)damage;
            // TODO: 自機通常被弾専用のSEアセット（se_player_hit.mp3 等）を用意して接続する
            TriggerDamageFlash();
            TriggerCameraShake();
            TriggerScreenEffect();
            TriggerHitReaction();
        });

        // 死亡イベントリスナーを登録（ステートマシン起動）
        playerDiedListenerId_ = healthComp->AddOnPlayerDiedListener([this]() { TriggerDeathVisuals(); });
    }
}

BaseModel* PlayerDamageVisualizerComponent::GetTargetModel() {
    if (cachedTargetModel_) {
        return cachedTargetModel_;
    }
    if (!gameObject_) {
        return nullptr;
    }

    // dynamic_cast による型安全なモデルポインタ取得
    if (auto mesh = gameObject_->GetComponent<Irufemi::MeshRendererComponent>()) {
        if (auto renderable = mesh->GetRenderable()) {
            cachedTargetModel_ = dynamic_cast<BaseModel*>(renderable);
            return cachedTargetModel_;
        }
    } else if (auto skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
        if (auto renderable = skinned->GetRenderable()) {
            cachedTargetModel_ = dynamic_cast<BaseModel*>(renderable);
            return cachedTargetModel_;
        }
    }

    return nullptr;
}

void PlayerDamageVisualizerComponent::TriggerDamageFlash() {
    if (auto* healthComp = ResolveHealthComponent()) {
        flashRemaining_ = healthComp->GetMaxInvincibilityTime();
    } else {
        flashRemaining_ = flashDuration_;
    }

    isFlashing_ = true;
    flashTimer_ = 0.0f;

    BaseModel* model = GetTargetModel();
    if (model && !colorCached_) {
        originalBaseColor_ = model->GetColor();
        colorCached_ = true;
    }
}

void PlayerDamageVisualizerComponent::ResetVisuals() {
    isFlashing_ = false;
    flashRemaining_ = 0.0f;
    flashTimer_ = 0.0f;
    ClearHitReactionOffsets();

    if (gameObject_) {
        BaseModel* model = nullptr;
        if (auto mesh = gameObject_->GetComponent<Irufemi::MeshRendererComponent>()) {
            if (auto renderable = mesh->GetRenderable()) {
                model = dynamic_cast<BaseModel*>(renderable);
            }
        } else if (auto skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
            if (auto renderable = skinned->GetRenderable()) {
                model = dynamic_cast<BaseModel*>(renderable);
            }
        }

        if (model && colorCached_) {
            model->SetColor(originalBaseColor_);
        }

        if (auto screenEffect = gameObject_->GetComponent<Irufemi::ScreenEffectComponent>()) {
            screenEffect->Stop();
        }
    }
}

void PlayerDamageVisualizerComponent::TriggerCameraShake() {
    if (!cameraShakeComp_ || mainCameraObj_.expired()) {
        cameraShakeComp_ = nullptr;
        if (gameObject_) {
            if (auto scene = gameObject_->GetScene()) {
                if (auto mainCam = scene->FindGameObject("MainCamera")) {
                    mainCameraObj_ = mainCam;
                    cameraShakeComp_ = mainCam->GetComponent<Irufemi::CameraShakeComponent>();
                }
            }
        }
    }

    if (cameraShakeComp_) {
        cameraShakeComp_->PlayShake(shakeIntensity_, shakeFrames_, shakeFrequency_);
    }
}

void PlayerDamageVisualizerComponent::TriggerScreenEffect() {
    if (!screenEffectComp_ && gameObject_) {
        screenEffectComp_ = gameObject_->GetComponent<Irufemi::ScreenEffectComponent>();
        cachedTargetModel_ = GetTargetModel();
    }

    if (screenEffectComp_) {
        screenEffectComp_->Play();
    }
}

void PlayerDamageVisualizerComponent::TriggerHitReaction() {
    if (!gameObject_) {
        return;
    }
    if (!animatorComp_) {
        animatorComp_ = gameObject_->GetComponent<Irufemi::AnimatorComponent>();
    }
    if (!animatorComp_) {
        return;
    }

    // 1. 専用ヒットリアクションアニメーションが設定されている場合は Layer 2 (Additive + 上半身マスク) で再生
    if (!hitReactionAnimPath_.empty()) {
        if (!isHitReactionLayerInitialized_) {
            animatorComp_->SetLayerBlendMode(kHitReactionLayerIndex, Irufemi::Animator::LayerBlendMode::Additive);
            if (auto skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
                if (auto rawObj = skinned->GetRawObject()) {
                    if (const auto* skeletonData = rawObj->GetSkeletonData()) {
                        auto upperBodyMask =
                            Irufemi::BoneMask::CreateBranchMask(*skeletonData, "mixamorig:Spine1", 1.0f);
                        animatorComp_->SetLayerMask(kHitReactionLayerIndex, upperBodyMask);
                        isHitReactionLayerInitialized_ = true;
                    }
                }
            }
        }
        animatorComp_->PlayLayer(kHitReactionLayerIndex, hitReactionAnimPath_, false, kHitReactionAnimFadeDuration,
                                 0.0f, kHitReactionAnimPlaybackSpeed);
        return;
    }

    // 2. 専用アニメ未指定時: プロシージャル3関節減衰スプリングのけぞり（Spine1 -> Spine2 -> Neck）を起動
    isHitRecoiling_ = true;
    hitRecoilTimer_ = 0.0f;
    hitRecoilSideSign_ = Irufemi::Random::GeneratorFloat(-1.0f, 1.0f);
    if (std::abs(hitRecoilSideSign_) < kHitRecoilMinSideSignThreshold) {
        hitRecoilSideSign_ = (hitRecoilSideSign_ >= 0.0f) ? kHitRecoilFallbackSideSign : -kHitRecoilFallbackSideSign;
    }
}

void PlayerDamageVisualizerComponent::ClearHitReactionOffsets() {
    isHitRecoiling_ = false;
    hitRecoilTimer_ = 0.0f;
    if (animatorComp_) {
        animatorComp_->ClearBoneRotationOffset("mixamorig:Spine1");
        animatorComp_->ClearBoneRotationOffset("mixamorig:Spine2");
        animatorComp_->ClearBoneRotationOffset("mixamorig:Neck");
    }
}

void PlayerDamageVisualizerComponent::UpdateHitReaction(float dtGame) {
    if (!isHitRecoiling_ || dtGame <= 0.0f) {
        return;
    }
    if (!animatorComp_ && gameObject_) {
        animatorComp_ = gameObject_->GetComponent<Irufemi::AnimatorComponent>();
    }
    if (!animatorComp_) {
        isHitRecoiling_ = false;
        return;
    }

    hitRecoilTimer_ += dtGame;
    if (hitRecoilTimer_ >= kHitRecoilDuration) {
        ClearHitReactionOffsets();
        return;
    }

    // 位相遅れ付き減衰振動スプリング関数 θ(t) = exp(-λt) * sin(ωt)
    auto evalSpring = [](float t) -> float {
        if (t <= 0.0f) {
            return 0.0f;
        }
        return std::exp(-kHitRecoilDamping * t) * std::sin(kHitRecoilFrequency * t);
    };

    const float sSpine1 = evalSpring(hitRecoilTimer_);
    const float sSpine2 = evalSpring(hitRecoilTimer_ - kHitRecoilSpine2PhaseDelay);
    const float sNeck = evalSpring(hitRecoilTimer_ - kHitRecoilNeckPhaseDelay);

    // 体幹 -> 胸 -> 首へムチのように伝播する3関節のけぞりクォータニオンを加算（Hipsの飛行オフセットは非破壊）
    animatorComp_->SetBoneRotationOffset(
        "mixamorig:Spine1", Irufemi::Math::ToQuaternionFromEuler(
                                {kHitRecoilSpine1Pitch * sSpine1, kHitRecoilSpine1Yaw * hitRecoilSideSign_ * sSpine1,
                                 kHitRecoilSpine1Roll * hitRecoilSideSign_ * sSpine1}));
    animatorComp_->SetBoneRotationOffset(
        "mixamorig:Spine2", Irufemi::Math::ToQuaternionFromEuler(
                                {kHitRecoilSpine2Pitch * sSpine2, kHitRecoilSpine2Yaw * hitRecoilSideSign_ * sSpine2,
                                 kHitRecoilSpine2Roll * hitRecoilSideSign_ * sSpine2}));
    animatorComp_->SetBoneRotationOffset(
        "mixamorig:Neck", Irufemi::Math::ToQuaternionFromEuler(
                              {kHitRecoilNeckPitch * sNeck, kHitRecoilNeckYaw * hitRecoilSideSign_ * sNeck, 0.0f}));
}

void PlayerDamageVisualizerComponent::HideInGameHUD() {
    if (!gameObject_ || !gameObject_->GetScene()) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (auto reticle = scene->FindGameObject("Reticle")) {
        reticle->SetIsActive(false);
    }
    if (auto lockon = scene->FindGameObject("LockonMarkerUI")) {
        lockon->SetIsActive(false);
        if (auto markerComp = lockon->GetComponent<LockonMarkerUIComponent>()) {
            markerComp->SyncTargets({});
        }
    }
    if (auto statusHud = scene->FindGameObject("PlayerStatusHUD")) {
        statusHud->SetIsActive(false);
    }
    if (auto scoreHud = scene->FindGameObject("ScoreHUD")) {
        scoreHud->SetIsActive(false);
    }

    // 自機のターゲティングコンポーネントを即時無効化し、ハイライトを消去する（フェイルセーフ）
    if (auto targeting = gameObject_->GetComponent<PlayerTargetingComponent>()) {
        targeting->SetEnabled(false);
    }

    // 演出に不要な敵オブジェクトのアウトライン（EffectMaskComponent）をピンポイント消去
    ClearEnemyOutlines();
}

void PlayerDamageVisualizerComponent::ClearEnemyOutlines() {
    if (!gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    auto engine = GetEngine();
    auto cm = engine ? engine->GetCollisionManager() : nullptr;
    const uint32_t enemyLayerMask = cm ? cm->GetLayerMask("Enemy") : 0;

    for (const auto& obj : scene->GetGameObjects()) {
        if (!obj) {
            continue;
        }

        bool isEnemy = false;

        // 1. 当たり判定レイヤーによる判定（Collision Layer の "Enemy" カテゴライズ）
        if (enemyLayerMask != 0) {
            if (auto col = obj->GetComponent<Irufemi::ColliderComponent>()) {
                if ((col->GetLayer() & enemyLayerMask) != 0) {
                    isEnemy = true;
                }
            }
        }

        // 2. 敵ロジックコンポーネントによる判定（セーフティガード）
        if (!isEnemy) {
            if (obj->GetComponent<RailShooterEnemyComponent>() || obj->GetComponent<BossComponent>() ||
                obj->GetComponent<TargetableComponent>()) {
                isEnemy = true;
            }
        }

        if (isEnemy) {
            // 当該オブジェクトおよびその子階層に付与された EffectMaskComponent をすべて無効化
            auto maskComps = obj->GetComponentsInChildren<Irufemi::EffectMaskComponent>();
            for (auto mask : maskComps) {
                if (mask) {
                    mask->SetEnableEffectMask(false);
                }
            }
        }
    }
}

Irufemi::Vector2 PlayerDamageVisualizerComponent::CalculateWorldScreenUV(const Irufemi::Vector3& worldPos) {
    auto engine = GetEngine();
    if (!engine || !gameObject_) {
        return {0.5f, 0.5f};
    }

    auto cameraManager = engine->GetCameraManager();
    auto camera = cameraManager ? cameraManager->GetActiveCamera() : nullptr;
    if (!camera) {
        return {0.5f, 0.5f};
    }

    Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();

    // カメラ背後（w <= 0）への反転逆投影（海面へのすっ飛び）を数学的に完全ガード
    float w = worldPos.x * viewProj.m[0][3] + worldPos.y * viewProj.m[1][3] + worldPos.z * viewProj.m[2][3] +
              viewProj.m[3][3];
    if (w <= kMinProjectionW) {
        return deathScreenUV_;
    }

    Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);

    // クリップ座標 (-1.0〜1.0) から スクリーンUV (0.0〜1.0) へ変換
    float u = std::clamp((clipPos.x + 1.0f) * 0.5f, kScreenUVMarginMin, kScreenUVMarginMax);
    float v = std::clamp((1.0f - clipPos.y) * 0.5f, kScreenUVMarginMin, kScreenUVMarginMax);
    return {u, v};
}

void PlayerDamageVisualizerComponent::TriggerDeathVisuals() {
    if (phase_ != DeathSequencePhase::None) {
        return; // 二重発火を完全にガード
    }

    ResetVisuals();

    // 親台車（PlayerCart）の前進を即時完全停止し、カメラによる自機の置き去り・追い抜きを根絶
    if (auto scene = gameObject_->GetScene()) {
        if (auto cart = scene->FindGameObject("PlayerCart")) {
            if (auto follower = cart->GetComponent<SplineFollowerComponent>()) {
                follower->SetSpeedMultiplier(0.0f);
            }
        }
    }
    if (auto parent = gameObject_->GetParent()) {
        if (auto follower = parent->GetComponent<SplineFollowerComponent>()) {
            follower->SetSpeedMultiplier(0.0f);
        }
    }

    // 撃墜時のワールド座標・回転・ローカル座標・スクリーンUVを確定保存（以降の爆発中心として完全固定）
    if (auto transform = gameObject_->GetComponent<Irufemi::TransformComponent>()) {
        transform->CheckAndComputeMatrix();
        deathWorldPos_ = transform->GetWorldPosition();
        deathWorldRot_ = transform->GetWorldRotation();
        deathWorldRotQuat_ = transform->GetWorldRotationQuat();
        originalLocalPos_ = transform->GetPosition(); // 元のローカル座標を保存
        originalScale_ = transform->GetWorldScale();
    }
    deathScreenUV_ = CalculateWorldScreenUV(deathWorldPos_);

    SetDeathPhase(DeathSequencePhase::Meltdown);
}

PlayerDamageVisualizerComponent::DeathSequencePhase PlayerDamageVisualizerComponent::GetDeathPhase() const {
    if (currentDeathState_) {
        return currentDeathState_->GetPhase();
    }
    return phase_;
}

void PlayerDamageVisualizerComponent::ChangeDeathState(std::unique_ptr<IPlayerDeathState> newState) {
    if (currentDeathState_) {
        currentDeathState_->Exit(this);
    }
    currentDeathState_ = std::move(newState);
    phaseTimer_ = 0.0f;
    if (currentDeathState_) {
        phase_ = currentDeathState_->GetPhase();
        currentDeathState_->Enter(this);
    } else {
        phase_ = DeathSequencePhase::None;
    }
}

void PlayerDamageVisualizerComponent::SetDeathPhase(DeathSequencePhase newPhase) {
    using StateCreator = std::unique_ptr<IPlayerDeathState> (*)();
    static const std::unordered_map<DeathSequencePhase, StateCreator> kDeathStateFactory = {
        {DeathSequencePhase::Meltdown,
         []() -> std::unique_ptr<IPlayerDeathState> { return std::make_unique<PlayerDeathStateMeltdown>(); }},
        {DeathSequencePhase::BlackHole,
         []() -> std::unique_ptr<IPlayerDeathState> { return std::make_unique<PlayerDeathStateBlackHole>(); }},
        {DeathSequencePhase::VacuumFreeze,
         []() -> std::unique_ptr<IPlayerDeathState> { return std::make_unique<PlayerDeathStateVacuumFreeze>(); }},
        {DeathSequencePhase::SupernovaBurst,
         []() -> std::unique_ptr<IPlayerDeathState> { return std::make_unique<PlayerDeathStateSupernovaBurst>(); }},
        {DeathSequencePhase::PlasmaAfterglow,
         []() -> std::unique_ptr<IPlayerDeathState> { return std::make_unique<PlayerDeathStatePlasmaAfterglow>(); }},
        {DeathSequencePhase::WhiteoutFade,
         []() -> std::unique_ptr<IPlayerDeathState> { return std::make_unique<PlayerDeathStateWhiteoutFade>(); }},
        {DeathSequencePhase::Completed,
         []() -> std::unique_ptr<IPlayerDeathState> { return std::make_unique<PlayerDeathStateCompleted>(); }},
    };

    if (auto it = kDeathStateFactory.find(newPhase); it != kDeathStateFactory.end()) {
        ChangeDeathState(it->second());
    } else {
        ChangeDeathState(nullptr);
    }
}

void PlayerDamageVisualizerComponent::TriggerSupernovaExplosion() {
    if (!gameObject_) {
        return;
    }
    auto engine = GetEngine();

    // 1. 自機モデルの VoxelParticle 飛散演出（全方位へ高速拡散）
    if (auto voxelManager = engine ? engine->GetVoxelParticleManager() : nullptr) {
        VoxelEmitter p{};
        p.particleType = kSupernovaParticleType; // Explosive
        p.lifeTime = kSupernovaParticleLifeTime;
        p.gravity = 0.0f;                            // 無重力空間を放射状に直進
        p.dispersion = kSupernovaParticleDispersion; // 爆円の拡大に同期した初速拡散
        p.scale = kSupernovaParticleScale;           // 細かな破片スケールを設定
        p.startColor = kSupernovaStartColor;         // 超高輝度HDRシアンホワイト
        p.endColor = kSupernovaEndColor;             // 宇宙に溶ける深青プラズマ煙
        p.dissolveEdgeColor = kSupernovaDissolveEdgeColor;

        // 現在の描画モデル（SkinnedMeshRendererのオフセット含む）と一致する座標・回転・スケールで飛散
        ResolveVoxelModelPath();
        Irufemi::Vector3 explosionPos = deathWorldPos_;
        Irufemi::Vector3 explosionRot = deathWorldRot_;
        Irufemi::Vector3 explosionScale = originalScale_;

        if (auto skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
            Irufemi::Quaternion offsetRot = Irufemi::Math::ToQuaternionFromEuler(skinned->GetLocalOffsetRotation());
            Irufemi::Quaternion combinedRot = Irufemi::Math::Multiply(deathWorldRotQuat_, offsetRot);
            Irufemi::Vector3 rotatedOffset =
                Irufemi::Math::RotateVector(skinned->GetLocalOffsetPosition(), deathWorldRotQuat_);

            explosionPos = Irufemi::Math::Add(deathWorldPos_, rotatedOffset);
            explosionRot = Irufemi::Math::ToEuler(combinedRot);
            const auto& localScale = skinned->GetLocalOffsetScale();
            explosionScale = {originalScale_.x * localScale.x, originalScale_.y * localScale.y,
                              originalScale_.z * localScale.z};
        }

        voxelManager->PlayExplosion(voxelModelPath_, explosionPos, explosionRot, {0.0f, 0.0f, 0.0f}, explosionScale, p,
                                    kVoxelGridResolution);
    }

    // ② 音響レイヤリング: 空間破壊重低音 + ボクセル結晶大破砕音
    SoundHelper::Play(GameSE::ResultImpact, 1.0f, kSupernovaImpactPitch);
    SoundHelper::Play(GameSE::DebrisShatter, 1.0f, kSupernovaDebrisPitch);

    // ④ 大インパルス・カメラ激震 (2.0秒)
    if (cameraShakeComp_) {
        cameraShakeComp_->PlayShakeSeconds(kSupernovaShakeIntensity, kSupernovaShakeDurationSeconds,
                                           kSupernovaShakeFrequency);
    }

    // ⑤ 自機モデルの完全非表示化 ＆ Transformスケール物理0化 ＆ スラスター完全消火
    if (auto mesh = gameObject_->GetComponent<Irufemi::MeshRendererComponent>()) {
        mesh->SetVisible(false);
    } else if (auto skinned = gameObject_->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
        skinned->SetVisible(false);
    }
    if (auto transformComp = gameObject_->GetComponent<Irufemi::TransformComponent>()) {
        transformComp->SetScale({0.0f, 0.0f, 0.0f});
        transformComp->CheckAndComputeMatrix();
    }
    if (auto thrusterComp = gameObject_->GetComponent<PlayerThrusterVisualizerComponent>()) {
        thrusterComp->SetThrusterActive(false);
    }
    auto allEmitters = gameObject_->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>();
    for (auto pe : allEmitters) {
        if (pe) {
            pe->Stop();
        }
    }
    std::function<void(const Irufemi::GameObject&)> disableVfxNodes = [&](const Irufemi::GameObject& node) {
        for (const auto& child : node.GetChildren()) {
            if (!child || child->IsDestroyed()) {
                continue;
            }
            if (child->GetName() == "PlayerThrusterRoot" || child->GetName() == "PlayerVFXRoot") {
                child->SetIsActive(false);
            } else {
                disableVfxNodes(*child);
            }
        }
    };
    disableVfxNodes(*gameObject_);
}

void PlayerDamageVisualizerComponent::UpdateDeathSequence(float dtReal) {
    if (currentDeathState_) {
        currentDeathState_->Update(this, dtReal);
    }
}

void PlayerDamageVisualizerComponent::Update() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    float dtGame = engine->GetGameDeltaTime();
    float dtReal = engine->GetRealDeltaTime();

    // 被弾点滅処理の更新（ゲーム内時間依存）
    if (isFlashing_ && dtGame > 0.0f) {
        flashRemaining_ -= dtGame;
        flashTimer_ += dtGame;

        BaseModel* model = GetTargetModel();
        if (model) {
            if (!colorCached_) {
                originalBaseColor_ = model->GetColor();
                colorCached_ = true;
            }

            if (fmod(flashTimer_, flashInterval_ * 2.0f) < flashInterval_) {
                model->SetColor(flashColor_);
            } else {
                model->SetColor(originalBaseColor_);
            }
        }

        if (flashRemaining_ <= 0.0f) {
            isFlashing_ = false;
            flashRemaining_ = 0.0f;
            if (model && colorCached_) {
                model->SetColor(originalBaseColor_);
            }
        }
    }

    // ハイブリッド被弾リアクション（プロシージャル3関節スプリング）の更新（GetGameDeltaTime基準・時間停止対応）
    UpdateHitReaction(dtGame);

    // 死亡演出ステートマシンの更新（実時間 dtReal 依存）
    UpdateDeathSequence(dtReal);
}
