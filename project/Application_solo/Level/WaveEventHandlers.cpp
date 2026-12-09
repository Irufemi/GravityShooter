#include "Level/WaveEventHandlers.h"
#include <cstdint>
#include "Level/EnemyBuilder.h"
#include "Combat/EnemySpawnerComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/SceneManager.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include "Core/Utility/Log.h"
#include "Level/WaveManagerComponent.h"
#include "Framework/Component/Logic/SpawnPointComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Renderer/Object/3D/StaticModelObject/StaticModelObject.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "Core/Math/Vector2.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Core/Math/MathFunction.h"
#include <filesystem>
#include <iostream>

using namespace Irufemi;

namespace {
constexpr float kDefaultFormationSpacing = 5.0f;
constexpr float kDefaultCombatDuration = 7.5f;
constexpr float kDefaultTargetDistance = 65.0f;
constexpr float kDefaultShootInterval = 1.8f;
constexpr float kDefaultBulletSpeed = 32.0f;
constexpr float kDefaultEnemySpeed = 15.0f;
constexpr float kDefaultShieldRadius = 3.5f;

#if defined(_DEBUG) || defined(EditorMode) || defined(DEVELOPMENT)
const Irufemi::Vector3 kDefaultPreviewBaseScale = {1.2f, 1.2f, 1.2f};
constexpr float kDefaultPreviewColliderRadius = 2.0f;
const Irufemi::Vector4 kPreviewSphereColor = {0.0f, 1.0f, 0.5f, 0.85f};
#endif
} // namespace

std::vector<Irufemi::Vector3> SpawnEnemyHandler::CalculateSpawnPositions(WaveManagerComponent* manager,
                                                                         const WaveEventData& data,
                                                                         const Irufemi::Vector3& railPos,
                                                                         const Irufemi::Vector3& railForward,
                                                                         const Irufemi::Vector3& railRight) {
    std::vector<Irufemi::Vector3> positions;

    // 1. GroupId / WaveId から SpawnPoint を取得
    std::string waveId = "Unknown";
    if (data.parameters.contains("WaveId")) {
        waveId = data.parameters["WaveId"].get<std::string>();
    } else if (data.parameters.contains("GroupId")) {
        waveId = data.parameters["GroupId"].get<std::string>();
    }

    Irufemi::Vector3 spawnPos = railPos;

    if (manager) {
        const auto& spawnPoints = manager->GetSpawnPoints(waveId);
        if (!spawnPoints.empty()) {
            // 見つかった最初のSpawnPointを基準座標として使用する
            if (auto t = spawnPoints[0]->GetGameObject()->GetComponent<Irufemi::TransformComponent>()) {
                spawnPos = t->GetPosition();
            }
        } else if (waveId != "Unknown") {
            Log::OutPutLog(std::cout, "[WaveManager] Warning: SpawnPoint with WaveId '" + waveId +
                                          "' not found in preview/execute.\n");
        }
    }

    // 2. OffsetFromRail の加算 (レール基準座標系: X = railRight, Y = 上方向(0,1,0), Z = railForward)
    if (data.parameters.contains("OffsetFromRail")) {
        const auto& offsetJson = data.parameters["OffsetFromRail"];
        float ox = offsetJson.value("x", 0.0f);
        float oy = offsetJson.value("y", 0.0f);
        float oz = offsetJson.value("z", 0.0f);

        Irufemi::Vector3 railUp = Irufemi::Math::Normalize(Irufemi::Math::Cross(railForward, railRight));
        spawnPos.x += railRight.x * ox + railUp.x * oy + railForward.x * oz;
        spawnPos.y += railRight.y * ox + railUp.y * oy + railForward.y * oz;
        spawnPos.z += railRight.z * ox + railUp.z * oy + railForward.z * oz;
    }

    int32_t count = 1;
    std::string formation = "Center";
    if (data.parameters.contains("Count")) {
        count = data.parameters["Count"].get<int32_t>();
    }
    if (data.parameters.contains("Formation")) {
        formation = data.parameters["Formation"].get<std::string>();
    }
    float formationSpacing = data.parameters.value("FormationSpacing", kDefaultFormationSpacing);

    for (int32_t i = 0; i < count; ++i) {
        Irufemi::Vector3 currentSpawnPos = spawnPos;
        // 簡単なフォーメーションの計算
        if (formation == "V_Shape" && count > 1) {
            if (i > 0) {
                float sideSign = (i % 2 == 0) ? 1.0f : -1.0f;
                float distanceBack = formationSpacing * ((i + 1) / 2);
                float distanceSide = formationSpacing * ((i + 1) / 2) * sideSign;
                currentSpawnPos.x += railRight.x * distanceSide - railForward.x * distanceBack;
                currentSpawnPos.y += railRight.y * distanceSide - railForward.y * distanceBack;
                currentSpawnPos.z += railRight.z * distanceSide - railForward.z * distanceBack;
            }
        } else if (formation == "Line" && count > 1) {
            float sideSign = (i % 2 == 0) ? 1.0f : -1.0f;
            float distanceSide = formationSpacing * ((i + 1) / 2) * sideSign;
            currentSpawnPos.x += railRight.x * distanceSide;
            currentSpawnPos.y += railRight.y * distanceSide;
            currentSpawnPos.z += railRight.z * distanceSide;
        }
        positions.push_back(currentSpawnPos);
    }

    return positions;
}

