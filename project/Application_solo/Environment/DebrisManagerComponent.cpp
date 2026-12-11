#include "Environment/DebrisManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h"
#include "Framework/Utility/ConsoleCommandSystem.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Framework/Scene/SceneSerializer.h"
#include "Framework/Scene/BaseScene.h"
#include "Environment/DebrisComponent.h"
#include "Combat/IDamageable.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Core/Math/Random/Random.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Framework/Component/Renderer/PrimitiveRendererComponent.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Renderer/Object/3D/Primitive/Primitive3DObject.h"
#include "Core/Type/PrimitiveType.h"
#include "Renderer/Pipeline/PSOManager.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Player/TargetableComponent.h"
#include "Player/GravityPlayerComponent.h"
#include <cmath>
#include <fstream>
#include "Core/Utility/Log.h"
#include "Core/Utility/ContainerUtility.h"
#include "Core/Utility/JsonUtility.h"
#include "Core/Utility/ErrorUtility.h"
#include <iostream>
#include <algorithm>
#include "Effects/EffectManagerComponent.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "Core/Math/MathFunction.h"
#include "Audio/SoundHelper.h"

DebrisManagerComponent::~DebrisManagerComponent() {
    Irufemi::ConsoleCommandSystem::UnregisterCommand("spawn_debris");
    Irufemi::ConsoleCommandSystem::UnregisterCommand("clear_debris");
}

void DebrisManagerComponent::OnDestroy() {
    ResetAllCaptureRipples();
    captureRipplePool_.clear();
    Irufemi::ConsoleCommandSystem::UnregisterCommand("spawn_debris");
    Irufemi::ConsoleCommandSystem::UnregisterCommand("clear_debris");
}

void DebrisManagerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Debris Pull Speed", &debrisPullSpeed_);
    RegisterProperty("Debris Throw Speed", &debrisThrowSpeed_);
    RegisterProperty("Debris Orbit Speed", &debrisOrbitSpeed_);
    RegisterProperty("Debris Orbit Radius", &debrisOrbitRadius_);
    RegisterProperty("Debris Damage (Boss)", &debrisDamage_);
    RegisterProperty("Debris Damage (Enemy)", &debrisEnemyDamage_);
    RegisterProperty("Debris Pull Y Offset", &debrisPullYOffset_);
    RegisterProperty("Camera Shake Intensity", &cameraShakeIntensity_);
    RegisterProperty("Camera Shake Duration(Frames)", &cameraShakeDurationFrames_);
    RegisterProperty("Player Aura Color", &playerAuraColor_);
    RegisterProperty("Boss Aura Color", &bossAuraColor_);
    RegisterProperty("Idle Aura Color", &idleAuraColor_);
    RegisterPropertyRange("Idle Debris Saturation", &idleDebrisSaturation_, 0.0f, 2.0f);
    RegisterPropertyRange("Active Debris Saturation", &activeDebrisSaturation_, 0.0f, 2.0f);
    RegisterProperty("Catch Distance Sq", &catchDistanceSq_);
    RegisterProperty("Boss Shield Radius", &bossShieldRadius_);

    RegisterProperty("Debris Base Scale", &debrisBaseScale_);
    RegisterProperty("Debris Collider Radius", &colliderRadius_);
    RegisterProperty("Debris Aura Scale", &auraScale_);
    RegisterProperty("Max Throw Distance", &maxThrowDistance_);

    RegisterPropertyRange("Orbit Scale Multiplier", &orbitScaleMultiplier_, 0.2f, 1.0f);
    RegisterPropertyRange("Thrown Scale Multiplier", &thrownScaleMultiplier_, 0.5f, 1.5f);
    RegisterPropertyRange("Orbit Aura Scale Ratio", &orbitAuraScaleRatio_, 0.3f, 1.5f);
    RegisterPropertyRange("Orbit Back Z Scale", &orbitBackZScale_, 0.25f, 1.0f);
    RegisterPropertyRange("Capture Ripple Radius", &captureRippleWorldRadius_, 0.5f, 6.0f);
    RegisterPropertyRange("Capture Ripple Duration", &captureRippleDuration_, 0.1f, 1.0f);
    RegisterPropertyRange("Capture Ripple Intensity", &captureRippleIntensity_, 0.01f, 0.3f);

    RegisterProperty("Auto Supply Enabled", &autoSupplyEnabled_);
    RegisterProperty("Target Field Count", &targetFieldCount_);
    RegisterProperty("Supply Check Interval", &supplyCheckInterval_);
    RegisterProperty("Recycle Behind Distance", &recycleBehindDistance_);
}

void DebrisManagerComponent::Initialize() {
    std::string configPath = "resources/GameData/DebrisPalette.json";
    nlohmann::json j;
    bool loaded = Irufemi::JsonUtility::LoadFromFile(configPath, j);
    IRUFEMI_ASSERT_MSG(loaded, "Failed to load DebrisPalette.json: Configuration file is missing or corrupted!");
    if (!loaded) {
        Irufemi::Log::OutPutLog(std::cerr, "Failed to load DebrisPalette.json\n");
        return;
    }

    // DebrisPalette.json からガレキバリエーション定義をデータ駆動で読み込み、
    // モデル種別ごとに「バッチ描画（ModelBatchRenderer）」＋「仮想/実体2層管理（VirtualEntityManager）」を1対1で構築する。
    // （GPUインスタンシング / ExecuteIndirect がモデル単位でバッチを組むため、種類ごとにマネージャを分けている）
    const auto& variationsJson = j["variations"];
    int varIndex = 0;
    for (const auto& v : variationsJson) {
        DebrisVariation var;
        var.id = v["id"].get<std::string>();
        var.modelPath = v["modelPath"].get<std::string>();
        var.maxVirtualCount = v["maxVirtualCount"].get<int>();
        var.maxPoolSize = v["maxPoolSize"].get<int>();
        var.spawnWeight = v["spawnWeight"].get<int>();

        var.poolObject = std::make_shared<Irufemi::GameObject>("DebrisPool_" + var.id);

        auto batchRenderer = var.poolObject->AddComponent<Irufemi::ModelBatchRendererComponent>();
        batchRenderer->LoadModel(var.modelPath);

        var.virtualManager = var.poolObject->AddComponent<Irufemi::VirtualEntityManagerComponent>().get();

        // ObjectPool が実体スロットを初回生成するときだけ呼ばれるファクトリ関数。
        // プレイ中の AddComponent / 動的メモリ確保を避けるため、必要コンポーネントとオーラ子オブジェクトを
        // 最初から全部装着した完成品を SetIsActive(false) で待機させ、Promote 時は SetIsActive(true) のみで再利用する。
        auto debrisFactory = [this, varIndex, modelPath = var.modelPath]() -> std::shared_ptr<Irufemi::GameObject> {
            auto obj = std::make_shared<Irufemi::GameObject>("Debris");
            auto transform = obj->GetTransform();
            transform->SetScale(debrisBaseScale_);

            auto debrisComp = obj->AddComponent<DebrisComponent>();
            debrisComp->SetVariationIndex(varIndex);
            debrisComp->SetExplosionModelPath(modelPath);

            obj->AddComponent<TargetableComponent>();

            auto collider = obj->AddComponent<Irufemi::SphereColliderComponent>();
            collider->SetTrigger(true);
            collider->SetLocalRadius(colliderRadius_);

            // 状態連動アウトライン用（Per-Instance Override: Idle時は無効でスロット非消費・黒インク線維持）
            auto effectMask = obj->AddComponent<Irufemi::EffectMaskComponent>();
            effectMask->SetCustomEffectType(static_cast<int>(PostProcessMode::BandeDessineeOutline));
            effectMask->SetEnableEffectMask(false);

            // --- Aura (EnergyCore) ---
            auto aura = std::make_shared<Irufemi::GameObject>("DebrisAura");
            auto auraTransform = aura->GetTransform();
            auraTransform->SetScale(auraScale_);

            auto auraModel = aura->AddComponent<Irufemi::PrimitiveRendererComponent>();
            auraModel->Initialize();
            auraModel->SetShape(Irufemi::PrimitiveType::Sphere);

            if (auto primitive = static_cast<Irufemi::Primitive3DObject*>(auraModel->GetRenderable())) {
                primitive->SetCustomPSO("EnergyCore", Irufemi::BlendMode::kBlendModeAdd,
                                        Irufemi::PSOManager::DepthWrite::Disable, Irufemi::PSOManager::CullMode::Back);
                primitive->SetIsTransparent(true);
                primitive->SetColor(idleAuraColor_);
            }

            aura->SetIsActive(false);
            obj->AddChild(aura);
            // -------------------------

            obj->SetIsActive(false);
            return obj;
        };

        // 仮想上限に +500 の余裕を持たせ、ボスシールド等の瞬間的な追加スポーンでもID枯渇しないようにする
        var.virtualManager->Setup(var.maxPoolSize, var.maxVirtualCount + 500, debrisFactory);
        // 仮想IDと1対1対応する並行配列（Data-Oriented Parallel Array）を同サイズで確保
        var.animDataList.resize(var.maxVirtualCount + 500);

        // デフォルト描画属性: PostProcessMode::None（テクスチャ本来の色・グラデーションを保持）、
        // effectParam=0.0（個別スロット非消費）、enableMask=true（バンド・デシネ黒インク外郭シルエット線を維持）
        var.virtualManager->SetDefaultEffectAttributes(PostProcessMode::None, 0.0f, true);
        var.virtualManager->SetVirtualSaturation(idleDebrisSaturation_);
        var.virtualManager->SetPromotedSaturation(activeDebrisSaturation_);

        if (gameObject_) {
            gameObject_->AddChild(var.poolObject);
        }

        variations_.emplace_back(std::move(var));
        varIndex++;
    }

    // ガレキ破砕用ボクセルモデルを事前確保（エンジン既存のReservePoolを呼び出してロード画面中に完了待機）
    if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
        if (auto engine = scene->GetEngine()) {
            if (auto voxelMgr = engine->GetVoxelParticleManager()) {
                for (const auto& var : variations_) {
                    if (!var.modelPath.empty()) {
                        voxelMgr->ReservePool(var.modelPath, {2, 2, 2}, 16);
                    }
                }
            }
        }
    }

    // --- コンソールコマンドの登録 (ConsoleCommandSystem) ---
    Irufemi::ConsoleCommandSystem::RegisterCommand(
        "spawn_debris", "自機の前方に指定数のガレキを生成します。使用法: spawn_debris [count=100]",
        [this](const std::vector<std::string>& args) {
            int count = args.empty() ? 100 : std::stoi(args[0]);
            SpawnDebrisInFrontOfPlayer(count);
            Irufemi::Log::OutPutLog(std::cout, "[Command] Spawned " + std::to_string(count) + " debris.\n");
        });

    Irufemi::ConsoleCommandSystem::RegisterCommand("clear_debris", "フィールド上の未昇格ガレキを一括消去・返却します。",
                                                   [this](const std::vector<std::string>& /*args*/) {
                                                       ClearAllDebris();
                                                       Irufemi::Log::OutPutLog(
                                                           std::cout, "[Command] Cleared all virtual debris.\n");
                                                   });
}

