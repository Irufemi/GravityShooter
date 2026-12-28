#include "Scenes/Title/TitleSceneDirectorComponent.h"
#include <cstdint>
#include "Scenes/Title/State/ITitleLaunchState.h"
#include "Scenes/Title/State/TitleLaunchStateCharge.h"
#include "Scenes/Title/State/TitleLaunchStateAccelerate.h"
#include "Scenes/Title/State/TitleLaunchStateBreak.h"
#include "Scenes/Title/State/TitleLaunchStateAfterglow.h"

#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include "Framework/Component/Audio/AudioSourceComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Camera/CameraComponent.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Renderer/Object/Particle/ParticleObject.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Math/MathFunction.h"
#include "Framework/Component/Effect/VoxelParticleComponent.h"
#include "Framework/Component/Logic/AnimatorComponent.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Input/GameAction.h"
#include "Platform/Input/InputManager.h"
#include <cmath>
#include <algorithm>
#include <functional>
#include <random>
#include <unordered_map>

using namespace Irufemi;

namespace {

// -------------------------------------------------------------------------
// 初期設定・プリロード定数
// -------------------------------------------------------------------------
constexpr float kInitialBgmVolume = 0.70f;
constexpr Irufemi::Vector3Int kDebrisVoxelResolution{3, 3, 3};
constexpr float kInitialThrusterScaleZ = 0.85f;

// -------------------------------------------------------------------------
// アステロイドベルト生成・軌道シミュレーション定数
// -------------------------------------------------------------------------
constexpr const char* kAsteroidModelPath = "resources/model/Debris/Generic/Debris_Generic.obj";
constexpr uint32_t kAsteroidRngSeed = 1337u;
constexpr int32_t kAsteroidCount = 42;
constexpr float kAsteroidDistZMin = 28.0f;
constexpr float kAsteroidDistZMax = 215.0f;
constexpr float kAsteroidZStart = 12.0f;
constexpr float kAsteroidZEnd = 210.0f;
constexpr float kAsteroidZCenterOffset = 120.0f;
constexpr float kAsteroidZJitterRatio = 0.08f;
constexpr float kAsteroidScaleMin = 0.85f;
constexpr float kAsteroidScaleMax = 4.2f;
constexpr float kAsteroidNearZThreshold = 35.0f;
constexpr float kAsteroidNearScaleMin = 1.2f;
constexpr float kAsteroidNearScaleMax = 2.5f;
constexpr float kAsteroidFarZThreshold = 90.0f;
constexpr float kAsteroidFarScaleMultiplier = 1.5f;
constexpr float kAsteroidAxisAsymmetryFactor = 1.5f;
constexpr float kAsteroidTumbleRange = 0.16f;
constexpr float kAsteroidDriftAmpMin = 0.04f;
constexpr float kAsteroidDriftAmpMax = 0.12f;
constexpr float kAsteroidDriftFreqMin = 0.18f;
constexpr float kAsteroidDriftFreqMax = 0.40f;
constexpr float kAsteroidMinRadiusBase = 3.0f;
constexpr float kAsteroidMinRadiusDepthGain = 0.7f;
constexpr float kAsteroidMaxRadiusBase = 5.0f;
constexpr float kAsteroidMaxRadiusDepthGain = 5.5f;
constexpr float kAsteroidEllipseScaleX = 1.55f;
constexpr float kAsteroidEllipseScaleY = 0.75f;
constexpr float kAsteroidSingularityY = 0.52f;
constexpr float kAsteroidOrbitSpeedBase = 0.26f;
constexpr float kAsteroidOrbitSpeedRefDist = 5.5f;
constexpr float kAsteroidOrbitSpeedOffset = 1.8f;
constexpr float kAsteroidOrbitWrapMultiplier = 100.0f;
constexpr float kAsteroidDriftXSubFreq = 0.45f;
constexpr float kAsteroidDriftXSubAmp = 0.35f;
constexpr float kAsteroidDriftYSubFreq = 0.55f;
constexpr float kAsteroidDriftYSubAmp = 0.30f;
constexpr float kAsteroidShockwavePushScale = 2.2f;
constexpr float kAsteroidShockwaveMinLenSq = 0.01f;
constexpr float kAsteroidShockwaveDecayRate = 2.5f;

// -------------------------------------------------------------------------
// 待機アニメーション・ボーン制御定数
// -------------------------------------------------------------------------
constexpr float kMinBoneWeightEpsilon = 0.001f;
constexpr float kIdleFootSwayFreq = 1.6f;
constexpr float kIdleFootSwayAmp = 0.045f;
constexpr float kIdleRightFootSwayScale = 0.8f;
constexpr float kIdleShipHoverFreq = 1.8f;
constexpr float kIdleShipHoverAmp = 0.07f;
constexpr float kIdleShipRollFreq = 1.2f;
constexpr float kIdleShipRollAmp = 0.035f;
constexpr float kIdleShipPitchFreq = 1.5f;
constexpr float kIdleShipPitchAmp = 0.020f;
constexpr float kIdleCameraSwayXFreq = 0.8f;
constexpr float kIdleCameraSwayXAmp = 0.03f;
constexpr float kIdleCameraSwayYFreq = 0.9f;
constexpr float kIdleCameraSwayYAmp = 0.025f;

// -------------------------------------------------------------------------
// 出撃シークエンス・爆散・ポストプロセス定数
// -------------------------------------------------------------------------
constexpr float kBlastMaxZ = 45.0f;
constexpr float kBlastSpeedBase = 3.5f;
constexpr float kBlastSpeedStep = 1.5f;
constexpr size_t kBlastSpeedVariantCount = 3;
constexpr float kBlastVelocityYScale = 0.6f;
constexpr float kBlastVelocityZ = -2.0f;

constexpr uint32_t kEtherealVoxelParticleType = 5; // DebrisExplosive
constexpr float kEtherealVoxelLifeTime = 1.1f;
constexpr float kEtherealVoxelDispersion = 8.5f;
constexpr float kEtherealVoxelScale = 0.35f;
constexpr Irufemi::Vector4 kEtherealVoxelStartColor{4.5f, 4.5f, 5.0f, 1.0f};
constexpr Irufemi::Vector4 kEtherealVoxelEndColor{0.15f, 0.35f, 0.55f, 0.0f};
constexpr Irufemi::Vector4 kEtherealVoxelEdgeColor{8.0f, 8.0f, 10.0f, 1.0f};

constexpr float kDebrisShatterSeVolume = 0.95f;
constexpr float kImpactCameraShakeAmplitude = 0.045f;
constexpr float kImpactCameraShakeFrequency = 22.0f;

constexpr float kQuickSkipMinDelay = 0.25f;
constexpr float kSkipTransitionDuration = 0.35f;
constexpr Irufemi::Vector4 kSkipTransitionColor{0.01f, 0.03f, 0.06f, 1.0f};
constexpr Irufemi::Vector4 kSingularityFadeColor{0.005f, 0.015f, 0.035f, 1.0f};

constexpr Irufemi::Vector2 kSingularityCenter{0.50f, 0.42f};
constexpr float kMinPhaseDuration = 0.001f;
constexpr float kAccelerateVignetteEnd = 0.70f;
constexpr float kAccelerateBlurEnd = 0.016f;
constexpr float kAccelerateChromaEnd = 0.006f;
constexpr float kBreakVignetteEnd = 0.52f;
constexpr float kBreakBlurEnd = 0.032f;
constexpr float kBreakChromaEnd = 0.014f;
constexpr float kLaunchVignetteSoftness = 0.45f;
constexpr int32_t kLaunchRadialBlurSamples = 24;

constexpr float kInitialBestClipZ = 9999.0f;
constexpr float kMinFrontDebrisClipZ = 0.05f;

} // namespace