EnemySpawnerComponent* SpawnEnemyHandler::GetOrFindSpawner(WaveManagerComponent* manager) {
    if (!manager) {
        return nullptr;
    }
    return manager->GetEnemySpawner();
}

void SpawnEnemyHandler::Execute(WaveManagerComponent* manager, const WaveEventData& data,
                                const Irufemi::Vector3& railPos, const Irufemi::Vector3& railForward,
                                const Irufemi::Vector3& railRight) {
    auto positions = CalculateSpawnPositions(manager, data, railPos, railForward, railRight);
    Irufemi::Vector3 spawnRot = {0.0f, std::atan2(-railForward.x, -railForward.z), 0.0f};

    float combatDuration = data.parameters.value("CombatDuration", kDefaultCombatDuration);
    float targetDistance = data.parameters.value("TargetDistance", kDefaultTargetDistance);
    float scaleMultiplier = data.parameters.value("Scale", 1.0f);
    float shootInterval = data.parameters.value("ShootInterval", kDefaultShootInterval);
    float bulletSpeed = data.parameters.value("BulletSpeed", kDefaultBulletSpeed);
    float speed = data.parameters.value("Speed", kDefaultEnemySpeed);

    // プレイヤーのSplineFollowerComponentおよびスプラインを取得
    SplineFollowerComponent* playerFollower = nullptr;
    Irufemi::SplineComponent* spline = nullptr;
    if (manager && manager->GetGameObject()) {
        if (auto scene = manager->GetGameObject()->GetScene()) {
            auto cartObj = scene->FindGameObject("PlayerCart");
            if (!cartObj) {
                cartObj = scene->FindGameObject("Player");
            }
            if (cartObj) {
                playerFollower = cartObj->GetComponent<SplineFollowerComponent>();
                if (playerFollower) {
                    spline = playerFollower->GetCachedPath();
                }
            }
        }
    }

    float ox = 0.0f, oy = 0.0f, oz = 0.0f;
    if (data.parameters.contains("OffsetFromRail")) {
        const auto& offsetJson = data.parameters["OffsetFromRail"];
        ox = offsetJson.value("x", 0.0f);
        oy = offsetJson.value("y", 0.0f);
        oz = offsetJson.value("z", 0.0f);
    }
    std::string formation = data.parameters.value("Formation", "Center");
    float formationSpacing = data.parameters.value("FormationSpacing", kDefaultFormationSpacing);
    int32_t count = data.parameters.value("Count", 1);

    if (auto spawner = GetOrFindSpawner(manager)) {
        for (size_t i = 0; i < positions.size(); ++i) {
            const auto& pos = positions[i];

            float distanceBack = 0.0f;
            float distanceSide = 0.0f;
            if (formation == "V_Shape" && count > 1) {
                if (i > 0) {
                    float sideSign = (i % 2 == 0) ? 1.0f : -1.0f;
                    distanceBack = formationSpacing * static_cast<float>((i + 1) / 2);
                    distanceSide = formationSpacing * static_cast<float>((i + 1) / 2) * sideSign;
                }
            } else if (formation == "Line" && count > 1) {
                float sideSign = (i % 2 == 0) ? 1.0f : -1.0f;
                distanceSide = formationSpacing * static_cast<float>((i + 1) / 2) * sideSign;
            }

            float initialDistOffset = oz - distanceBack;
            Irufemi::Vector2 formationOffset = {ox + distanceSide, oy};

            std::string prefabPath = data.parameters.value("Prefab", "");

            // Builder Pattern による安全で柔軟な敵パラメータ構築
            EnemyBuilder builder(spawner);
            builder.WithPrefab(prefabPath)
                .WithCombatDuration(combatDuration)
                .WithTargetDistance(targetDistance)
                .WithShootInterval(shootInterval)
                .WithBulletSpeed(bulletSpeed)
                .WithSpeed(speed)
                .WithRailTrackingParams(spline, playerFollower, initialDistOffset, targetDistance, formationOffset);

            if (data.parameters.contains("BehaviorType")) {
                int32_t bt = data.parameters["BehaviorType"].get<int32_t>();
                builder.WithBehaviorType(static_cast<EnemyBehaviorType>(bt));
            }

            int32_t shieldCount = data.parameters.value("ShieldCount", 0);
            float shieldRadius = data.parameters.value("ShieldRadius", kDefaultShieldRadius);
            if (shieldCount > 0) {
                builder.WithShield(shieldCount, shieldRadius);
            }

            Irufemi::GameObject* enemyObj = builder.Build(pos, spawnRot, scaleMultiplier);
            (void)enemyObj;
        }
        Log::OutPutLog(std::cout, "[WaveManager] Spawned " + std::to_string(positions.size()) +
                                      " enemies at distance: " + std::to_string(data.triggerDistance) + "\n");
        return;
    }

    Log::OutPutLog(std::cout, "[WaveManager] Warning: EnemySpawner not found.\n");
}