void DebrisManagerComponent::Start() {
    if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
        if (auto engine = scene->GetEngine()) {
            if (auto voxelMgr = engine->GetVoxelParticleManager()) {
                for (const auto& var : variations_) {
                    if (!var.modelPath.empty()) {
                        voxelMgr->ReservePool(var.modelPath, {2, 2, 2}, 16);
                    }
                }
            }
        }
    }

    // LoadingWait（StepPriming）中にガレキ実体プールを必要分だけ事前生成（プレイ中初回回収時のスパイクを排除）
    int maxOrbitCount = 10;
    if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
        if (auto playerObj = scene->FindGameObject("Player")) {
            if (auto gravityPlayer = playerObj->GetComponent<GravityPlayerComponent>()) {
                maxOrbitCount = (std::max)(1, gravityPlayer->GetMaxOrbitCount());
            }
        }
    }
    if (!variations_.empty()) {
        const size_t prewarmPerVar =
            (std::max)(static_cast<size_t>(4),
                       (static_cast<size_t>(maxOrbitCount) + variations_.size() - 1) / variations_.size() + 1);
        for (auto& var : variations_) {
            if (var.virtualManager) {
                var.virtualManager->PrewarmPool(prewarmPerVar);
            }
        }
    }

    InitializeCaptureRipplePool();
}

void DebrisManagerComponent::EnsureInitialClustersSpawned() {
    if (!autoSupplyEnabled_ || hasInitialClusterSpawned_) {
        return;
    }
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }
    auto cartObj = scene->FindGameObject("PlayerCart");
    auto pathObj = scene->FindGameObject("PathManager");
    auto* follower = cartObj ? cartObj->GetComponent<SplineFollowerComponent>() : nullptr;
    auto* spline = pathObj ? pathObj->GetComponent<Irufemi::SplineComponent>() : nullptr;
    if (!spline || !follower || spline->GetWaypoints().empty()) {
        return;
    }

    const float totalLen = spline->GetTotalLength();
    if (totalLen <= 1.0f) {
        return;
    }

    auto spawnClusterAt = [&](float targetSplineDist, float lateralRange) {
        float clampedDist = std::clamp(targetSplineDist, 0.0f, totalLen);
        Irufemi::Vector3 railPos = spline->GetPointAtDistance(clampedDist);
        Irufemi::Vector3 tangent = Irufemi::Math::Normalize(spline->GetTangentAtDistance(clampedDist));
        Irufemi::Vector3 rightVec = Irufemi::Math::Normalize(Irufemi::Vector3{tangent.z, 0.0f, -tangent.x});

        float lateral = Irufemi::Random::GeneratorFloat(-lateralRange, lateralRange);
        float height = Irufemi::Random::GeneratorFloat(0.6f, 2.4f);
        Irufemi::Vector3 clusterCenter = {
            railPos.x + rightVec.x * lateral,
            railPos.y + height,
            railPos.z + rightVec.z * lateral,
        };
        int clusterCount = static_cast<int>(Irufemi::Random::GeneratorUint64(3, 4));
        SpawnDebrisCluster(clusterCenter, clusterCount, 2.2f);
    };

    const float currentDist = follower->GetCurrentDistance();
    hasInitialClusterSpawned_ = true;
    // 開幕直後に迷わず回収できる前方2箇所へ初期補給クラスターを事前配置
    spawnClusterAt(currentDist + 34.0f, 3.5f);
    spawnClusterAt(currentDist + 82.0f, 5.0f);
    nextClusterSpawnDist_ = currentDist + clusterSpawnInterval_;
}

void DebrisManagerComponent::SyncRenderState() {
    EnsureInitialClustersSpawned();
    for (auto& var : variations_) {
        if (var.virtualManager) {
            var.virtualManager->SetVirtualSaturation(idleDebrisSaturation_);
            var.virtualManager->SetPromotedSaturation(activeDebrisSaturation_);
            var.virtualManager->SyncRenderState();
        }
    }
}

void DebrisManagerComponent::ClearAllDebris() {
    // 昇格中（プレイヤー保持中・投擲中など）のガレキは壊さず、未昇格の仮想ガレキのみを一括クリアする
    ResetAllCaptureRipples();
    hasPrevCartWorldPos_ = false;
    hasInitialClusterSpawned_ = false;
    nextClusterSpawnDist_ = 0.0f;
    for (auto& var : variations_) {
        if (!var.virtualManager) {
            continue;
        }
        while (!var.activeIds.empty()) {
            int id = var.activeIds.front();
            var.activeIds.pop();
            if (const auto* inst = var.virtualManager->GetInstance(id)) {
                if (!inst->isPromoted) {
                    var.virtualManager->RemoveVirtualInstance(id);
                }
            }
        }
    }
}

void DebrisManagerComponent::SpawnDebrisInFrontOfPlayer(int count) {
    if (count <= 0 || variations_.empty()) {
        return;
    }

    Irufemi::Vector3 spawnBase = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 forward = {0.0f, 0.0f, 1.0f};
    Irufemi::Vector3 right = {1.0f, 0.0f, 0.0f};

    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (scene) {
        auto playerObj = scene->FindGameObject("Player");
        if (playerObj) {
            if (auto t = playerObj->GetComponent<Irufemi::TransformComponent>()) {
                spawnBase = t->GetWorldPosition();
                float yaw = t->GetWorldRotation().y;
                forward = {std::sin(yaw), 0.0f, std::cos(yaw)};
                right = {std::cos(yaw), 0.0f, -std::sin(yaw)};
            }
        }
    }

    int totalWeight = 0;
    for (const auto& var : variations_) {
        totalWeight += var.spawnWeight;
    }
    if (totalWeight <= 0) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        float distFwd = (count > 100) ? Irufemi::Random::GeneratorFloat(10.0f, 300.0f)
                                      : Irufemi::Random::GeneratorFloat(30.0f, 85.0f);
        float distRight = (count > 100) ? Irufemi::Random::GeneratorFloat(-150.0f, 150.0f)
                                        : Irufemi::Random::GeneratorFloat(-14.0f, 14.0f);
        float height = (count > 100) ? Irufemi::Random::GeneratorFloat(-10.0f, 100.0f)
                                     : Irufemi::Random::GeneratorFloat(-2.0f, 8.0f);

        Irufemi::Vector3 pos = {spawnBase.x + forward.x * distFwd + right.x * distRight, spawnBase.y + height,
                                spawnBase.z + forward.z * distFwd + right.z * distRight};

        int randW = static_cast<int>(Irufemi::Random::GeneratorUint64(0, totalWeight - 1));
        int selectedIndex = 0;
        int currentW = 0;
        for (size_t v = 0; v < variations_.size(); ++v) {
            currentW += variations_[v].spawnWeight;
            if (randW <= currentW) {
                selectedIndex = static_cast<int>(v);
                break;
            }
        }

        auto& var = variations_[selectedIndex];
        if (!var.virtualManager) {
            continue;
        }

        int vid = var.virtualManager->AddVirtualInstance(pos, {0, 0, 0}, debrisBaseScale_);
        if (vid >= 0) {
            DebrisAnimData anim;
            anim.baseIdleY = pos.y;
            anim.idleTimeY = Irufemi::Random::GeneratorFloat(0.0f, 100.0f);
            var.animDataList[vid] = anim;
            var.activeIds.push(vid);
        }
    }

    for (auto& var : variations_) {
        TrimExcessVirtualInstances(var);
    }
}