TitleSceneDirectorComponent::~TitleSceneDirectorComponent() {
    // デストラクタ内ではローカルメモリ解放のみを行い、他コンポーネント探索（GetComponent等）は行わない
    asteroidInstances_.clear();
}

void TitleSceneDirectorComponent::OnDestroy() {
    ChangeState(nullptr);
    StopChargeVoice();
    CleanupLaunchPostProcess();
    CleanupAsteroidBelt();
}

void TitleSceneDirectorComponent::Initialize() {
    if (chargeSePath_.empty()) {
        if (const auto* d = SoundHelper::GetDescriptor(GameSE::LaunchCharge)) {
            chargeSePath_ = d->path;
        }
    }
    if (debrisShatterSePath_.empty()) {
        if (const auto* d = SoundHelper::GetDescriptor(GameSE::DebrisShatter)) {
            debrisShatterSePath_ = d->path;
        }
    }
    if (playerBoostSePath_.empty()) {
        if (const auto* d = SoundHelper::GetDescriptor(GameSE::PlayerBoost)) {
            playerBoostSePath_ = d->path;
        }
    }
    if (gravityWarpSePath_.empty()) {
        if (const auto* d = SoundHelper::GetDescriptor(GameSE::GravityWarp)) {
            gravityWarpSePath_ = d->path;
        }
    }
    isLaunching_ = false;
    launchTimer_ = 0.0f;
    hasTriggeredSceneTransition_ = false;
    hasExplodedDebris_ = false;
    hasTriggeredEtherealVoxel_ = false;
    isMicroFreezing_ = false;
    freezeTimer_ = 0.0f;
    hasTriggeredRelease_ = false;
    isLaunchPostProcessActive_ = false;
    currentLaunchState_ = nullptr;
    currentLaunchStateType_ = LaunchState::Idle;
    stateTimer_ = 0.0f;
    idleTimer_ = 0.0f;
    shockwaveIntensity_ = 0.0f;
    asteroidInstances_.clear();
    initialBgmVolume_ = kInitialBgmVolume;
    currentFootFloatWeight_ = 1.0f;
    hasTransitionedToLaunchPose_ = false;
    hasConfiguredAnimator_ = false;
    thrusterObj_.reset();
    gravityPulseObj_.reset();

    // シーン初期化時点で出撃シークエンスSEおよび白熱クリスタルVoxelプールを先行プリロード（ディスクI/O根絶・ゼロヒッチ保証）
    if (auto engine = GetEngine()) {
        if (auto voxelMgr = engine->GetVoxelParticleManager()) {
            voxelMgr->ReservePool(debrisVoxelModelPath_, kDebrisVoxelResolution, 1);
        }
        if (auto am = engine->GetAudioManager()) {
            if (!chargeSePath_.empty()) {
                am->GetOrLoadSoundByFile(chargeSePath_);
            }
            if (!debrisShatterSePath_.empty()) {
                am->GetOrLoadSoundByFile(debrisShatterSePath_);
            }
            if (!playerBoostSePath_.empty()) {
                am->GetOrLoadSoundByFile(playerBoostSePath_);
            }
            if (!gravityWarpSePath_.empty()) {
                am->GetOrLoadSoundByFile(gravityWarpSePath_);
            }
        }
    }
}

void TitleSceneDirectorComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Thruster Prefab Path", &thrusterEffectPrefabPath_);
    RegisterProperty("Nozzle Offset", &nozzleOffset_);
    RegisterProperty("Idle Animation Path", &idleAnimationPath_);
    RegisterProperty("Launch Animation Path", &launchAnimationPath_);
    RegisterProperty("Launch Anim Offset Rotation", &launchAnimOffsetRotation_);
    RegisterProperty("Idle Foot Offset", &idleFootOffset_);
    RegisterProperty("Idle Toe Offset", &idleToeOffset_);
    RegisterProperty("Charge SE Path", &chargeSePath_);
    RegisterProperty("Debris Shatter SE Path", &debrisShatterSePath_);
    RegisterProperty("Player Boost SE Path", &playerBoostSePath_);
    RegisterProperty("Gravity Warp SE Path", &gravityWarpSePath_);
    RegisterProperty("Transition Duration", &transitionDuration_);
}

Irufemi::TransformComponent* TitleSceneDirectorComponent::GetShipTransform() const {
    if (auto ship = shipObj_.lock()) {
        return ship->GetTransform();
    }
    return nullptr;
}

Irufemi::TransformComponent* TitleSceneDirectorComponent::GetCameraTransform() const {
    if (auto cam = cameraObj_.lock()) {
        return cam->GetTransform();
    }
    return nullptr;
}

Irufemi::CameraComponent* TitleSceneDirectorComponent::GetCameraComponent() const {
    if (auto cam = cameraObj_.lock()) {
        return cam->GetComponent<Irufemi::CameraComponent>();
    }
    return nullptr;
}

TitleCosmicNebulaComponent* TitleSceneDirectorComponent::GetNebulaComponent() const {
    if (auto nebula = nebulaObj_.lock()) {
        return nebula->GetComponent<TitleCosmicNebulaComponent>();
    }
    return nullptr;
}