#if defined(_DEBUG) || defined(EditorMode) || defined(DEVELOPMENT)
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"
#include "Framework/Prefab/PrefabUtility.h"

void SpawnEnemyHandler::DrawEditorPreview(WaveManagerComponent* manager, const WaveEventData& data,
                                          const Irufemi::Vector3& railPos, const Irufemi::Vector3& railForward,
                                          const Irufemi::Vector3& railRight) {
    auto positions = CalculateSpawnPositions(manager, data, railPos, railForward, railRight);

    auto engine = manager ? manager->GetEngine() : nullptr;
    if (!engine) {
        return;
    }

    std::string prefabPath = data.parameters.value("Prefab", "resources/prefabs/Enemy_GravityGolem.json");
    std::string modelPath = "Enemy_GravityGolem_A/SM_Enemy_GravityGolem_A.obj";
    Irufemi::Vector3 baseScale = kDefaultPreviewBaseScale;
    float baseRadius = kDefaultPreviewColliderRadius;

    auto metrics = PrefabUtility::ExtractMetrics(prefabPath);
    if (!metrics.modelPath.empty()) {
        modelPath = metrics.modelPath;
    } else if (auto spawner = GetOrFindSpawner(manager)) {
        modelPath = spawner->GetEnemyModelPath();
    }
    baseScale = metrics.baseScale;
    if (metrics.hasSphereCollider) {
        baseRadius = metrics.colliderRadius;
    }

    float scaleMultiplier = data.parameters.value("Scale", 1.0f);
    Irufemi::Vector3 finalScale = baseScale * scaleMultiplier;
    float maxScale = (std::max)({std::abs(finalScale.x), std::abs(finalScale.y), std::abs(finalScale.z)});
    float finalRadius = baseRadius * maxScale;

    auto previewBatch = manager->GetPreviewBatchRenderer(modelPath);
    if (previewBatch) {
        for (size_t i = 0; i < positions.size(); ++i) {
            Irufemi::Vector3 rot = {0.0f, std::atan2(-railForward.x, -railForward.z), 0.0f};
            Irufemi::Matrix4x4 transform = Irufemi::Math::MakeAffineMatrix(finalScale, rot, positions[i]);
            previewBatch->AddInstanceWorld(transform);

            // 当たり判定の球体（ワイヤー球: エメラルドグリーン）をリアルタイム描画
            if (auto debugRenderer = engine->GetDebugPrimitiveRenderer()) {
                debugRenderer->AddSphere(positions[i], finalRadius, kPreviewSphereColor, Irufemi::DebugCategory::Level);
            }
        }
    } else if (auto debugRenderer = engine->GetDebugPrimitiveRenderer()) {
        for (const auto& pos : positions) {
            debugRenderer->AddSphere(pos, finalRadius, kPreviewSphereColor, Irufemi::DebugCategory::Level);
        }
    }
}
#endif

