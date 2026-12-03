#include "Environment/DebrisManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h"
#include "Framework/Utility/ConsoleCommandSystem.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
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

void DebrisManagerComponent::SpawnDebrisCluster(const Irufemi::Vector3& centerPos, int count, float spreadRadius,
                                                const std::string& specificVariationId) {
    if (count <= 0 || variations_.empty()) {
        return;
    }

    int forcedIndex = -1;
    if (!specificVariationId.empty()) {
        for (size_t v = 0; v < variations_.size(); ++v) {
            if (variations_[v].id == specificVariationId) {
                forcedIndex = static_cast<int>(v);
                break;
            }
        }
    }

    int totalWeight = 0;
    if (forcedIndex < 0) {
        for (const auto& var : variations_) {
            totalWeight += var.spawnWeight;
        }
        if (totalWeight <= 0) {
            return;
        }
    }

    for (int i = 0; i < count; ++i) {
        float offsetX = Irufemi::Random::GeneratorFloat(-spreadRadius, spreadRadius);
        float offsetY = Irufemi::Random::GeneratorFloat(-spreadRadius * 0.5f, spreadRadius * 0.5f);
        float offsetZ = Irufemi::Random::GeneratorFloat(-spreadRadius, spreadRadius);

        Irufemi::Vector3 pos = {centerPos.x + offsetX, centerPos.y + offsetY, centerPos.z + offsetZ};

        int selectedIndex = forcedIndex;
        if (selectedIndex < 0) {
            int randW = static_cast<int>(Irufemi::Random::GeneratorUint64(0, totalWeight - 1));
            int currentW = 0;
            for (size_t v = 0; v < variations_.size(); ++v) {
                currentW += variations_[v].spawnWeight;
                if (randW <= currentW) {
                    selectedIndex = static_cast<int>(v);
                    break;
                }
            }
        }

        if (selectedIndex < 0 || selectedIndex >= static_cast<int>(variations_.size())) {
            continue;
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

    // --- ピラー1: 前方自動補充と後方リサイクル ---
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (autoSupplyEnabled_ && scene && deltaTime > 0.0f) {
        supplyTimer_ += deltaTime;
        if (supplyTimer_ >= supplyCheckInterval_) {
            supplyTimer_ = 0.0f;

            auto playerObj = scene->FindGameObject("Player");
            if (playerObj) {
                if (auto pt = playerObj->GetComponent<Irufemi::TransformComponent>()) {
                    Irufemi::Vector3 playerPos = pt->GetWorldPosition();

                    // 1. 自機後方に外れたガレキをリサイクル
                    for (auto& var : variations_) {
                        if (!var.virtualManager) {
                            continue;
                        }
                        while (!var.activeIds.empty()) {
                            int oldestId = var.activeIds.front();
                            if (const auto* inst = var.virtualManager->GetInstance(oldestId)) {
                                // 実体化（Promote中＝プレイヤー所持中やボスシールド）のガレキは空間キューからデタッチして実体を保護
                                if (inst->isPromoted) {
                                    var.activeIds.pop();
                                    continue;
                                }

                                if (inst->position.z < playerPos.z - recycleBehindDistance_) {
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

                    // 2. 有効ガレキ数をカウントして不足分を補充
                    int activeCount = 0;
                    for (const auto& var : variations_) {
                        activeCount += static_cast<int>(var.activeIds.size());
                    }

                    if (activeCount < targetFieldCount_) {
                        int needed = targetFieldCount_ - activeCount;
                        SpawnDebrisInFrontOfPlayer((std::min)(needed, 6)); // スムーズに分散補充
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
    float bestDistSq = radius * radius;
    std::shared_ptr<Irufemi::GameObject> bestObj = nullptr;

    // 1. 実体化されている Idle がれき（環境物破壊等で発生したもの）を最優先で探索
    // 無効になった要素を std::erase_if で一括クリーンアップ (O(N))
    std::erase_if(activeIdleDebris_, [](DebrisComponent* comp) {
        return !comp || !comp->GetGameObject() || !comp->GetGameObject()->GetIsActive();
    });

    for (auto* comp : activeIdleDebris_) {
        if (comp->GetState() == DebrisState::Idle) {
            if (auto t = comp->GetGameObject()->GetTransform()) {
                Irufemi::Vector3 d = t->GetWorldPosition() - pos;
                float distSq = d.x * d.x + d.y * d.y + d.z * d.z;
                if (distSq <= bestDistSq) {
                    bestDistSq = distSq;
                    bestObj = comp->GetGameObject()->shared_from_this();
                }
            }
        }
    }

    if (bestObj) {
        return bestObj;
    }

    // 2. 実体が範囲内になければ、未実体化（!isPromoted_）の仮想インスタンスから最も近いものを探索
    int bestId = -1;
    int bestVarIndex = -1;

    for (size_t v = 0; v < variations_.size(); ++v) {
        auto& virtualInstances = variations_[v].virtualManager->GetDenseInstances();
        for (const auto& vi : virtualInstances) {
            if (!vi.isDestroyed && !vi.isPromoted) {
                float dx = vi.position.x - pos.x;
                float dy = vi.position.y - pos.y;
                float dz = vi.position.z - pos.z;
                float distSq = dx * dx + dy * dy + dz * dz;
                if (distSq <= bestDistSq) {
                    bestDistSq = distSq;
                    bestId = vi.id;
                    bestVarIndex = static_cast<int>(v);
                }
            }
        }
    }

    if (bestId >= 0 && bestVarIndex >= 0) {
        auto obj = variations_[bestVarIndex].virtualManager->Promote(bestId);
        if (!obj) {
            if (DemoteFarthestIdleDebris(pos)) {
                obj = variations_[bestVarIndex].virtualManager->Promote(bestId);
            }
        }
        if (obj) {
            auto comp = obj->GetComponent<DebrisComponent>();
            if (comp) {
                comp->SetVirtualId(bestId);
                comp->SetVariationIndex(bestVarIndex);
                comp->SetManager(this);
                comp->ResetForPool();
                comp->SetState(DebrisState::Idle, true);
            }
            return obj;
        }
    }
    return nullptr;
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