void TitleSceneDirectorComponent::CacheEntities() {
    auto scene = GetScene();
    if (!scene) {
        return;
    }

    // 自機の取得
    if (shipObj_.expired()) {
        if (auto shipObj = scene->FindGameObject("HeroShip")) {
            shipObj_ = shipObj;
            if (auto t = shipObj->GetTransform()) {
                initialShipPos_ = t->GetPosition();
                initialShipRot_ = t->GetRotation();
                initialShipRotQuat_ = t->GetRotationQuat();
            }
        }
    }

    // 人型キャラクター用 AnimatorComponent の初期セットアップ
    // ※ 飛行時のルートボーン前傾は PlayLayer での1フレーム即スナップを避け、SetLaunchPitchWeight() で滑らかに補間する
    if (!hasConfiguredAnimator_) {
        if (auto shipObj = shipObj_.lock()) {
            if (auto* animator = shipObj->GetComponent<Irufemi::AnimatorComponent>()) {
                if (!launchAnimationPath_.empty()) {
                    animator->SetAnimationRotationOffset(launchAnimationPath_, {0.0f, 0.0f, 0.0f});
                }
                if (!idleAnimationPath_.empty()) {
                    animator->SetAnimationRotationOffset(idleAnimationPath_, {0.0f, 0.0f, 0.0f});
                }
                SetLaunchPitchWeight(0.0f);
                SetIdleFootFloatWeight(1.0f);
                hasConfiguredAnimator_ = true;
            }
        }
    }

    // カメラの取得
    if (cameraObj_.expired()) {
        if (auto camObj = scene->FindGameObject("MainCamera")) {
            cameraObj_ = camObj;
            if (auto t = camObj->GetTransform()) {
                initialCameraPos_ = t->GetPosition();
            }
            if (auto camComp = camObj->GetComponent<Irufemi::CameraComponent>()) {
                initialCameraFov_ = camComp->GetFovAngleY();
            }
        }
    }

    // 遠景アステロイドベルト（スペースデブリ群）のGPUインスタンシング初期化
    if (asteroidInstances_.empty()) {
        SpawnAsteroidBelt();
    }

    // 神秘的な星雲コンポーネントの取得
    if (nebulaObj_.expired()) {
        if (auto myObj = GetGameObject()) {
            if (myObj->GetComponent<TitleCosmicNebulaComponent>()) {
                nebulaObj_ = myObj->shared_from_this();
            }
        }
        if (nebulaObj_.expired()) {
            for (const auto& obj : scene->GetGameObjectsSnapshot()) {
                if (obj && obj->GetComponent<TitleCosmicNebulaComponent>()) {
                    nebulaObj_ = obj;
                    break;
                }
            }
        }
    }

    // 自機スラスターエフェクトのセットアップ（GameScene完全同期）
    SetupThrusterEffect();
}

void TitleSceneDirectorComponent::SpawnAsteroidBelt() {
    if (!asteroidInstances_.empty()) {
        return;
    }

    // GPUインスタンシング用 ModelBatchRendererComponent を取得またはアタッチ
    auto* renderer = GetAsteroidBatchRenderer();
    if (!renderer) {
        if (auto myObj = GetGameObject()) {
            myObj->AddComponent<Irufemi::ModelBatchRendererComponent>();
            renderer = myObj->GetComponent<Irufemi::ModelBatchRendererComponent>();
        }
    }
    if (renderer) {
        // モデルを 1 回だけ安全にロード
        renderer->LoadModel(kAsteroidModelPath);
    }

    // シード固定の疑似乱数生成器（毎回の起動で映画的配置を確定的に再現）
    std::mt19937 rng(kAsteroidRngSeed);
    std::uniform_real_distribution<float> distZ(kAsteroidDistZMin, kAsteroidDistZMax);
    std::uniform_real_distribution<float> distAngle(0.0f, Irufemi::Math::TwoPI);
    std::uniform_real_distribution<float> distScale(kAsteroidScaleMin, kAsteroidScaleMax);
    std::uniform_real_distribution<float> distRot(0.0f, Irufemi::Math::TwoPI);
    std::uniform_real_distribution<float> distTumble(-kAsteroidTumbleRange, kAsteroidTumbleRange);
    std::uniform_real_distribution<float> distAmp(kAsteroidDriftAmpMin, kAsteroidDriftAmpMax);
    std::uniform_real_distribution<float> distFreq(kAsteroidDriftFreqMin, kAsteroidDriftFreqMax);

    asteroidInstances_.reserve(kAsteroidCount);

    for (int32_t i = 0; i < kAsteroidCount; ++i) {
        // Z座標を奥へ均等かつ自然に分散
        float progress = static_cast<float>(i) / static_cast<float>(kAsteroidCount);
        float z = std::lerp(kAsteroidZStart, kAsteroidZEnd, progress) +
                  (distZ(rng) - kAsteroidZCenterOffset) * kAsteroidZJitterRatio;

        // 奥行き z に応じて視野が広がる（円錐・扇状の広がり）
        float depthFactor = std::sqrt(z / kAsteroidZStart);
        float minRadius = kAsteroidMinRadiusBase + depthFactor * kAsteroidMinRadiusDepthGain;
        float maxRadius = kAsteroidMaxRadiusBase + depthFactor * kAsteroidMaxRadiusDepthGain;

        std::uniform_real_distribution<float> distR(minRadius, maxRadius);
        float r = distR(rng);
        float angle = distAngle(rng);

        // 楕円状の広がり（左右に広く、上下はやや引き締めてシネマティックスコープ比に合致）
        float x = std::cos(angle) * r * kAsteroidEllipseScaleX;
        float y = kAsteroidSingularityY + std::sin(angle) * r * kAsteroidEllipseScaleY;

        Irufemi::Vector3 pos{x, y, z};

        // スケール決定（手前はシャープな岩塊、奥の巨石は雄大に巨大化）
        float baseScale = distScale(rng);
        if (z < kAsteroidNearZThreshold) {
            baseScale = std::clamp(baseScale, kAsteroidNearScaleMin, kAsteroidNearScaleMax);
        } else if (z > kAsteroidFarZThreshold) {
            baseScale *= kAsteroidFarScaleMultiplier; // 遥か遠景の小惑星は雄大に巨大化
        }
        // 各軸にわずかな非対称性を持たせてゴツゴツ感を強調
        Irufemi::Vector3 scale{baseScale * (1.0f + (distTumble(rng) * kAsteroidAxisAsymmetryFactor)),
                               baseScale * (1.0f + (distTumble(rng) * kAsteroidAxisAsymmetryFactor)),
                               baseScale * (1.0f + (distTumble(rng) * kAsteroidAxisAsymmetryFactor))};

        // 星雲の流動速度に完全同期した角速度
        float orbitSpeed =
            kAsteroidOrbitSpeedBase * std::sqrt(kAsteroidOrbitSpeedRefDist / (r + kAsteroidOrbitSpeedOffset));

        AsteroidInstanceData ast;
        ast.basePos = pos;
        ast.currentPos = pos;
        ast.rotation = {distRot(rng), distRot(rng), distRot(rng)};
        ast.initialScale = scale;
        ast.currentScale = scale;
        ast.tumbleSpeed = {distTumble(rng), distTumble(rng), distTumble(rng)};
        ast.driftAmp = {distAmp(rng), distAmp(rng), distAmp(rng) * 0.5f};
        ast.driftFreq = {distFreq(rng), distFreq(rng), distFreq(rng)};
        ast.blastVelocity = {0.0f, 0.0f, 0.0f};
        ast.phase = distRot(rng);
        ast.orbitRadius = r;
        ast.orbitAngle = angle;
        ast.orbitSpeed = orbitSpeed;

        asteroidInstances_.push_back(ast);
    }
}