void DebrisManagerComponent::TrimExcessVirtualInstances(DebrisVariation& var) {
    if (!var.virtualManager) {
        return;
    }
    // 仮想ガレキ数が上限を超えた場合、FIFOキュー（activeIds）の先頭＝最も古い未昇格ガレキから間引く
    while (var.activeIds.size() > static_cast<size_t>(var.maxVirtualCount)) {
        int oldestId = var.activeIds.front();
        var.activeIds.pop();
        if (const auto* inst = var.virtualManager->GetInstance(oldestId)) {
            if (!inst->isPromoted) {
                var.virtualManager->RemoveVirtualInstance(oldestId);
            }
        }
    }
}

void DebrisManagerComponent::SpawnDebrisAt(const Irufemi::Vector3& worldPos, float scaleMultiplier,
                                           const std::string& specificVariationId) {
    if (variations_.empty()) {
        return;
    }

    int selectedIndex = -1;
    if (!specificVariationId.empty()) {
        for (size_t v = 0; v < variations_.size(); ++v) {
            if (variations_[v].id == specificVariationId) {
                selectedIndex = static_cast<int>(v);
                break;
            }
        }
    }

    if (selectedIndex < 0) {
        int totalWeight = 0;
        for (const auto& var : variations_) {
            totalWeight += var.spawnWeight;
        }
        if (totalWeight <= 0) {
            return;
        }
        int randW = static_cast<int>(Irufemi::Random::GeneratorUint64(0, totalWeight - 1));
        int currentW = 0;
        selectedIndex = 0;
        for (size_t v = 0; v < variations_.size(); ++v) {
            currentW += variations_[v].spawnWeight;
            if (randW <= currentW) {
                selectedIndex = static_cast<int>(v);
                break;
            }
        }
    }

    if (selectedIndex < 0 || selectedIndex >= static_cast<int>(variations_.size())) {
        return;
    }

    auto& var = variations_[selectedIndex];
    if (!var.virtualManager) {
        return;
    }

    // 有機的な破片らしさを出すため3軸ランダム初期姿勢＋個体スケールを適用
    Irufemi::Vector3 randomRot = {
        Irufemi::Random::GeneratorFloat(0.0f, 6.283185f),
        Irufemi::Random::GeneratorFloat(0.0f, 6.283185f),
        Irufemi::Random::GeneratorFloat(0.0f, 6.283185f),
    };
    Irufemi::Vector3 finalScale = {
        debrisBaseScale_.x * scaleMultiplier,
        debrisBaseScale_.y * scaleMultiplier,
        debrisBaseScale_.z * scaleMultiplier,
    };

    int vid = var.virtualManager->AddVirtualInstance(worldPos, randomRot, finalScale);
    if (vid >= 0) {
        DebrisAnimData anim;
        anim.baseIdleY = worldPos.y;
        anim.idleTimeY = Irufemi::Random::GeneratorFloat(0.0f, 100.0f);
        var.animDataList[vid] = anim;
        var.activeIds.push(vid);
        TrimExcessVirtualInstances(var);
    }
}

void DebrisManagerComponent::SpawnDebrisCluster(const Irufemi::Vector3& centerPos, int count, float spreadRadius,
                                                const std::string& specificVariationId) {
    if (count <= 0 || variations_.empty()) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        // 1個目は母岩として中心付近・やや大きめ、2個目以降は周囲を漂う大小の破片として非対称配置
        float radiusFactor = (i == 0 && count > 1) ? 0.25f : 1.0f;
        float offsetX = Irufemi::Random::GeneratorFloat(-spreadRadius, spreadRadius) * radiusFactor;
        float offsetY = Irufemi::Random::GeneratorFloat(-spreadRadius * 0.45f, spreadRadius * 0.45f) * radiusFactor;
        float offsetZ = Irufemi::Random::GeneratorFloat(-spreadRadius, spreadRadius) * radiusFactor;

        Irufemi::Vector3 pos = {centerPos.x + offsetX, centerPos.y + offsetY, centerPos.z + offsetZ};
        float scaleMult = (i == 0 && count > 1) ? Irufemi::Random::GeneratorFloat(1.05f, 1.22f)
                                                : Irufemi::Random::GeneratorFloat(0.80f, 1.05f);
        SpawnDebrisAt(pos, scaleMult, specificVariationId);
    }
}

void DebrisManagerComponent::SpawnDebrisBurst(const Irufemi::Vector3& origin, const Irufemi::Vector3& targetPlayerPos,
                                              int count, float spreadRadius, float forwardBias,
                                              const std::string& specificVariationId) {
    if (count <= 0 || variations_.empty()) {
        return;
    }

    Irufemi::Vector3 toPlayer = {targetPlayerPos.x - origin.x, targetPlayerPos.y - origin.y,
                                 targetPlayerPos.z - origin.z};
    float dist = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y + toPlayer.z * toPlayer.z);

    Irufemi::Vector3 burstCenter = origin;
    if (dist > 15.0f && forwardBias > 0.0f) {
        // 自機方向（手前）へ最大 forwardBias 分だけ寄せた位置を中心とする（引き寄せ有効射程内へ誘導）
        float biasDist = (std::min)(forwardBias, dist - 15.0f);
        Irufemi::Vector3 dir = {toPlayer.x / dist, toPlayer.y / dist, toPlayer.z / dist};
        burstCenter.x += dir.x * biasDist;
        burstCenter.y += dir.y * biasDist;
        burstCenter.z += dir.z * biasDist;
    }

    // 算出した中心座標でクラスターをスポーン
    SpawnDebrisCluster(burstCenter, count, spreadRadius, specificVariationId);
}

