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
#include "Player/TargetableComponent.h"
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
    RegisterProperty("Catch Distance Sq", &catchDistanceSq_);
    RegisterProperty("Boss Shield Radius", &bossShieldRadius_);

    RegisterProperty("Debris Base Scale", &debrisBaseScale_);
    RegisterProperty("Debris Collider Radius", &colliderRadius_);
    RegisterProperty("Debris Aura Scale", &auraScale_);
    RegisterProperty("Max Throw Distance", &maxThrowDistance_);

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
            effectMask->SetCustomEffectType(31);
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

        var.virtualManager->Setup(var.maxPoolSize, var.maxVirtualCount + 500, debrisFactory);
        var.animDataList.resize(var.maxVirtualCount + 500);

        // セマンティックID: effectType=1.0 (Debrisカテゴリ), effectParam=0.0 (個別スロット非消費), enableMask=true
        var.virtualManager->SetDefaultEffectAttributes(1.0f, 0.0f, true);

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
}

void DebrisManagerComponent::ClearAllDebris() {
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
                            hasInitialClusterSpawned_ = true;
                            // 開幕直後に迷わず回収できる前方2箇所へ初期補給クラスターを事前配置
                            spawnClusterAlongSpline(currentDist + 34.0f, 3.5f);
                            spawnClusterAlongSpline(currentDist + 82.0f, 5.0f);
                            nextClusterSpawnDist_ = currentDist + clusterSpawnInterval_;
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
        UpdatePulledDebris(deltaTime);
        UpdateOrbitingDebris(deltaTime);
        UpdateBossOrbitingDebris(deltaTime);
        UpdateThrownDebris(deltaTime);

        // --- 未回収（Idle状態）ガレキの微細ホバリング＆タンブリング自転 ---
        for (auto& var : variations_) {
            if (!var.virtualManager) {
                continue;
            }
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

    for (auto& debris : pendingReleases_) {
        ReleaseDebris(debris);
    }
    pendingReleases_.clear();

    for (auto& pair : pendingDestroys_) {
        NotifyDestroyed(pair.first, pair.second);
    }
    pendingDestroys_.clear();
}

std::shared_ptr<Irufemi::GameObject> DebrisManagerComponent::GetDebris(int variationIndex) {
    if (variations_.empty()) {
        return nullptr;
    }

    if (variationIndex < 0 || variationIndex >= static_cast<int>(variations_.size())) {
        variationIndex = 0; // 範囲外時は安全にデフォルト0番へフォールバック
    }

    auto& var = variations_[variationIndex];
    int id = var.virtualManager->AddVirtualInstance({0, 0, 0}, {0, 0, 0}, {0.5f, 0.5f, 0.5f});
    auto obj = var.virtualManager->Promote(id);
    if (!obj) {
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
        comp->ResetForPool();

        int vid = comp->GetVirtualId();
        int vIndex = comp->GetVariationIndex();
        if (vid >= 0 && vIndex >= 0 && vIndex < variations_.size()) {
            variations_[vIndex].virtualManager->Demote(vid);
        } else if (vIndex >= 0 && vIndex < variations_.size()) {
            variations_[vIndex].virtualManager->ReleaseGameObject(debris);
        } else {
            debris->SetIsActive(false);
        }
    }
}

void DebrisManagerComponent::MarkForRelease(std::shared_ptr<Irufemi::GameObject> debris) {
    if (debris) {
        pendingReleases_.push_back(debris);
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

    // 1. 実体化済み Idle ガレキを評価
    for (const auto* comp : activeIdleDebris_) {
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

    // 2. 仮想インスタンスならピンポイントで Promote して返す
    if (candidate.virtualId >= 0 && candidate.variationIndex >= 0 &&
        candidate.variationIndex < static_cast<int>(variations_.size())) {
        auto& var = variations_[candidate.variationIndex];
        if (!var.virtualManager) {
            return nullptr;
        }
        auto obj = var.virtualManager->Promote(candidate.virtualId);
        if (!obj) {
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

    // 1. 実体化 Idle ガレキを検索
    for (const auto* comp : activeIdleDebris_) {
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
    float maxDistSq = -1.0f;
    DebrisComponent* farthestComp = nullptr;

    for (auto* comp : activeIdleDebris_) {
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
    pendingDestroys_.push_back({virtualId, variationIndex});
}

std::vector<DebrisComponent*>* DebrisManagerComponent::GetDebrisList(DebrisState state) {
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
    if (auto* list = GetDebrisList(state)) {
        list->push_back(debris);
    }
}

void DebrisManagerComponent::UnregisterDebris(DebrisComponent* debris, DebrisState state) {
    if (auto* list = GetDebrisList(state)) {
        Irufemi::Container::EraseSwap(*list, debris);
    }
}

void DebrisManagerComponent::UpdatePulledDebris(float deltaTime) {
    float catchDistSq = GetCatchDistanceSq();
    float pullSpeed = GetDebrisPullSpeed();

    std::vector<DebrisComponent*> caughtDebris;

    for (int i = (int)pulledDebris_.size() - 1; i >= 0; --i) {
        DebrisComponent* debris = pulledDebris_[i];
        if (!debris || !debris->GetGameObject()) {
            continue;
        }

        if (auto target = debris->GetTarget().lock()) {
            if (auto targetTransform = target->GetComponent<Irufemi::TransformComponent>()) {
                if (debris->UpdatePullMovement(targetTransform, pullSpeed, catchDistSq, deltaTime)) {
                    caughtDebris.push_back(debris);
                }
            }
        }
    }

    for (auto* debris : caughtDebris) {
        if (auto target = debris->GetTarget().lock()) {
            if (auto targetTransform = target->GetComponent<Irufemi::TransformComponent>()) {
                debris->InitializeOrbitTransition(targetTransform);
            }
        }
        debris->SetState(DebrisState::Orbiting);
    }
}

void DebrisManagerComponent::UpdateOrbitingDebris(float deltaTime) {
    float orbitSpeed = GetDebrisOrbitSpeed();

    for (int i = (int)orbitingDebris_.size() - 1; i >= 0; --i) {
        DebrisComponent* debris = orbitingDebris_[i];
        if (!debris || !debris->GetGameObject()) {
            continue;
        }

        if (auto target = debris->GetTarget().lock()) {
            if (auto targetTransform = target->GetComponent<Irufemi::TransformComponent>()) {
                debris->UpdatePlayerOrbit(targetTransform, orbitSpeed, deltaTime);
            }
        }
    }
}

void DebrisManagerComponent::UpdateBossOrbitingDebris(float deltaTime) {
    float shieldRotationSpeed = 1.0f;
    float currentRadiusBase = GetBossShieldRadius();

    for (int i = (int)bossOrbitingDebris_.size() - 1; i >= 0; --i) {
        DebrisComponent* debris = bossOrbitingDebris_[i];
        if (!debris || !debris->GetGameObject()) {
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

    for (int i = (int)thrownDebris_.size() - 1; i >= 0; --i) {
        DebrisComponent* debris = thrownDebris_[i];
        if (!debris || !debris->GetGameObject()) {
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