void TitleSceneDirectorComponent::CleanupAsteroidBelt() {
    if (auto* renderer = GetAsteroidBatchRenderer()) {
        renderer->ClearInstances();
    }
    asteroidInstances_.clear();
}

void TitleSceneDirectorComponent::SyncRenderState() {
    if (asteroidInstances_.empty()) {
        SpawnAsteroidBelt();
    }
    if (auto* renderer = GetAsteroidBatchRenderer()) {
        renderer->SyncRenderState();
    }
    RenderAsteroidBelt();
}

void TitleSceneDirectorComponent::RenderAsteroidBelt() {
    auto* renderer = GetAsteroidBatchRenderer();
    if (!renderer) {
        return;
    }

    renderer->ClearInstances();
    for (const auto& ast : asteroidInstances_) {
        Irufemi::Transform t{ast.currentScale, ast.rotation, ast.currentPos};
        renderer->AddInstance(t);
    }
}

Irufemi::ModelBatchRendererComponent* TitleSceneDirectorComponent::GetAsteroidBatchRenderer() const {
    auto myObj = GetGameObject();
    if (!myObj || myObj->IsDestroyed()) {
        return nullptr;
    }
    return myObj->GetComponent<Irufemi::ModelBatchRendererComponent>();
}

void TitleSceneDirectorComponent::SetupThrusterEffect() {
    if (thrusterObj_.lock()) {
        return;
    }
    auto shipObj = shipObj_.lock();
    if (!shipObj) {
        auto scene = GetScene();
        if (!scene) {
            return;
        }
        shipObj = scene->FindGameObject("HeroShip");
        if (!shipObj) {
            return;
        }
        shipObj_ = shipObj;
    }

    // 1. まず HeroShip 配下（PlayerVFXRoot -> PlayerThrusterRoot /
    // GravityCastPulseRoot）に事前アタッチ済みの常駐リグを再帰探索
    std::shared_ptr<Irufemi::GameObject> thruster = nullptr;
    std::function<void(const Irufemi::GameObject&)> findVfxNodes = [&](const Irufemi::GameObject& node) {
        for (const auto& child : node.GetChildren()) {
            if (!child || child->IsDestroyed()) {
                continue;
            }
            if (!thruster && (child->GetName() == "PlayerThrusterRoot" ||
                              child->GetSourcePrefabPath().find("player_gravity_aura_effect") != std::string::npos)) {
                thruster = child;
            }
            if (gravityPulseObj_.expired() &&
                (child->GetName() == "GravityCastPulseRoot" ||
                 child->GetSourcePrefabPath().find("player_gravity_cast_pulse") != std::string::npos)) {
                gravityPulseObj_ = child;
            }
            findVfxNodes(*child);
        }
    };
    findVfxNodes(*shipObj);

    // 2. 事前アタッチが無いシーンのみフォールバック動的生成
    if (!thruster) {
        thruster = shipObj->Instantiate(thrusterEffectPrefabPath_, nozzleOffset_, true);
        if (thruster) {
            thruster->SetIsSerializable(false); // シーン保存時の汚染防止
            thruster->SetHideInHierarchy(true);
        }
    }

    if (thruster) {
        thrusterObj_ = thruster;
        currentThrusterScaleZ_ = kInitialThrusterScaleZ;
        targetThrusterScaleZ_ = kInitialThrusterScaleZ;

        // タイトル画面で確実に反重力オーラ粒子を点火
        auto emitters = thruster->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>();
        for (auto pe : emitters) {
            if (pe) {
                pe->Restart(false);
            }
        }
    }
}

void TitleSceneDirectorComponent::SetIdleFootFloatWeight(float weight) {
    currentFootFloatWeight_ = std::clamp(weight, 0.0f, 1.0f);
    auto shipObj = shipObj_.lock();
    if (!shipObj) {
        return;
    }
    auto* animator = shipObj->GetComponent<Irufemi::AnimatorComponent>();
    if (!animator) {
        return;
    }

    if (currentFootFloatWeight_ <= kMinBoneWeightEpsilon) {
        animator->ClearBoneRotationOffset("mixamorig:LeftFoot");
        animator->ClearBoneRotationOffset("mixamorig:RightFoot");
        animator->ClearBoneRotationOffset("mixamorig:LeftToeBase");
        animator->ClearBoneRotationOffset("mixamorig:RightToeBase");
        return;
    }

    // 待機中の無重力呼吸に合わせて足首をわずかに揺らす（自然な浮遊感）
    const float sway = std::sin(idleTimer_ * kIdleFootSwayFreq) * kIdleFootSwayAmp * currentFootFloatWeight_;
    const Irufemi::Vector3 leftFootEuler{idleFootOffset_.x * currentFootFloatWeight_ + sway,
                                         idleFootOffset_.y * currentFootFloatWeight_,
                                         idleFootOffset_.z * currentFootFloatWeight_};
    const Irufemi::Vector3 rightFootEuler{idleFootOffset_.x * currentFootFloatWeight_ - sway * kIdleRightFootSwayScale,
                                          -idleFootOffset_.y * currentFootFloatWeight_,
                                          -idleFootOffset_.z * currentFootFloatWeight_};
    const Irufemi::Vector3 toeEuler{idleToeOffset_.x * currentFootFloatWeight_,
                                    idleToeOffset_.y * currentFootFloatWeight_,
                                    idleToeOffset_.z * currentFootFloatWeight_};

    animator->SetBoneRotationOffset("mixamorig:LeftFoot", Irufemi::Math::ToQuaternionFromEuler(leftFootEuler));
    animator->SetBoneRotationOffset("mixamorig:RightFoot", Irufemi::Math::ToQuaternionFromEuler(rightFootEuler));
    animator->SetBoneRotationOffset("mixamorig:LeftToeBase", Irufemi::Math::ToQuaternionFromEuler(toeEuler));
    animator->SetBoneRotationOffset("mixamorig:RightToeBase", Irufemi::Math::ToQuaternionFromEuler(toeEuler));
}