void DebrisManagerComponent::Update() {
    auto input = GetEngine() ? GetEngine()->GetInputManager() : nullptr;
    float deltaTime = GetEngine() ? GetEngine()->GetGameDeltaTime() : 0.0f;

    // --- ピラー1: スプライン基準の補給クラスター配置と進行方向ベース後方リサイクル ---
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (autoSupplyEnabled_ && scene && deltaTime > 0.0f) {
        supplyTimer_ += deltaTime;
        if (supplyTimer_ >= supplyCheckInterval_) {
            supplyTimer_ = 0.0f;

            auto playerObj = scene->FindGameObject("Player");
            auto cartObj = scene->FindGameObject("PlayerCart");
            auto pathObj = scene->FindGameObject("PathManager");
            auto* follower = cartObj ? cartObj->GetComponent<SplineFollowerComponent>() : nullptr;
            auto* spline = pathObj ? pathObj->GetComponent<Irufemi::SplineComponent>() : nullptr;

            if (playerObj) {
                if (auto pt = playerObj->GetComponent<Irufemi::TransformComponent>()) {
                    Irufemi::Vector3 playerPos = pt->GetWorldPosition();
                    Irufemi::Vector3 forward = {0.0f, 0.0f, 1.0f};
                    if (spline && follower && !spline->GetWaypoints().empty()) {
                        forward =
                            Irufemi::Math::Normalize(spline->GetTangentAtDistance(follower->GetCurrentDistance()));
                    } else {
                        forward = pt->GetWorldForward();
                    }

                    // 1. 進行方向内積に基づき、自機後方へ流れ去った未回収ガレキのみリサイクル（カーブ対応）
                    for (auto& var : variations_) {
                        if (!var.virtualManager) {
                            continue;
                        }
                        while (!var.activeIds.empty()) {
                            int oldestId = var.activeIds.front();
                            if (const auto* inst = var.virtualManager->GetInstance(oldestId)) {
                                if (inst->isPromoted) {
                                    var.activeIds.pop();
                                    continue;
                                }

                                Irufemi::Vector3 rel = inst->position - playerPos;
                                float alongFwd = rel.x * forward.x + rel.y * forward.y + rel.z * forward.z;
                                if (alongFwd < -recycleBehindDistance_) {
                                    var.activeIds.pop();
                                    var.virtualManager->RemoveVirtualInstance(oldestId);
                                    continue;
                                }
                            } else {
                                var.activeIds.pop();
                                continue;
                            }
                            break;
                        }
                    }

                    // 2. スプライン沿いの有機的な補給クラスター配置（無造作な空中30個散布を廃止）
                    auto spawnClusterAlongSpline = [&](float targetSplineDist, float lateralRange) {
                        if (!spline || spline->GetWaypoints().empty()) {
                            return;
                        }
                        float totalLen = spline->GetTotalLength();
                        if (totalLen <= 1.0f) {
                            return;
                        }
                        float clampedDist = std::clamp(targetSplineDist, 0.0f, totalLen);
                        Irufemi::Vector3 railPos = spline->GetPointAtDistance(clampedDist);
                        Irufemi::Vector3 tangent = Irufemi::Math::Normalize(spline->GetTangentAtDistance(clampedDist));
                        Irufemi::Vector3 rightVec =
                            Irufemi::Math::Normalize(Irufemi::Vector3{tangent.z, 0.0f, -tangent.x});

                        float lateral = Irufemi::Random::GeneratorFloat(-lateralRange, lateralRange);
                        float height = Irufemi::Random::GeneratorFloat(0.6f, 2.4f);
                        Irufemi::Vector3 clusterCenter = {
                            railPos.x + rightVec.x * lateral,
                            railPos.y + height,
                            railPos.z + rightVec.z * lateral,
                        };
                        int clusterCount = static_cast<int>(Irufemi::Random::GeneratorUint64(3, 4));
                        SpawnDebrisCluster(clusterCenter, clusterCount, 2.2f);
                    };

                    if (spline && follower && !spline->GetWaypoints().empty()) {
                        float currentDist = follower->GetCurrentDistance();
                        if (!hasInitialClusterSpawned_) {
                            EnsureInitialClustersSpawned();
                        } else if (currentDist >= nextClusterSpawnDist_) {
                            nextClusterSpawnDist_ = currentDist + clusterSpawnInterval_;
                            int activeCount = 0;
                            for (const auto& var : variations_) {
                                activeCount += static_cast<int>(var.activeIds.size());
                            }
                            if (activeCount < targetFieldCount_) {
                                // フォグの奥（前方95m）に事前配置し、視界内ポップインなしで自然に流れてくる演出
                                spawnClusterAlongSpline(currentDist + 95.0f, 6.0f);
                            }
                        }
                    }
                }
            }
        }
    }

#if defined(_DEBUG) || defined(DEVELOPMENT)
    if (input) {
        if (input->IsKeyPressed('1') || input->IsKeyPressedDIK(0x02)) {
            SpawnDebrisInFrontOfPlayer(10);
        }
        if (input->IsKeyPressed('9') || input->IsKeyPressedDIK(0x0A)) {
            SpawnDebrisInFrontOfPlayer(10000);
        }
    }
#endif

    if (deltaTime > 0.0f) {
        // 共通Halo公転位相を進め、PlayerCartの今フレーム移動量（レール前進分）を算出
        constexpr float kTwoPi = Irufemi::Math::PI * 2.0f;
        sharedOrbitPhase_ = std::fmod(sharedOrbitPhase_ + GetDebrisOrbitSpeed() * deltaTime, kTwoPi);
        if (sharedOrbitPhase_ < 0.0f) {
            sharedOrbitPhase_ += kTwoPi;
        }

        Irufemi::Vector3 cartDelta{0.0f, 0.0f, 0.0f};
        if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
            if (auto cartObj = scene->FindGameObject("PlayerCart")) {
                if (auto cartTransform = cartObj->GetTransform()) {
                    const Irufemi::Vector3 cartPos = cartTransform->GetWorldPosition();
                    if (hasPrevCartWorldPos_) {
                        cartDelta = cartPos - prevCartWorldPos_;
                    }
                    prevCartWorldPos_ = cartPos;
                    hasPrevCartWorldPos_ = true;
                }
            }
        }

        // 状態別リストごとに一括更新を実行。
        // DebrisComponent 自身に Update() を持たせず Manager から必要状態の個体だけ回すことで、
        // 大量の Idle ガレキに対する無駄な更新呼び出しを排除している。
        UpdatePulledDebris(deltaTime);
        UpdateOrbitingDebris(deltaTime, cartDelta);
        UpdateBossOrbitingDebris(deltaTime);
        UpdateThrownDebris(deltaTime);
        UpdateCaptureRipples(deltaTime, cartDelta);

        // --- 未回収（非実体化 / Idle状態）ガレキの微細ホバリング＆タンブリング自転 ---
        // 実体（GameObject）を持たないまま dense_ の連続メモリを直接走査して座標・回転を更新するため超軽量。
        for (auto& var : variations_) {
            if (!var.virtualManager) {
                continue;
            }
            // エディタ／インスペクタからの彩度調整をリアルタイム反映
            var.virtualManager->SetVirtualSaturation(idleDebrisSaturation_);
            var.virtualManager->SetPromotedSaturation(activeDebrisSaturation_);
            auto& instances = var.virtualManager->GetDenseInstancesMutable();
            for (auto& vi : instances) {
                if (vi.isPromoted || vi.isDestroyed || vi.id < 0) {
                    continue;
                }
                if (vi.id < static_cast<int>(var.animDataList.size())) {
                    auto& anim = var.animDataList[vi.id];
                    anim.idleTimeY += deltaTime * 1.8f;
                    // サイン波による上下浮遊 (振幅 0.25m)
                    vi.position.y = anim.baseIdleY + std::sin(anim.idleTimeY) * 0.25f;
                    // 緩やかなタンブリング自転 (毎秒約 15度)
                    vi.rotation.x += deltaTime * 0.25f;
                    vi.rotation.y += deltaTime * 0.35f;
                }
            }
        }
    }

    // 遅延削除キュー（pendingReleases_ / pendingDestroys_）をフレーム末尾で一括処理。
    // Update ループや衝突コールバックの途中で直接返却・削除することによるイテレータ破壊や競合を防ぐ。
    std::vector<std::shared_ptr<Irufemi::GameObject>> releasesToProcess;
    std::vector<std::pair<int, int>> destroysToProcess;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        releasesToProcess.swap(pendingReleases_);
        destroysToProcess.swap(pendingDestroys_);
    }

    for (auto& debris : releasesToProcess) {
        ReleaseDebris(debris);
    }

    for (auto& pair : destroysToProcess) {
        NotifyDestroyed(pair.first, pair.second);
    }
}

std::shared_ptr<Irufemi::GameObject> DebrisManagerComponent::GetDebris(int variationIndex) {
    if (variations_.empty()) {
        return nullptr;
    }

    if (variationIndex < 0 || variationIndex >= static_cast<int>(variations_.size())) {
        variationIndex = 0; // 範囲外時は安全にデフォルト0番へフォールバック
    }

    // ボスシールドや緊急補充など「最初から実体（GameObject）が必要なケース」でも、
    // 仮想IDを1枠発行してから Promote() を通すことで、全実体のライフサイクルを2層管理へ統一する。
    auto& var = variations_[variationIndex];
    int id = var.virtualManager->AddVirtualInstance({0, 0, 0}, {0, 0, 0}, {0.5f, 0.5f, 0.5f});
    auto obj = var.virtualManager->Promote(id);
    if (!obj) {
        // 実体プールが満杯の場合は、最遠の未干渉 Idle 実体を強制降格して枠を空け再試行する
        if (DemoteFarthestIdleDebris({0.0f, 0.0f, 0.0f})) {
            obj = var.virtualManager->Promote(id);
        }
    }

    if (obj) {
        auto comp = obj->GetComponent<DebrisComponent>();
        if (comp) {
            comp->SetManager(this);
            comp->SetVirtualId(id);
            comp->SetVariationIndex(variationIndex);
            comp->ResetForPool();
            comp->SetState(DebrisState::Idle, true);
        }
    }
    return obj;
}

std::shared_ptr<Irufemi::GameObject> DebrisManagerComponent::GetDebris(const std::string& variationId) {
    if (variationId.empty() || variations_.empty()) {
        return GetDebris(0);
    }

    for (size_t v = 0; v < variations_.size(); ++v) {
        if (variations_[v].id == variationId) {
            return GetDebris(static_cast<int>(v));
        }
    }
    return GetDebris(0); // 未検出時はフォールバック
}

void DebrisManagerComponent::ReleaseDebris(std::shared_ptr<Irufemi::GameObject> debris) {
    if (!debris) {
        return;
    }
    auto comp = debris->GetComponent<DebrisComponent>();
    if (comp) {
        // 状態・オーラ・コリジョンマスクを初期状態へ戻してから返却する
        comp->ResetForPool();

        int vid = comp->GetVirtualId();
        int vIndex = comp->GetVariationIndex();
        if (vid >= 0 && vIndex >= 0 && vIndex < variations_.size()) {
            // 通常ルート: 仮想IDに紐付く実体を降格（Demote）してプールへ返却
            variations_[vIndex].virtualManager->Demote(vid);
        } else if (vIndex >= 0 && vIndex < variations_.size()) {
            // 安全フォールバック: 仮想IDを持たない実体が渡された場合でも直接プール返却
            variations_[vIndex].virtualManager->ReleaseGameObject(debris);
        } else {
            debris->SetIsActive(false);
        }
    }
}