void PlayBGMHandler::Execute(WaveManagerComponent* manager, const WaveEventData& data, const Irufemi::Vector3& railPos,
                             const Irufemi::Vector3& railForward, const Irufemi::Vector3& railRight) {
    std::string track = "Unknown";
    if (data.parameters.contains("Track")) {
        track = data.parameters["Track"].get<std::string>();
    }
    Log::OutPutLog(std::cout, "[WaveManager] Playing BGM: " + track +
                                  " at distance: " + std::to_string(data.triggerDistance) + "\n");

    auto engine = manager ? manager->GetEngine() : nullptr;
    if (engine) {
        auto audioManager = engine->GetAudioManager();
        if (audioManager) {
            namespace fs = std::filesystem;
            std::string resolvedPath;
            const std::string searchDirs[] = {"resources/audio/BGM/", "resources/audio/"};
            const std::string extensions[] = {".mp3", ".wav", ".wma"};

            // トラック名自体にパスまたは拡張子が含まれている場合の直接チェック
            for (const auto& dir : searchDirs) {
                std::string p = dir + track;
                if (fs::exists(p)) {
                    resolvedPath = p;
                    break;
                }
            }

            // SoundHelper / sound_actions.json に有効な実在ファイルパスが設定されていれば優先
            if (resolvedPath.empty()) {
                if (track == "Stage1_Theme" || track == "Stage1") {
                    if (const auto* d = SoundHelper::GetDescriptor(GameBGM::Stage1)) {
                        if (!d->path.empty() && fs::exists(d->path)) {
                            resolvedPath = d->path;
                        }
                    }
                }
            }

            // 拡張子補完探索
            if (resolvedPath.empty()) {
                for (const auto& dir : searchDirs) {
                    for (const auto& ext : extensions) {
                        std::string p = dir + track + ext;
                        if (fs::exists(p)) {
                            resolvedPath = p;
                            break;
                        }
                    }
                    if (!resolvedPath.empty()) {
                        break;
                    }
                }
            }

            if (resolvedPath.empty()) {
                resolvedPath = "resources/audio/BGM/" + track + ".mp3";
            }

            auto soundData = audioManager->GetOrLoadSoundByFile(resolvedPath, track);
            if (soundData) {
                audioManager->Play(soundData, true, 1.0f, AudioCategory::BGM);
            } else {
                Log::OutPutLog(std::cout, "[WaveManager] BGM file not found: " + resolvedPath + "\n");
            }
        }
    }
}

void SpawnBossHandler::Execute(WaveManagerComponent* manager, const WaveEventData& data,
                               const Irufemi::Vector3& /*railPos*/, const Irufemi::Vector3& /*railForward*/,
                               const Irufemi::Vector3& /*railRight*/) {
    if (!manager || !manager->GetGameObject()) {
        return;
    }
    auto scene = manager->GetGameObject()->GetScene();
    if (!scene) {
        return;
    }

    std::string bossName = data.parameters.value("TargetBossName", "Boss");
    if (auto bossObj = scene->FindGameObject(bossName)) {
        if (auto bossComp = bossObj->GetComponent<BossComponent>()) {
            bossComp->ActivateBossCombat();
            Log::OutPutLog(std::cout, "[WaveManager] Activated Boss '" + bossName +
                                          "' at distance: " + std::to_string(data.triggerDistance) + "\n");
        }
    } else {
        Log::OutPutLog(std::cout, "[WaveManager] Warning: Target Boss '" + bossName + "' not found.\n");
    }
}