void TitleSceneDirectorComponent::TransitionToLaunchPose(float fadeDuration) {
    if (hasTransitionedToLaunchPose_ || launchAnimationPath_.empty()) {
        return;
    }
    auto shipObj = shipObj_.lock();
    if (!shipObj) {
        return;
    }
    if (auto* animator = shipObj->GetComponent<Irufemi::AnimatorComponent>()) {
        // ルートボーン回転は1フレームスナップを防ぎ、SetLaunchPitchWeight() 側でクロスフェードと同期補間する
        animator->SetAnimationRotationOffset(launchAnimationPath_, {0.0f, 0.0f, 0.0f});
        animator->PlayLayer(0, launchAnimationPath_, true, fadeDuration, 0.0f, 1.0f);
        hasTransitionedToLaunchPose_ = true;
    }
}

void TitleSceneDirectorComponent::SetLaunchPitchWeight(float weight) {
    const float w = std::clamp(weight, 0.0f, 1.0f);
    auto shipObj = shipObj_.lock();
    if (!shipObj) {
        return;
    }
    auto* animator = shipObj->GetComponent<Irufemi::AnimatorComponent>();
    if (!animator) {
        return;
    }

    const std::string& rootBone = animator->GetRootBoneName();
    if (rootBone.empty()) {
        return;
    }

    if (w <= kMinBoneWeightEpsilon) {
        animator->ClearBoneRotationOffset(rootBone);
        return;
    }

    const Irufemi::Vector3 euler{launchAnimOffsetRotation_.x * w, launchAnimOffsetRotation_.y * w,
                                 launchAnimOffsetRotation_.z * w};
    animator->SetBoneRotationOffset(rootBone, Irufemi::Math::ToQuaternionFromEuler(euler));
}

void TitleSceneDirectorComponent::TriggerShipGravityPulse() {
    auto shipObj = shipObj_.lock();
    auto pulseRoot = gravityPulseObj_.lock();
    if (!shipObj || !pulseRoot || pulseRoot->IsDestroyed()) {
        return;
    }

    if (auto* skinned = shipObj->GetComponent<Irufemi::SkinnedMeshRendererComponent>()) {
        if (auto handWorldPos = skinned->GetBoneWorldPosition("mixamorig:RightHand")) {
            if (auto* pulseTransform = pulseRoot->GetTransform()) {
                Irufemi::Vector3 localPos = *handWorldPos;
                if (auto parentObj = pulseRoot->GetParent()) {
                    if (auto* parentTransform = parentObj->GetTransform()) {
                        Irufemi::Matrix4x4 invParentWorld = Irufemi::Math::Inverse(parentTransform->GetWorldMatrix());
                        localPos = Irufemi::Math::Transform(*handWorldPos, invParentWorld);
                    }
                }
                pulseTransform->SetPosition(localPos);
                pulseTransform->CheckAndComputeMatrix();
            }
        }
    }

    pulseRoot->SetIsActive(true);
    for (auto* pe : pulseRoot->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>()) {
        if (pe) {
            pe->Restart(false);
        }
    }
}

void TitleSceneDirectorComponent::TriggerDebrisExplosion() {
    if (hasExplodedDebris_) {
        return;
    }
    hasExplodedDebris_ = true;

    // 手前の小惑星にスラスター点火の衝撃波による外向き速度を付与
    for (size_t i = 0; i < asteroidInstances_.size(); ++i) {
        auto& ast = asteroidInstances_[i];
        if (ast.currentPos.z < kBlastMaxZ) {
            float angle = static_cast<float>(i) * Irufemi::Math::PIDiv4;
            float outwardSpeed = kBlastSpeedBase + static_cast<float>(i % kBlastSpeedVariantCount) * kBlastSpeedStep;
            ast.blastVelocity = Irufemi::Vector3{
                std::cos(angle) * outwardSpeed, std::sin(angle) * outwardSpeed * kBlastVelocityYScale, kBlastVelocityZ};
        }
    }
}

void TitleSceneDirectorComponent::OnImpactRelease() {
    if (hasTriggeredRelease_) {
        return;
    }
    hasTriggeredRelease_ = true;
    isMicroFreezing_ = false;

    // 1. 先頭スロット（手前配置）の小惑星1基を「白熱クリスタルVoxel」として星屑のように儚く散華
    if (!hasTriggeredEtherealVoxel_ && !asteroidInstances_.empty()) {
        hasTriggeredEtherealVoxel_ = true;
        auto& ast = asteroidInstances_[0]; // 先頭スロットの小惑星

        if (auto engine = GetEngine()) {
            if (auto voxelMgr = engine->GetVoxelParticleManager()) {
                Irufemi::VoxelEmitter p{};
                p.particleType = kEtherealVoxelParticleType;
                p.lifeTime = kEtherealVoxelLifeTime;
                p.gravity = 1.0f; // 宇宙空間の微弱重力
                p.dispersion = kEtherealVoxelDispersion;
                p.scale = {kEtherealVoxelScale, kEtherealVoxelScale, kEtherealVoxelScale};
                p.startColor = kEtherealVoxelStartColor;
                p.endColor = kEtherealVoxelEndColor;
                p.dissolveEdgeColor = kEtherealVoxelEdgeColor;

                voxelMgr->PlayExplosion(debrisVoxelModelPath_, ast.currentPos, Irufemi::Vector3{0.0f, 0.0f, 0.0f},
                                        ast.rotation, ast.currentScale, p, kDebrisVoxelResolution);
            }
        }
        // 破砕した小惑星は非表示化（極小スケールへ）
        ast.currentScale = {0.0f, 0.0f, 0.0f};
    }

    // 2. 残りの小惑星群（41基）は既存通り優雅に宇宙へスライド流出（Afterglowの美しさを完全維持）
    TriggerDebrisExplosion();

    // 3. 多重レイヤーSEを同時再生（登録プロパティ変数を参照）
    if (auto engine = GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            // A: 爆砕重低音
            if (!debrisShatterSePath_.empty()) {
                const auto* fb = SoundHelper::GetDescriptor(GameSE::MenuDecide);
                std::string fallback = fb ? fb->path : "";
                am->PlayByFile(debrisShatterSePath_, kDebrisShatterSeVolume, 1.0f, AudioCategory::SE, fallback);
            }
            // B: 推進点火・ドップラー遠ざかり音
            if (!playerBoostSePath_.empty()) {
                am->PlayByFile(playerBoostSePath_, 1.0f, 1.0f, AudioCategory::SE);
            }
        }
    }

    // 3. カメラの大激震シェイク発火
    if (auto camObj = cameraObj_.lock()) {
        if (auto shake = camObj->GetComponent<Irufemi::CameraShakeComponent>()) {
            shake->PlayShakeSeconds(kImpactCameraShakeAmplitude, kDurationAccelerate, kImpactCameraShakeFrequency);
        }
    }
}