void DebrisManagerComponent::MarkForRelease(std::shared_ptr<Irufemi::GameObject> debris) {
    // Update ループ中のイテレータ破壊を防ぐため、即時返却せず遅延キューへ積む
    if (debris) {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        pendingReleases_.push_back(std::move(debris));
    }
}

std::shared_ptr<Irufemi::GameObject> DebrisManagerComponent::ExtractNearestIdleDebris(const Irufemi::Vector3& pos,
                                                                                      float radius) {
    PullCandidateInfo candidate = SelectBestPullCandidate(pos, radius);
    if (!candidate.isValid) {
        return nullptr;
    }
    return ExtractCandidate(candidate, pos);
}

PullCandidateInfo DebrisManagerComponent::SelectBestPullCandidate(const Irufemi::Vector3& playerPos,
                                                                  float maxRadius) const {
    // 非実体化ガレキは物理コライダーを持たないため、dense_ の座標に対する距離判定と
    // カメラ投影（画面中央寄り＋手前優先）の純粋な数値スコア計算だけで引き寄せ対象1個を選定する。
    PullCandidateInfo bestInScreen{};
    float bestInScreenScore = (std::numeric_limits<float>::max)();

    PullCandidateInfo bestForwardFallback{};
    float bestFallbackDistSq = maxRadius * maxRadius;

    auto engine = GetEngine();
    auto camMgr = engine ? engine->GetCameraManager() : nullptr;
    auto camera = camMgr ? camMgr->GetActiveCamera() : nullptr;

    const float maxRadiusSq = maxRadius * maxRadius;
    Irufemi::Matrix4x4 viewProj{};
    Irufemi::Vector3 camPos = playerPos;
    Irufemi::Vector3 camForward{0.0f, 0.0f, 1.0f};
    float viewW = 1280.0f;
    float viewH = 720.0f;

    if (camera) {
        viewProj = camera->GetViewProjectionMatrix3D();
        camPos = camera->GetTranslate();
        viewW = camera->GetViewportWidth();
        viewH = camera->GetViewportHeight();
        // カメラ前方ベクトル（ビュー行列のZ行に相当、カメラ回転から安全算出）
        Irufemi::Vector3 camRot = camera->GetRotate();
        float cosP = std::cos(camRot.x);
        camForward = Irufemi::Math::Normalize(
            Irufemi::Vector3{std::sin(camRot.y) * cosP, -std::sin(camRot.x), std::cos(camRot.y) * cosP});
    }

    auto evaluatePosition = [&](const Irufemi::Vector3& p, const std::shared_ptr<Irufemi::GameObject>& activeObj,
                                int virtualId, int varIndex) {
        Irufemi::Vector3 d = p - playerPos;
        float distSq = d.x * d.x + d.y * d.y + d.z * d.z;
        if (distSq > maxRadiusSq) {
            return;
        }

        if (camera) {
            Irufemi::Vector3 clipPos = Irufemi::Math::Transform(p, viewProj);
            if (clipPos.z > 0.0f && clipPos.z < 1.0f && std::abs(clipPos.x) <= 0.92f && std::abs(clipPos.y) <= 0.92f) {
                float dist3D = std::sqrt(distSq);
                float centerDistNorm = std::hypot(clipPos.x, clipPos.y);
                // 画面中央寄り＋手前を最優先するスコアリング
                float score = dist3D + centerDistNorm * 35.0f;
                if (score < bestInScreenScore) {
                    bestInScreenScore = score;
                    bestInScreen.isValid = true;
                    bestInScreen.activeObj = activeObj;
                    bestInScreen.virtualId = virtualId;
                    bestInScreen.variationIndex = varIndex;
                    bestInScreen.worldPos = p;
                    float sx = (clipPos.x + 1.0f) * 0.5f * viewW;
                    float sy = (1.0f - clipPos.y) * 0.5f * viewH;
                    bestInScreen.uiPos = camera->ScreenToUIPosition({sx, sy});
                    bestInScreen.isInScreen = true;
                }
                return;
            }
        }

        // カメラ視野外だが前方にある場合のみフォールバック候補（背後ガレキは絶対除外）
        Irufemi::Vector3 toFromCam = p - camPos;
        float forwardDot = toFromCam.x * camForward.x + toFromCam.y * camForward.y + toFromCam.z * camForward.z;
        if (forwardDot > 2.0f && distSq < bestFallbackDistSq) {
            bestFallbackDistSq = distSq;
            bestForwardFallback.isValid = true;
            bestForwardFallback.activeObj = activeObj;
            bestForwardFallback.virtualId = virtualId;
            bestForwardFallback.variationIndex = varIndex;
            bestForwardFallback.worldPos = p;
            bestForwardFallback.isInScreen = false;
        }
    };

    // 1. 実体化済み Idle ガレキを評価（並列Update競合防止のためスナップショット取得）
    std::vector<DebrisComponent*> idleSnapshot;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        idleSnapshot = activeIdleDebris_;
    }
    for (const auto* comp : idleSnapshot) {
        if (!comp || !comp->GetGameObject() || !comp->GetGameObject()->GetIsActive()) {
            continue;
        }
        if (comp->GetState() != DebrisState::Idle) {
            continue;
        }
        if (auto t = comp->GetGameObject()->GetTransform()) {
            evaluatePosition(t->GetWorldPosition(), comp->GetGameObject()->shared_from_this(), -1, -1);
        }
    }

    // 2. 未実体化の仮想インスタンスを評価
    for (size_t v = 0; v < variations_.size(); ++v) {
        if (!variations_[v].virtualManager) {
            continue;
        }
        const auto& virtualInstances = variations_[v].virtualManager->GetDenseInstances();
        for (const auto& vi : virtualInstances) {
            if (!vi.isDestroyed && !vi.isPromoted) {
                evaluatePosition(vi.position, nullptr, vi.id, static_cast<int>(v));
            }
        }
    }

    return bestInScreen.isValid ? bestInScreen : bestForwardFallback;
}

std::shared_ptr<Irufemi::GameObject> DebrisManagerComponent::ExtractCandidate(const PullCandidateInfo& candidate,
                                                                              const Irufemi::Vector3& fromPos) {
    if (!candidate.isValid) {
        return nullptr;
    }

    // 1. 実体化済み Idle ガレキならそのまま返す
    if (auto obj = candidate.activeObj.lock()) {
        if (obj->GetIsActive() && !obj->IsDestroyed()) {
            if (auto comp = obj->GetComponent<DebrisComponent>()) {
                if (comp->GetState() == DebrisState::Idle) {
                    return obj;
                }
            }
        }
    }

    // 2. 仮想インスタンスなら、選定されたたった1個だけをピンポイントで Promote（実体化）して返す
    if (candidate.virtualId >= 0 && candidate.variationIndex >= 0 &&
        candidate.variationIndex < static_cast<int>(variations_.size())) {
        auto& var = variations_[candidate.variationIndex];
        if (!var.virtualManager) {
            return nullptr;
        }
        auto obj = var.virtualManager->Promote(candidate.virtualId);
        if (!obj) {
            // プール枯渇時は最遠の未干渉 Idle 実体を強制降格して枠を空けてから再昇格
            if (DemoteFarthestIdleDebris(fromPos)) {
                obj = var.virtualManager->Promote(candidate.virtualId);
            }
        }
        if (obj) {
            if (auto comp = obj->GetComponent<DebrisComponent>()) {
                comp->SetVirtualId(candidate.virtualId);
                comp->SetVariationIndex(candidate.variationIndex);
                comp->SetManager(this);
                comp->ResetForPool();
                comp->SetState(DebrisState::Idle, true);
            }
            return obj;
        }
    }

    return nullptr;
}