void TitleSceneDirectorComponent::Update() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    float deltaTime = engine->GetDeltaTime();
    if (deltaTime <= 0.0f) {
        return;
    }

    CacheEntities();

    if (!isLaunching_) {
        UpdateIdling(deltaTime);
    } else {
        UpdateLaunchSequence(deltaTime);
    }

    // 毎フレーム GPU インスタンシングで 42基の小惑星を一括描画
    RenderAsteroidBelt();
}

void TitleSceneDirectorComponent::UpdateIdling(float deltaTime) {
    // 1. アステロイドベルト（スペースデブリ群）の星雲同期スワール公転 ＆ 3軸自転
    UpdateAsteroidSimulation(deltaTime);

    auto shipTransform = GetShipTransform();
    auto cameraTransform = GetCameraTransform();

    // 2. 自機のホバリング浮遊（上下微動 + クォータニオン基準のロール/ピッチ揺らぎ：180°向きでも象限反転しない）
    if (shipTransform) {
        float hoverY = initialShipPos_.y + std::sin(idleTimer_ * kIdleShipHoverFreq) * kIdleShipHoverAmp;
        float rollDelta = std::sin(idleTimer_ * kIdleShipRollFreq) * kIdleShipRollAmp;
        float pitchDelta = std::cos(idleTimer_ * kIdleShipPitchFreq) * kIdleShipPitchAmp;
        Irufemi::Quaternion swayQuat = Irufemi::Math::ToQuaternionFromEuler({pitchDelta, 0.0f, rollDelta});

        shipTransform->SetPosition({initialShipPos_.x, hoverY, initialShipPos_.z});
        shipTransform->SetRotationQuat(Irufemi::Math::Multiply(initialShipRotQuat_, swayQuat));
    }

    // 3. カメラの呼吸揺れ
    if (cameraTransform) {
        float swayX = initialCameraPos_.x + std::sin(idleTimer_ * kIdleCameraSwayXFreq) * kIdleCameraSwayXAmp;
        float swayY = initialCameraPos_.y + std::cos(idleTimer_ * kIdleCameraSwayYFreq) * kIdleCameraSwayYAmp;
        cameraTransform->SetPosition({swayX, swayY, initialCameraPos_.z});
    }

    // 4. 無重力浮遊の足首微動
    (void)deltaTime;
    SetIdleFootFloatWeight(1.0f);
}

void TitleSceneDirectorComponent::UpdateAsteroidSimulation(float deltaTime) {
    idleTimer_ += deltaTime;

    // アステロイドベルト（スペースデブリ群）の星雲同期スワール公転 ＆ 3軸自転
    for (auto& ast : asteroidInstances_) {
        // 既にスラスター爆風（Blast Velocity）で吹き飛ばされている小惑星は公転更新から除外
        if (ast.blastVelocity.x != 0.0f || ast.blastVelocity.y != 0.0f || ast.blastVelocity.z != 0.0f) {
            continue;
        }

        // 差動公転角の更新（星雲の反時計回り渦流に同期して緩やかに公転）
        ast.orbitAngle += ast.orbitSpeed * deltaTime;
        constexpr float kOrbitAngleWrap = Irufemi::Math::TwoPI * kAsteroidOrbitWrapMultiplier;
        if (ast.orbitAngle > kOrbitAngleWrap) {
            ast.orbitAngle -= kOrbitAngleWrap;
        }

        // 楕円軌道（シネマティックスコープ比）
        float orbitX = std::cos(ast.orbitAngle) * ast.orbitRadius * kAsteroidEllipseScaleX;
        float orbitY = kAsteroidSingularityY + std::sin(ast.orbitAngle) * ast.orbitRadius * kAsteroidEllipseScaleY;

        // 微小な宇宙波打ち（深宇宙の揺らぎ）
        float timeVal = idleTimer_ + ast.phase;
        float driftX =
            std::sin(timeVal * ast.driftFreq.x) * ast.driftAmp.x +
            std::cos(timeVal * ast.driftFreq.x * kAsteroidDriftXSubFreq) * (ast.driftAmp.x * kAsteroidDriftXSubAmp);
        float driftY =
            std::cos(timeVal * ast.driftFreq.y) * ast.driftAmp.y +
            std::sin(timeVal * ast.driftFreq.y * kAsteroidDriftYSubFreq) * (ast.driftAmp.y * kAsteroidDriftYSubAmp);
        float driftZ = std::sin(timeVal * ast.driftFreq.z) * ast.driftAmp.z;

        ast.currentPos = Irufemi::Vector3{orbitX + driftX, orbitY + driftY, ast.basePos.z + driftZ};

        // 重力パルス衝撃波による外向きラジアル押し出し変位
        if (shockwaveIntensity_ > 0.0f) {
            float push = shockwaveIntensity_ * kAsteroidShockwavePushScale;
            Irufemi::Vector3 dir = {ast.currentPos.x, ast.currentPos.y - kAsteroidSingularityY, 0.0f};
            float lenSq = dir.LengthSquared();
            if (lenSq > kAsteroidShockwaveMinLenSq) {
                float invLen = 1.0f / std::sqrt(lenSq);
                ast.currentPos.x += dir.x * invLen * push;
                ast.currentPos.y += dir.y * invLen * push * 0.5f;
            }
        }

        // 斜め3軸の重厚な自転（タンブリング）
        ast.rotation.x += deltaTime * ast.tumbleSpeed.x;
        ast.rotation.y += deltaTime * ast.tumbleSpeed.y;
        ast.rotation.z += deltaTime * ast.tumbleSpeed.z;
    }

    // 衝撃波強度の毎フレーム指数的減衰
    if (shockwaveIntensity_ > 0.0f) {
        shockwaveIntensity_ = (std::max)(0.0f, shockwaveIntensity_ - deltaTime * kAsteroidShockwaveDecayRate);
    }
}