bool DebrisManagerComponent::FindNearestIdleDebrisPosition(const Irufemi::Vector3& pos, float radius,
                                                           Irufemi::Vector3& outPos,
                                                           const Irufemi::Vector3* forwardFilter) const {
    float bestDistSq = radius * radius;
    bool found = false;

    auto isPreferredForward = [&](const Irufemi::Vector3& targetPos) {
        if (!forwardFilter) {
            return true;
        }
        Irufemi::Vector3 d = targetPos - pos;
        float dot = d.x * forwardFilter->x + d.y * forwardFilter->y + d.z * forwardFilter->z;
        return dot > 3.0f;
    };

    // 1. 実体化 Idle ガレキを検索（並列Update競合防止のためスナップショット取得）
    std::vector<DebrisComponent*> idleSnapshot;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        idleSnapshot = activeIdleDebris_;
    }
    for (const auto* comp : idleSnapshot) {
        if (!comp || !comp->GetGameObject() || !comp->GetGameObject()->GetIsActive()) {
            continue;
        }
        if (comp->GetState() != DebrisState::Idle) {
            continue;
        }
        if (auto t = comp->GetGameObject()->GetTransform()) {
            Irufemi::Vector3 p = t->GetWorldPosition();
            if (!isPreferredForward(p)) {
                continue;
            }
            Irufemi::Vector3 d = p - pos;
            float distSq = d.x * d.x + d.y * d.y + d.z * d.z;
            if (distSq <= bestDistSq) {
                bestDistSq = distSq;
                outPos = p;
                found = true;
            }
        }
    }

    // 2. 未実体化の仮想インスタンスを検索
    for (size_t v = 0; v < variations_.size(); ++v) {
        if (!variations_[v].virtualManager) {
            continue;
        }
        const auto& virtualInstances = variations_[v].virtualManager->GetDenseInstances();
        for (const auto& vi : virtualInstances) {
            if (!vi.isDestroyed && !vi.isPromoted) {
                if (!isPreferredForward(vi.position)) {
                    continue;
                }
                float dx = vi.position.x - pos.x;
                float dy = vi.position.y - pos.y;
                float dz = vi.position.z - pos.z;
                float distSq = dx * dx + dy * dy + dz * dz;
                if (distSq <= bestDistSq) {
                    bestDistSq = distSq;
                    outPos = vi.position;
                    found = true;
                }
            }
        }
    }

    return found;
}

void DebrisManagerComponent::NotifyDestroyed(int virtualId, int variationIndex) {
    if (variationIndex >= 0 && variationIndex < variations_.size()) {
        variations_[variationIndex].virtualManager->RemoveVirtualInstance(virtualId);
    }
}

bool DebrisManagerComponent::DemoteFarthestIdleDebris(const Irufemi::Vector3& fromPos) {
    // プール枯渇時のフェイルセーフ:
    // プレイヤーから最も遠い「実体化済み Idle ガレキ」を強制的に Demote（仮想化＋プール返却）して1枠確保する。
    float maxDistSq = -1.0f;
    DebrisComponent* farthestComp = nullptr;

    std::vector<DebrisComponent*> idleSnapshot;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        idleSnapshot = activeIdleDebris_;
    }
    for (auto* comp : idleSnapshot) {
        if (!comp || !comp->GetGameObject() || !comp->GetGameObject()->GetIsActive()) {
            continue;
        }
        if (comp->GetVirtualId() >= 0) {
            if (auto t = comp->GetGameObject()->GetTransform()) {
                Irufemi::Vector3 d = t->GetWorldPosition() - fromPos;
                float distSq = d.x * d.x + d.y * d.y + d.z * d.z;
                if (distSq > maxDistSq) {
                    maxDistSq = distSq;
                    farthestComp = comp;
                }
            }
        }
    }

    if (farthestComp) {
        int vid = farthestComp->GetVirtualId();
        int vIndex = farthestComp->GetVariationIndex();
        if (vid >= 0 && vIndex >= 0 && vIndex < variations_.size()) {
            variations_[vIndex].virtualManager->Demote(vid);
            return true;
        }
    }
    return false;
}

void DebrisManagerComponent::MarkForDestroy(int virtualId, int variationIndex) {
    // Update ループ中の Sparse Set 書き換えによる競合を防ぐため、フレーム末尾で一括削除するキューへ積む
    std::lock_guard<std::mutex> lock(debrisListsMutex_);
    pendingDestroys_.push_back({virtualId, variationIndex});
}

std::vector<DebrisComponent*>* DebrisManagerComponent::GetDebrisList(DebrisState state) {
    // 状態ごとの更新リストへ O(1) でアクセスするディスパッチテーブル
    using DebrisListMemberPtr = std::vector<DebrisComponent*> DebrisManagerComponent::*;
    static const std::unordered_map<DebrisState, DebrisListMemberPtr> kStateListMap = {
        {DebrisState::Idle, &DebrisManagerComponent::activeIdleDebris_},
        {DebrisState::Pulled, &DebrisManagerComponent::pulledDebris_},
        {DebrisState::Orbiting, &DebrisManagerComponent::orbitingDebris_},
        {DebrisState::BossOrbiting, &DebrisManagerComponent::bossOrbitingDebris_},
        {DebrisState::Thrown, &DebrisManagerComponent::thrownDebris_},
    };

    if (auto it = kStateListMap.find(state); it != kStateListMap.end()) {
        return &(this->*(it->second));
    }
    return nullptr;
}

void DebrisManagerComponent::RegisterDebris(DebrisComponent* debris, DebrisState state) {
    std::lock_guard<std::mutex> lock(debrisListsMutex_);
    if (auto* list = GetDebrisList(state)) {
        list->push_back(debris);
    }
}

void DebrisManagerComponent::UnregisterDebris(DebrisComponent* debris, DebrisState state) {
    // 状態別リストは順序不問のため、EraseSwap（末尾スワップ削除）で O(1) 除外する
    std::lock_guard<std::mutex> lock(debrisListsMutex_);
    if (auto* list = GetDebrisList(state)) {
        Irufemi::Container::EraseSwap(*list, debris);
    }
}

void DebrisManagerComponent::AssignHaloSlotForPull(DebrisComponent* debris) {
    // 引き寄せ開始時点で、既存周回中・引き寄せ中ガレキの角度分布から最も空きギャップが大きい角度と
    // 上下2段バランス（下段:胸高さ / 上段:肩〜頭上）を算出して着地スロットを事前予約する。
    if (!debris) {
        return;
    }

    constexpr float kTwoPi = Irufemi::Math::PI * 2.0f;
    auto normalizeAngle = [&](float a) {
        if (!std::isfinite(a)) {
            return 0.0f;
        }
        float r = std::fmod(a, kTwoPi);
        return (r < 0.0f) ? (r + kTwoPi) : r;
    };

    std::vector<float> usedPhases;
    int tier0Count = 0;
    int tier1Count = 0;

    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        usedPhases.reserve(orbitingDebris_.size() + pulledDebris_.size());

        for (auto* d : orbitingDebris_) {
            if (!d || d == debris) {
                continue;
            }
            usedPhases.push_back(normalizeAngle(d->GetOrbitAngle() - sharedOrbitPhase_));
            if (d->GetOrbitTier() == 0) {
                ++tier0Count;
            } else {
                ++tier1Count;
            }
        }
        for (auto* d : pulledDebris_) {
            if (!d || d == debris || !d->HasHaloSlot()) {
                continue;
            }
            usedPhases.push_back(normalizeAngle(d->GetOrbitSlotPhaseOffset()));
            if (d->GetOrbitTier() == 0) {
                ++tier0Count;
            } else {
                ++tier1Count;
            }
        }
    }

    // 下段（胸高さ）と上段（肩〜頭上）が常に交互バランスになるよう少ない段を選択
    int chosenTier = (tier0Count <= tier1Count) ? 0 : 1;

    float chosenPhase = 0.0f; // 1個目は自機の右横へスマートに着地
    if (!usedPhases.empty()) {
        std::sort(usedPhases.begin(), usedPhases.end());
        float bestGap = -1.0f;
        float bestMid = 0.0f;
        const size_t n = usedPhases.size();
        for (size_t i = 0; i < n; ++i) {
            float a = usedPhases[i];
            float b = (i + 1 < n) ? usedPhases[i + 1] : (usedPhases[0] + kTwoPi);
            float gap = b - a;
            if (gap > bestGap) {
                bestGap = gap;
                bestMid = normalizeAngle(a + gap * 0.5f);
            }
        }
        chosenPhase = bestMid;
    }

    debris->SetHaloSlot(chosenPhase, chosenTier);
}

void DebrisManagerComponent::UpdatePulledDebris(float deltaTime) {
    float catchDistSq = GetCatchDistanceSq();
    float pullSpeed = GetDebrisPullSpeed();

    // 並列 Update 中の状態遷移によるリスト書き換えを避けるためスナップショットを取得してから走査する
    std::vector<DebrisComponent*> pulledSnapshot;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        pulledSnapshot = pulledDebris_;
    }

    // ループ途中で SetState() するとリスト構造が変わるため、キャッチ完了分は一旦別配列へ集約してから遷移させる
    std::vector<DebrisComponent*> caughtDebris;

    for (int i = static_cast<int>(pulledSnapshot.size()) - 1; i >= 0; --i) {
        DebrisComponent* debris = pulledSnapshot[i];
        if (!debris || !debris->GetGameObject() || debris->GetState() != DebrisState::Pulled) {
            continue;
        }

        if (!debris->HasHaloSlot()) {
            AssignHaloSlotForPull(debris);
        }

        if (auto target = debris->GetTarget().lock()) {
            if (auto targetTransform = target->GetComponent<Irufemi::TransformComponent>()) {
                if (debris->UpdatePullMovement(targetTransform, sharedOrbitPhase_, pullSpeed, catchDistSq, deltaTime)) {
                    caughtDebris.push_back(debris);
                }
            }
        }
    }

    for (auto* debris : caughtDebris) {
        if (!debris || debris->GetState() != DebrisState::Pulled) {
            continue;
        }
        if (auto target = debris->GetTarget().lock()) {
            if (auto targetTransform = target->GetComponent<Irufemi::TransformComponent>()) {
                debris->InitializeOrbitTransition(targetTransform);
            }
        }
        if (auto debrisTransform = debris->GetTransform()) {
            SpawnCaptureRipple(debrisTransform->GetWorldPosition());
        }
        debris->SetState(DebrisState::Orbiting);
    }
}

void DebrisManagerComponent::InitializeCaptureRipplePool() {
    if (!captureRipplePool_.empty() || !gameObject_) {
        return;
    }

    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    // プールサイズは自機のガレキ所持最大数を動的参照（Single Source of Truth）
    int poolSize = 10;
    if (auto playerObj = scene->FindGameObject("Player")) {
        if (auto gravityPlayer = playerObj->GetComponent<GravityPlayerComponent>()) {
            poolSize = (std::max)(1, gravityPlayer->GetMaxOrbitCount());
        }
    }

    // BaseScene の並列 Update 下で PlayerCart スレッドとの競合を完全に避けるため、
    // DebrisManager 自身の子として保持し、レール前進追従は毎フレームの cartDelta 加算で行う
    auto parentObj = gameObject_->shared_from_this();

    captureRipplePool_.reserve(static_cast<size_t>(poolSize));
    const float diameter = captureRippleWorldRadius_ * 2.0f;

    for (int i = 0; i < poolSize; ++i) {
        auto rippleObj = std::make_shared<Irufemi::GameObject>("CaptureRipplePlane_" + std::to_string(i));
        rippleObj->SetIsSerializable(false);
        rippleObj->SetHideInHierarchy(true);

        if (auto t = rippleObj->GetTransform()) {
            t->SetPosition({0.0f, 0.0f, 0.0f});
            t->SetScale({diameter, diameter, 1.0f});
        }

        auto prim = rippleObj->AddComponent<Irufemi::PrimitiveRendererComponent>();
        auto maskComp = rippleObj->AddComponent<Irufemi::EffectMaskComponent>();

        // 先にシーンツリーへ接続してから PrimitiveRendererComponent の初期化完了を保証し、
        // 完全透過 Plane 設定（SetTexture("") / SetEnableLighting(false) / alpha=0）を確実に反映する
        parentObj->AddChild(rippleObj);
        if (!prim->GetRenderable()) {
            prim->Initialize();
        }
        prim->SetShape(Irufemi::PrimitiveType::Plane);
        prim->SetTexture("");
        prim->SetEnableLighting(false);
        prim->SetColor({0.0f, 0.85f, 1.0f, 0.0f});
        prim->SetIsTransparent(true);
        // マスク書き込み専用PSO: Color/Normal/Material/Velocity を保護しつつ SV_TARGET1(Mask) のみ書き込む
        prim->SetCustomPSO("EffectMaskOnly", Irufemi::BlendMode::kBlendModeNone,
                           Irufemi::PSOManager::DepthWrite::Disable, Irufemi::PSOManager::CullMode::None);

        maskComp->SetCustomEffectType(static_cast<int>(PostProcessMode::GravityDistortion));
        maskComp->SetEnableEffectMask(false);
        rippleObj->SetIsActive(false);

        CaptureRippleInstance inst;
        inst.obj = rippleObj;
        inst.maskComp = maskComp.get();
        inst.worldPos = {0.0f, 0.0f, 0.0f};
        inst.isActive = false;
        inst.elapsed = 0.0f;
        inst.duration = captureRippleDuration_;
        captureRipplePool_.push_back(std::move(inst));
    }
}

void DebrisManagerComponent::SpawnCaptureRipple(const Irufemi::Vector3& worldPos) {
    if (captureRipplePool_.empty()) {
        InitializeCaptureRipplePool();
    }
    if (captureRipplePool_.empty()) {
        return;
    }

    // 非アクティブなスロットを優先使用し、全使用中のみ最も経過時間の長いスロットを再利用
    CaptureRippleInstance* selected = nullptr;
    float maxElapsed = -1.0f;
    for (auto& inst : captureRipplePool_) {
        if (!inst.isActive) {
            selected = &inst;
            break;
        }
        if (inst.elapsed > maxElapsed) {
            maxElapsed = inst.elapsed;
            selected = &inst;
        }
    }
    if (!selected || !selected->obj || !selected->maskComp) {
        return;
    }

    selected->isActive = true;
    selected->elapsed = 0.0f;
    selected->duration = (std::max)(0.05f, captureRippleDuration_);
    selected->worldPos = worldPos;
    selected->obj->SetIsActive(true);

    if (auto t = selected->obj->GetTransform()) {
        const float diameter = captureRippleWorldRadius_ * 2.0f;
        t->SetWorldPosition(worldPos);
        t->SetWorldScale({diameter, diameter, 1.0f});
    }

    selected->maskComp->SetCustomEffectType(static_cast<int>(PostProcessMode::GravityDistortion));
    selected->maskComp->SetEnableEffectMask(true);

    // 発火フレームの初期パラメータを即時同期（1フレーム遅延によるデフォルト描画を防止）
    UpdateCaptureRipples(0.0f, {0.0f, 0.0f, 0.0f});
}

void DebrisManagerComponent::UpdateCaptureRipples(float deltaTime, const Irufemi::Vector3& cartDelta) {
    if (captureRipplePool_.empty()) {
        return;
    }

    auto engine = GetEngine();
    auto camMgr = engine ? engine->GetCameraManager() : nullptr;
    auto camera = camMgr ? camMgr->GetActiveCamera() : nullptr;

    Irufemi::Matrix4x4 viewMat{};
    Irufemi::Matrix4x4 viewProj{};
    Irufemi::Vector3 camRot{0.0f, 0.0f, 0.0f};
    float halfTanFov = 0.41421356f; // tan(45deg / 2)
    if (camera) {
        viewMat = camera->GetViewMatrix();
        viewProj = camera->GetViewProjectionMatrix3D();
        camRot = camera->GetRotate();
        halfTanFov = (std::max)(std::tan(camera->GetFovY() * 0.5f), 0.05f);
    }

    const float diameter = captureRippleWorldRadius_ * 2.0f;

    for (size_t slotIdx = 0; slotIdx < captureRipplePool_.size(); ++slotIdx) {
        auto& inst = captureRipplePool_[slotIdx];
        if (!inst.isActive) {
            continue;
        }
        if (!inst.obj || !inst.maskComp) {
            inst.isActive = false;
            continue;
        }

        inst.elapsed += deltaTime;
        if (inst.elapsed >= inst.duration) {
            inst.isActive = false;
            inst.elapsed = 0.0f;
            inst.maskComp->SetEnableEffectMask(false);
            inst.obj->SetIsActive(false);
            continue;
        }

        auto t = inst.obj->GetTransform();
        if (!t || !camera) {
            continue;
        }

        // レール前進移動量（cartDelta）を同期加算し、カメラ正面を向くビルボード姿勢へ更新
        inst.worldPos = inst.worldPos + cartDelta;
        t->SetWorldPosition(inst.worldPos);
        t->SetWorldRotation(camRot);
        t->SetWorldScale({diameter, diameter, 1.0f});

        const Irufemi::Vector3 worldPos = inst.worldPos;
        const Irufemi::Vector3 viewPos = Irufemi::Math::Transform(worldPos, viewMat);
        const float depth = viewPos.z;

        PostProcessManager::CustomEffectParams cParams{};
        if (depth <= 0.15f) {
            // カメラ背後・ニアクリップ直近時は安全に歪曲無効化
            cParams.param1 = 0.0f;
            cParams.param3 = 0.001f;
            inst.maskComp->SetCustomParams(cParams);
            continue;
        }

        const Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);
        const float centerU = (clipPos.x + 1.0f) * 0.5f;
        const float centerV = (1.0f - clipPos.y) * 0.5f;

        // ワールド半径 R_world に対応する等方UV空間最大半径 R_uv を厳密算出（Planeエッジ見切れゼロ）
        const float radiusUV = captureRippleWorldRadius_ / (2.0f * depth * halfTanFov);
        const float maxRadiusUV = radiusUV * 0.88f;
        const float progress = std::clamp(inst.elapsed / inst.duration, 0.0f, 1.0f);
        const float slotSeed = static_cast<float>(slotIdx + 1) * 0.73f;

        cParams.color1 = {centerU, centerV, progress, slotSeed};
        cParams.param1 = captureRippleIntensity_;
        cParams.param2 = maxRadiusUV;
        cParams.param3 = 1.0f; // > 0 で個別3D局所重力異常モード有効
        cParams.param4 = captureRippleChromatic_;
        inst.maskComp->SetCustomParams(cParams);
    }
}

void DebrisManagerComponent::ResetAllCaptureRipples() {
    for (auto& inst : captureRipplePool_) {
        inst.isActive = false;
        inst.elapsed = 0.0f;
        if (inst.maskComp) {
            inst.maskComp->SetEnableEffectMask(false);
        }
        if (inst.obj) {
            inst.obj->SetIsActive(false);
        }
    }
}