void TitleSceneDirectorComponent::StartLaunchSequence() {
    if (isLaunching_) {
        return;
    }

    isLaunching_ = true;
    launchTimer_ = 0.0f;
    hasTriggeredSceneTransition_ = false;
    hasExplodedDebris_ = false;

    // State パターン: [Phase 1: 蓄勢 (Charge)] へ突入
    ChangeState(std::make_unique<TitleLaunchStateCharge>());
}

void TitleSceneDirectorComponent::SkipLaunchSequence() {
    if (hasTriggeredSceneTransition_) {
        return;
    }

    // 現在のステートを終了し、次フレーム以降のポストプロセス再有効化を防止
    // （isLaunching_ は維持し、フェード遷移中の待機状態スナップバックを防ぐ）
    ChangeState(nullptr);
    CleanupLaunchPostProcess();
    hasTriggeredSceneTransition_ = true;
    if (auto engine = GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            am->StopCategory(AudioCategory::SE);
        }
        if (auto sm = engine->GetSceneManager()) {
            // 世界観に合致した重力シアンブラックで空間を吸い込み暗転
            sm->TransitionTo(nextSceneName_, Irufemi::SceneTransition::Type::RadialBlur, kSkipTransitionDuration,
                             EaseType::EaseInQuad, kSkipTransitionColor);
        }
    }
}

void TitleSceneDirectorComponent::ChangeState(std::unique_ptr<ITitleLaunchState> newState) {
    if (currentLaunchState_) {
        currentLaunchState_->Exit(this);
    }
    currentLaunchState_ = std::move(newState);
    stateTimer_ = 0.0f;
    if (currentLaunchState_) {
        currentLaunchStateType_ = static_cast<LaunchState>(currentLaunchState_->GetStateType());
        currentLaunchState_->Enter(this);
    } else {
        currentLaunchStateType_ = LaunchState::Idle;
    }
}

void TitleSceneDirectorComponent::ChangeState(LaunchState newState) {
    using StateCreator = std::unique_ptr<ITitleLaunchState> (*)();
    static const std::unordered_map<LaunchState, StateCreator> kLaunchStateFactory = {
        {LaunchState::Charge,
         []() -> std::unique_ptr<ITitleLaunchState> { return std::make_unique<TitleLaunchStateCharge>(); }},
        {LaunchState::Accelerate,
         []() -> std::unique_ptr<ITitleLaunchState> { return std::make_unique<TitleLaunchStateAccelerate>(); }},
        {LaunchState::Break,
         []() -> std::unique_ptr<ITitleLaunchState> { return std::make_unique<TitleLaunchStateBreak>(); }},
        {LaunchState::Afterglow,
         []() -> std::unique_ptr<ITitleLaunchState> { return std::make_unique<TitleLaunchStateAfterglow>(); }},
    };

    if (auto it = kLaunchStateFactory.find(newState); it != kLaunchStateFactory.end()) {
        ChangeState(it->second());
    } else {
        ChangeState(nullptr);
    }
}

TitleSceneDirectorComponent::LaunchState TitleSceneDirectorComponent::GetLaunchState() const {
    if (currentLaunchState_) {
        return static_cast<LaunchState>(currentLaunchState_->GetStateType());
    }
    return currentLaunchStateType_;
}

void TitleSceneDirectorComponent::TriggerSceneTransition(float fadeDuration) {
    if (hasTriggeredSceneTransition_) {
        return;
    }
    hasTriggeredSceneTransition_ = true;
    float duration = (fadeDuration > 0.0f) ? fadeDuration : transitionDuration_;
    if (auto engine = GetEngine()) {
        if (auto sm = engine->GetSceneManager()) {
            // 深遠な特異点ブラック（Fade）でスッと暗転・明転させ、インゲーム側の突入演出とのエフェクト二重重複を完全排除
            sm->TransitionTo(nextSceneName_, Irufemi::SceneTransition::Type::Fade, duration, EaseType::EaseInOutQuad,
                             kSingularityFadeColor);
        }
    }
}

void TitleSceneDirectorComponent::UpdateLaunchSequence(float deltaTime) {
    launchTimer_ += deltaTime;

    // プレイヤーによるクイック・スキップ判定（出撃開始から一定時間後、決定キーまたはクリックで即フェード突入）
    if (launchTimer_ > kQuickSkipMinDelay && !hasTriggeredSceneTransition_) {
        if (auto engine = GetEngine()) {
            if (auto input = engine->GetInputManager()) {
                if (InputHelper::IsActionPressed(input, GameAction::UI_Submit) || input->IsCursorActionPressed()) {
                    SkipLaunchSequence();
                    return;
                }
            }
        }
    }

    // 小惑星シミュレーションの継続（爆散していない小惑星の自然な宇宙漂流を維持）
    UpdateAsteroidSimulation(deltaTime);

    // Stateパターン更新（多態性呼び出し）
    stateTimer_ += deltaTime;
    if (currentLaunchState_) {
        currentLaunchState_->Update(this, deltaTime);
    }

    // 出撃加速・離脱時の動的シネマティック・ポストプロセス更新
    UpdateLaunchPostProcess(deltaTime);
}