void DebrisManagerComponent::UpdateOrbitingDebris(float deltaTime, const Irufemi::Vector3& cartDelta) {
    float orbitSpeed = GetDebrisOrbitSpeed();

    std::vector<DebrisComponent*> orbitingSnapshot;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        orbitingSnapshot = orbitingDebris_;
    }

    // 2個以上の周回時は現在の並び順を保ったまま等間隔（2π / N）の目標角を算出して滑らかに再整列
    // （投擲で歯抜けになってもワープや交差なしで美しい Halo リングを維持）
    if (orbitingSnapshot.size() >= 2) {
        constexpr float kTwoPi = Irufemi::Math::PI * 2.0f;
        auto normalizeAngle = [&](float a) {
            if (!std::isfinite(a)) {
                return 0.0f;
            }
            float r = std::fmod(a, kTwoPi);
            return (r < 0.0f) ? (r + kTwoPi) : r;
        };

        std::vector<std::pair<float, DebrisComponent*>> sorted;
        sorted.reserve(orbitingSnapshot.size());
        for (auto* debris : orbitingSnapshot) {
            if (!debris || !debris->GetGameObject() || debris->GetState() != DebrisState::Orbiting) {
                continue;
            }
            sorted.emplace_back(normalizeAngle(debris->GetOrbitAngle() - sharedOrbitPhase_), debris);
        }

        if (sorted.size() >= 2) {
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

            const size_t n = sorted.size();
            const float step = kTwoPi / static_cast<float>(n);
            float sumSin = 0.0f;
            float sumCos = 0.0f;
            for (size_t i = 0; i < n; ++i) {
                float shift = sorted[i].first - step * static_cast<float>(i);
                sumSin += std::sin(shift);
                sumCos += std::cos(shift);
            }
            const float baseShift = std::atan2(sumSin, sumCos);

            for (size_t i = 0; i < n; ++i) {
                float targetAngle = sharedOrbitPhase_ + baseShift + step * static_cast<float>(i);
                sorted[i].second->SetTargetOrbitAngle(targetAngle);
            }
        } else if (sorted.size() == 1) {
            sorted[0].second->ClearTargetOrbitAngle();
        }
    } else {
        // 単独周回時は再整列ターゲットを解除し、現在の公転角から自由に公転継続
        for (auto* debris : orbitingSnapshot) {
            if (debris) {
                debris->ClearTargetOrbitAngle();
            }
        }
    }

    for (int i = static_cast<int>(orbitingSnapshot.size()) - 1; i >= 0; --i) {
        DebrisComponent* debris = orbitingSnapshot[i];
        if (!debris || !debris->GetGameObject() || debris->GetState() != DebrisState::Orbiting) {
            continue;
        }

        if (auto target = debris->GetTarget().lock()) {
            if (auto targetTransform = target->GetComponent<Irufemi::TransformComponent>()) {
                debris->UpdatePlayerOrbit(targetTransform, cartDelta, orbitSpeed, deltaTime);
            }
        }
    }
}

void DebrisManagerComponent::UpdateBossOrbitingDebris(float deltaTime) {
    float shieldRotationSpeed = 1.0f;
    float currentRadiusBase = GetBossShieldRadius();

    std::vector<DebrisComponent*> bossSnapshot;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        bossSnapshot = bossOrbitingDebris_;
    }

    for (int i = static_cast<int>(bossSnapshot.size()) - 1; i >= 0; --i) {
        DebrisComponent* debris = bossSnapshot[i];
        if (!debris || !debris->GetGameObject() || debris->GetState() != DebrisState::BossOrbiting) {
            continue;
        }

        if (auto target = debris->GetTarget().lock()) {
            if (auto targetTransform = target->GetComponent<Irufemi::TransformComponent>()) {
                debris->UpdateBossShieldOrbit(targetTransform->GetWorldPosition(), currentRadiusBase,
                                              shieldRotationSpeed, deltaTime);
            }
        }
    }
}

void DebrisManagerComponent::UpdateThrownDebris(float deltaTime) {
    float throwSpeed = GetDebrisThrowSpeed();
    float maxDistSq = GetMaxThrowDistanceSq();
    EffectManagerComponent* effectManager = nullptr;
    auto engine = GetEngine();
    auto voxelManager = engine ? engine->GetVoxelParticleManager() : nullptr;

    if (gameObject_ && gameObject_->GetScene()) {
        if (auto go = gameObject_->GetScene()->FindGameObject("EffectManager")) {
            effectManager = go->GetComponent<EffectManagerComponent>();
        }
    }

    std::vector<DebrisComponent*> thrownSnapshot;
    {
        std::lock_guard<std::mutex> lock(debrisListsMutex_);
        thrownSnapshot = thrownDebris_;
    }

    for (int i = static_cast<int>(thrownSnapshot.size()) - 1; i >= 0; --i) {
        DebrisComponent* debris = thrownSnapshot[i];
        if (!debris || !debris->GetGameObject() || debris->GetState() != DebrisState::Thrown) {
            continue;
        }
        auto transform = debris->GetTransform();
        if (!transform) {
            continue;
        }

        if (auto target = debris->GetTarget().lock()) {
            if (target->GetIsActive()) {
                auto targetTransform = target->GetComponent<Irufemi::TransformComponent>();
                if (targetTransform) {
                    Irufemi::Vector3 targetPos = targetTransform->GetWorldPosition();
                    Irufemi::Vector3 pos = transform->GetWorldPosition();
                    Irufemi::Vector3 diff = {targetPos.x - pos.x, targetPos.y - pos.y, targetPos.z - pos.z};
                    float len = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
                    float moveDist = throwSpeed * deltaTime;
                    // 到達判定（フレーム移動距離以内、または近接2.5m以内）
                    if (len <= (std::max)(moveDist, 2.5f)) {
                        // 物理コリジョンとの競合による多重ダメージを防止
                        if (!debris->ConsumeHitAuthority()) {
                            // 既に物理コライダー側でヒット・適用済みの場合は、敵前でのスタック・残留を防ぐため安全に回収
                            MarkForRelease(debris->GetGameObject()->shared_from_this());
                            if (debris->GetVirtualId() >= 0) {
                                MarkForDestroy(debris->GetVirtualId(), debris->GetVariationIndex());
                            }
                            continue;
                        }

                        pos = targetPos;
                        transform->SetWorldPosition(pos);

                        // ターゲット種別に応じた直撃ヒットストップ＆カメラシェイク＆破砕SE
                        float hitStopSec = 0.035f;
                        float shakeIntensity = 0.35f;
                        float shakeDurationSec = 0.14f;
                        if (auto damageable = target->GetComponentByInterface<IDamageable>()) {
                            if (damageable->GetDamageableType() == DamageableType::Boss) {
                                hitStopSec = 0.055f;
                                shakeIntensity = 0.55f;
                                shakeDurationSec = 0.18f;
                            }
                        }

                        if (engine) {
                            engine->TriggerHitStop(hitStopSec);
                        }
                        SoundHelper::Play(GameSE::DebrisShatter, 0.85f, 1.0f);

                        if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
                            if (auto mainCam = scene->FindGameObject("MainCamera")) {
                                if (auto shake = mainCam->GetComponent<Irufemi::CameraShakeComponent>()) {
                                    shake->PlayShakeSeconds(shakeIntensity, shakeDurationSec, 18.0f);
                                }
                            }
                        }

                        // ターゲットへのダメージ適用（シールドまたは敵本体）
                        if (auto debrisComp = target->GetComponent<DebrisComponent>()) {
                            if (debrisComp->GetState() == DebrisState::BossOrbiting) {
                                debrisComp->DestroyAsShield();
                            }
                        } else if (auto damageable = target->GetComponentByInterface<IDamageable>()) {
                            float damage = debris->GetEnemyDamage();
                            if (damageable->GetDamageableType() == DamageableType::Boss) {
                                damage = debris->GetBossDamage();
                            }
                            damageable->TakeDamage(damage);
                        }

                        // ヒット演出（エフェクト＋ボクセル破砕を関数化呼び出し）
                        debris->PlayBreakEffect(pos);

                        // ガレキをプールへ安全に返却
                        MarkForRelease(debris->GetGameObject()->shared_from_this());
                        if (debris->GetVirtualId() >= 0) {
                            MarkForDestroy(debris->GetVirtualId(), debris->GetVariationIndex());
                        }
                        continue;
                    } else if (len > 0.001f) {
                        debris->SetThrowDirection({diff.x / len, diff.y / len, diff.z / len});
                    }
                }
            }
        }

        Irufemi::Vector3 pos;
        if (debris->UpdateThrownMovement(throwSpeed, maxDistSq, deltaTime, pos)) {
            debris->PlayBreakEffect(pos);
            MarkForRelease(debris->GetGameObject()->shared_from_this());
        }
    }
}