void TitleSceneDirectorComponent::UpdateLaunchPostProcess(float deltaTime) {
    (void)deltaTime;
    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    auto ppm = engine->GetPostProcessManager();
    if (!ppm) {
        return;
    }

    // Phase 1 (Charge) または Idle 中、出撃未開始時は適用しない
    if (!isLaunching_ || currentLaunchStateType_ == LaunchState::Idle ||
        currentLaunchStateType_ == LaunchState::Charge) {
        CleanupLaunchPostProcess();
        return;
    }

    // 大手ゲームエンジンのプラクティス：2DメニューUI（フェード消滅中）を汚染せず、3D空間と星雲にのみ適用
    // Layer::PreUI でエフェクトスタックに安全に登録（初回フレームでのみ登録）
    if (!isLaunchPostProcessActive_) {
        ppm->AddActiveMode(PostProcessMode::Vignette, PostProcessManager::Layer::PreUI);
        ppm->AddActiveMode(PostProcessMode::RadialBlur, PostProcessManager::Layer::PreUI);
        ppm->AddActiveMode(PostProcessMode::ChromaticAberration, PostProcessManager::Layer::PreUI);
        isLaunchPostProcessActive_ = true;
    }

    // タイムライン連動アニメーションの目標値
    float targetBlurWidth = 0.0f;
    float targetVignetteRadius = 1.0f;
    float targetChroma = 0.0f;

    if (currentLaunchStateType_ == LaunchState::Accelerate) {
        // [Phase 2: 咆哮・点火急加速]
        // 臨界蓄圧（マイクロフリーズ）中は身震いのみとし、光学的歪みは保留
        float effectiveTimer = (std::max)(0.0f, stateTimer_ - kDurationFreeze);
        float duration = (std::max)(kMinPhaseDuration, kDurationAccelerate - kDurationFreeze);
        float p = std::clamp(effectiveTimer / duration, 0.0f, 1.0f);

        // 自機の超推力急加速曲線（4次急加速）に自然に呼応する3次イーズイン
        float curve = p * p * p;

        // トンネル視野狭窄: 外周から徐々に重力シアンブラックの暗がりが絞り込まれる
        targetVignetteRadius = std::lerp(1.00f, kAccelerateVignetteEnd, curve);

        // 特異点ラジアルブラー: 自機の推進力に合わせて外周の星雲がじわじわと流れる
        targetBlurWidth = std::lerp(0.0f, kAccelerateBlurEnd, curve);

        // 速度ドップラー色収差: わずかなレンズ周辺赤方偏移
        targetChroma = std::lerp(0.0f, kAccelerateChromaEnd, curve);

    } else if (currentLaunchStateType_ == LaunchState::Break) {
        // [Phase 3: 突破・超光速ダイブ]
        float p = std::clamp(stateTimer_ / (std::max)(kMinPhaseDuration, kDurationBreak), 0.0f, 1.0f);

        // 超光速の極点へ向けてサインカーブで滑らかに飽和
        float curve = std::sin(p * Irufemi::Math::PIDiv2);

        // トンネル最深部: 事象の地平線トンネルに飛び込む
        targetVignetteRadius = std::lerp(kAccelerateVignetteEnd, kBreakVignetteEnd, curve);

        // ラジアルブラー最大ピーク
        targetBlurWidth = std::lerp(kAccelerateBlurEnd, kBreakBlurEnd, curve);

        // レンズ色収差ピーク
        targetChroma = std::lerp(kAccelerateChromaEnd, kBreakChromaEnd, curve);

    } else if (currentLaunchStateType_ == LaunchState::Afterglow) {
        // [Phase 4: 余韻・自機消失後]
        targetVignetteRadius = kBreakVignetteEnd;
        targetBlurWidth = kBreakBlurEnd;
        targetChroma = kBreakChromaEnd;
    }

    // --- 各ポストプロセスパラメータの安全な適用 ---
    // 1. トンネル視野狭窄 (Vignette): 深遠な重力シアンブラックで外周を包み込み、中央の特異点へ視線を誘導
    auto& vig = ppm->EditVignetteParams();
    vig.color = kSingularityFadeColor;
    vig.radius = targetVignetteRadius;
    vig.softness = kLaunchVignetteSoftness;

    // 2. 特異点ラジアルブラー (RadialBlur): 特異点に向けて周辺星雲を吸い込み歪曲
    auto& rb = ppm->EditRadialBlurParams();
    rb.center = kSingularityCenter;
    rb.blurWidth = targetBlurWidth;
    rb.numSamples = kLaunchRadialBlurSamples;

    // 3. 光学的赤方偏移 (ChromaticAberration): 超光速突破に伴う繊細な波長ズレ
    auto& ca = ppm->EditChromaticAberrationParams();
    ca.intensity = targetChroma;
}

void TitleSceneDirectorComponent::CleanupLaunchPostProcess() {
    if (auto nebulaComp = GetNebulaComponent()) {
        nebulaComp->SetCollapseProgress(0.0f);
        nebulaComp->SetSwirlMultiplier(1.0f);
    }

    if (isLaunchPostProcessActive_) {
        if (auto engine = GetEngine()) {
            if (auto ppm = engine->GetPostProcessManager()) {
                ppm->RemoveActiveMode(PostProcessMode::Vignette);
                ppm->RemoveActiveMode(PostProcessMode::RadialBlur);
                ppm->RemoveActiveMode(PostProcessMode::ChromaticAberration);

                // パラメータを安全にデフォルト初期化
                auto& rb = ppm->EditRadialBlurParams();
                rb.blurWidth = 0.0f;
                auto& vig = ppm->EditVignetteParams();
                vig.radius = 1.0f;
                auto& ca = ppm->EditChromaticAberrationParams();
                ca.intensity = 0.0f;
            }
        }
        isLaunchPostProcessActive_ = false;
    }
}

bool TitleSceneDirectorComponent::GetClosestFrontDebrisScreenPos(Irufemi::Vector2& outUIPos) const {
    auto cameraComp = GetCameraComponent();
    if (!cameraComp) {
        return false;
    }
    auto camera = cameraComp->GetCamera();
    if (!camera) {
        return false;
    }

    Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();
    float bestZ = kInitialBestClipZ;
    bool found = false;

    for (const auto& ast : asteroidInstances_) {
        // 破砕済み（非表示）の小惑星は除外
        if (ast.currentScale.x <= 0.0f) {
            continue;
        }

        Irufemi::Vector3 clipPos = Irufemi::Math::Transform(ast.currentPos, viewProj);

        // 画面手前かつクリップ空間の画面内にあるもののみ対象
        if (clipPos.z > kMinFrontDebrisClipZ && clipPos.z < 1.0f && std::abs(clipPos.x) <= 1.0f &&
            std::abs(clipPos.y) <= 1.0f) {
            // より手前（カメラに近いもの）を優先
            if (clipPos.z < bestZ) {
                bestZ = clipPos.z;
                float screenX = (clipPos.x + 1.0f) * 0.5f * camera->GetViewportWidth();
                float screenY = (1.0f - clipPos.y) * 0.5f * camera->GetViewportHeight();
                outUIPos = camera->ScreenToUIPosition({screenX, screenY});
                found = true;
            }
        }
    }
    return found;
}

void TitleSceneDirectorComponent::TriggerGravitationalShockwave(float power) {
    shockwaveIntensity_ = (std::max)(shockwaveIntensity_, power);
}

void TitleSceneDirectorComponent::StopChargeVoice() {
    if (auto engine = GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            am->Stop(chargeVoiceInstance_);
        }
    }
}
