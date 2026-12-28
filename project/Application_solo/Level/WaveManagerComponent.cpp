#include "Level/WaveManagerComponent.h"
#include <cstdint>
#include "Level/WaveEventHandlers.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/JsonUtility.h"
#include <iostream>
#include "Framework/Component/Utility/SplineComponent.h"
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"
#include "Core/Math/MathFunction.h"
#include "Renderer/Object/3D/StaticModelObject/StaticModelObject.h"
#include "Resource/Model/ModelManager.h"
#include "Framework/Component/Logic/SpawnPointComponent.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Combat/EnemySpawnerComponent.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <unordered_set>

WaveManagerComponent::WaveManagerComponent() {
    // デフォルトハンドラの登録（コンポーネント自身のストラテジーとして自己完結カプセル化）
    RegisterHandler("SpawnEnemy", std::make_shared<SpawnEnemyHandler>());
    RegisterHandler("PlayBGM", std::make_shared<PlayBGMHandler>());
    RegisterHandler("SpawnBoss", std::make_shared<SpawnBossHandler>());
}

void WaveManagerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Level Data Path", &levelDataPath_);
    RegisterGameObjectRef("Target Spline", &targetSplineID_);
    RegisterGameObjectRef("Enemy Spawner", &targetEnemySpawnerID_);
    RegisterProperty("Editor Preview Distance", &editorPreviewDistance_);
}

void WaveManagerComponent::Deserialize(const nlohmann::json& j) {
    Irufemi::Component::Deserialize(j);
}

void WaveManagerComponent::Initialize() {
    // ハンドラがクリアされている等の場合のみフォールバック登録
    if (handlers_.empty()) {
        RegisterHandler("SpawnEnemy", std::make_shared<SpawnEnemyHandler>());
        RegisterHandler("PlayBGM", std::make_shared<PlayBGMHandler>());
        RegisterHandler("SpawnBoss", std::make_shared<SpawnBossHandler>());
    }

    ReloadLevelData();
}

void WaveManagerComponent::Start() {
    PreloadWaveAssets();
}

void WaveManagerComponent::PreloadWaveAssets() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    auto audioManager = engine->GetAudioManager();
    auto enemySpawner = GetEnemySpawner();

    std::unordered_set<std::string> preloadedTracks;
    std::unordered_set<std::string> preloadedPrefabs;

    for (const auto& ev : allEvents_) {
        // 1. PlayBGM イベントの先行ロード（戦闘中のファイル探索・デコードを完全排除）
        if (ev.eventType == "PlayBGM" && audioManager) {
            std::string track = ev.parameters.value("Track", ev.parameters.value("track", ""));
            if (!track.empty() && preloadedTracks.insert(track).second) {
                namespace fs = std::filesystem;
                const std::vector<std::string> searchDirs = {"resources/audio/BGM/", "resources/audio/",
                                                             "resources/audio/SE/"};
                const std::vector<std::string> extensions = {".mp3", ".wav", ".wma", ".ogg"};

                std::string resolvedPath = "";
                for (const auto& dir : searchDirs) {
                    std::string p = dir + track;
                    if (fs::exists(p)) {
                        resolvedPath = p;
                        break;
                    }
                }
                if (resolvedPath.empty()) {
                    if (track == "Stage1_Theme" || track == "Stage1") {
                        if (const auto* d = SoundHelper::GetDescriptor(GameBGM::Stage1)) {
                            if (!d->path.empty() && fs::exists(d->path)) {
                                resolvedPath = d->path;
                            }
                        }
                    }
                }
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

                // ロード画面中にディスクI/Oおよびデコードを完了させておく
                audioManager->GetOrLoadSoundByFile(resolvedPath, track);
            }
        }
        // 2. SpawnEnemy イベントで指定された敵プレハブの事前確保
        else if (ev.eventType == "SpawnEnemy" && enemySpawner) {
            std::string prefab = ev.parameters.value("Prefab", "");
            if (prefab.empty()) {
                prefab = ev.parameters.value("enemyPrefab", "");
            }
            if (!prefab.empty() && preloadedPrefabs.insert(prefab).second) {
                enemySpawner->PreloadPrefab(prefab);
            }
        }
    }
}

std::shared_ptr<Irufemi::ModelBatchRendererComponent>
WaveManagerComponent::GetPreviewBatchRenderer(const std::string& modelPath) {
    auto engine = GetEngine();
    if (!engine) {
        return nullptr;
    }

    if (currentPreviewModelPath_ != modelPath || !previewBatch_) {
        currentPreviewModelPath_ = modelPath;
        if (!previewBatch_) {
            previewBatch_ = std::make_shared<Irufemi::ModelBatchRendererComponent>();
            previewBatch_->SetGameObject(gameObject_);
            previewBatch_->SetUseGPUCulling(false); // プレビュー用なのでカリング無効化
            previewBatch_->Initialize();
        }
        previewBatch_->LoadModel(modelPath);
    }

    return previewBatch_;
}

void WaveManagerComponent::Draw() {
#if defined(_DEBUG) || defined(EditorMode) || defined(DEVELOPMENT)
    auto engine = GetEngine();
    if (engine && engine->GetSelectedObject().get() == gameObject_) {
        auto scene = gameObject_->GetScene();
        if (!scene) {
            return;
        }

        if (previewBatch_) {
            previewBatch_->ClearInstances();
        }

        // 1. レールスプラインの取得: インスペクターで設定された Target Spline を唯一の真実（Single Source of
        // Truth）として使用
        Irufemi::SplineComponent* spline = nullptr;
        if (targetSplineID_ != 0) {
            auto splineObj = scene->FindGameObjectByID(targetSplineID_);
            if (splineObj) {
                spline = splineObj->GetComponent<Irufemi::SplineComponent>();
            }
        }

        // 2. プレイヘッドのギズモ描画
        if (spline && engine->GetDebugPrimitiveRenderer()) {
            Irufemi::Vector3 phPos = spline->GetPointAtDistance(editorPreviewDistance_);
            Irufemi::Vector3 scale = {3.0f, 3.0f, 3.0f};
            Irufemi::Matrix4x4 transform =
                Irufemi::Math::MakeAffineMatrix(scale, Irufemi::Vector3{0.0f, 0.0f, 0.0f}, phPos);
            Irufemi::Vector4 color = {1.0f, 1.0f, 0.0f, 1.0f}; // Yellow for Playhead
            engine->GetDebugPrimitiveRenderer()->AddCube(transform, color, Irufemi::DebugCategory::Level);
        }

        // 3. イベントのプレビュー描画（Target Spline を基準レールとして使用）
        if (spline) {
            auto drawEvent = [this, spline](const WaveEventData& ev) {
                auto it = handlers_.find(ev.eventType);
                if (it != handlers_.end() && it->second) {
                    Irufemi::Vector3 pos = spline->GetPointAtDistance(ev.triggerDistance);
                    Irufemi::Vector3 fwd = spline->GetTangentAtDistance(ev.triggerDistance);
                    Irufemi::Vector3 up = {0.0f, 1.0f, 0.0f};
                    Irufemi::Vector3 right = Irufemi::Math::Normalize(Irufemi::Math::Cross(up, fwd));

                    it->second->DrawEditorPreview(this, ev, pos, fwd, right);
                }
            };

            if (selectedEventIndex_ >= 0 && selectedEventIndex_ < (int32_t)allEvents_.size()) {
                // タイムラインで選択中のイベントのみを単独プレビュー
                drawEvent(allEvents_[selectedEventIndex_]);
            } else {
                // 未選択時は、プレイヘッド距離に最も近い直近の1イベントのみプレビュー
                const WaveEventData* nearestEv = nullptr;
                float minDiff = 150.0f;
                for (const auto& ev : allEvents_) {
                    float diff = std::abs(ev.triggerDistance - editorPreviewDistance_);
                    if (diff < minDiff) {
                        minDiff = diff;
                        nearestEv = &ev;
                    }
                }
                if (nearestEv) {
                    drawEvent(*nearestEv);
                }
            }
        }

        if (previewBatch_) {
            previewBatch_->Draw();
        }
    }
#endif
}

void WaveManagerComponent::ReloadLevelData() {
    std::priority_queue<WaveEventData, std::vector<WaveEventData>, std::greater<WaveEventData>> emptyQueue;
    std::swap(eventQueue_, emptyQueue);
    allEvents_.clear();

    LoadLevelData(levelDataPath_);
}

void WaveManagerComponent::LoadLevelData(const std::string& filePath) {
    nlohmann::json j;
    if (!Irufemi::JsonUtility::LoadFromFile(filePath, j)) {
        Irufemi::Log::OutPutLog(std::cout, "[WaveManager] Failed to load level data: " + filePath + "\n");
        return;
    }

    if (j.contains("Stage1_LevelData") && j["Stage1_LevelData"].contains("Events")) {
        for (const auto& eventJson : j["Stage1_LevelData"]["Events"]) {
            WaveEventData data;
            data.triggerDistance = eventJson.value("TriggerDistance", 0.0f);
            data.eventType = eventJson.value("Type", "Unknown");

            data.parameters = eventJson;

            eventQueue_.push(data);
            allEvents_.push_back(data);
        }
    }
    Irufemi::Log::OutPutLog(std::cout, "[WaveManager] Loaded " + std::to_string(eventQueue_.size()) + " events from " +
                                           filePath + "\n");
}

void WaveManagerComponent::RegisterHandler(const std::string& eventType, std::shared_ptr<IWaveEventHandler> handler) {
    handlers_[eventType] = handler;
}

void WaveManagerComponent::Update() {
    if (!hasCachedSpawnPoints_) {
        CacheSpawnPoints();
        hasCachedSpawnPoints_ = true;
    }

    auto engine = GetEngine();
    bool isPlayMode = engine && engine->IsPlayMode();
    if (!isPlayMode) {
        return; // エディタモードではイベントの消費とスポーンを行わない
    }

    if (cachedPlayerCart_.expired()) {
        // PlayerCart または Player にアタッチされている SplineFollowerComponent を探す
        auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
        if (scene) {
            auto cartObj = scene->FindGameObject("PlayerCart");
            if (cartObj) {
                cachedPlayerCart_ = cartObj;
            } else {
                auto playerObj = scene->FindGameObject("Player");
                if (playerObj) {
                    cachedPlayerCart_ = playerObj;
                }
            }
        }
    }

    auto playerObj = cachedPlayerCart_.lock();
    if (!playerObj) {
        return;
    }

    auto playerFollower = playerObj->GetComponent<SplineFollowerComponent>();
    if (!playerFollower) {
        return;
    }

    float currentDist = playerFollower->GetCurrentDistance();
    auto spline = playerFollower->GetCachedPath();

    // 進行距離が先頭イベントのトリガー距離を超えていたら発火
    while (!eventQueue_.empty()) {
        if (currentDist < eventQueue_.top().triggerDistance) {
            // Priority queue なので、先頭が条件を満たしていなければ以降も満たさない
            break;
        }

        // ハンドラ内で eventQueue_ が変更されても安全なよう、先にコピー＆ポップを完了させる
        WaveEventData nextEvent = eventQueue_.top();
        eventQueue_.pop();

        // ハンドラを探して実行
        auto it = handlers_.find(nextEvent.eventType);
        if (it != handlers_.end() && it->second) {
            Irufemi::Vector3 pos = {0, 0, 0};
            Irufemi::Vector3 fwd = {0, 0, 1};
            Irufemi::Vector3 right = {1, 0, 0};

            if (spline) {
                pos = spline->GetPointAtDistance(nextEvent.triggerDistance);
                fwd = spline->GetTangentAtDistance(nextEvent.triggerDistance);
                // 右ベクトルを計算 (上を Y軸(0,1,0) と仮定)
                Irufemi::Vector3 up = {0.0f, 1.0f, 0.0f};
                right = {up.y * fwd.z - up.z * fwd.y, up.z * fwd.x - up.x * fwd.z, up.x * fwd.y - up.y * fwd.x};
                // 正規化
                float len = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
                if (len > 0.0001f) {
                    right.x /= len;
                    right.y /= len;
                    right.z /= len;
                }
            }

            it->second->Execute(this, nextEvent, pos, fwd, right);
        } else {
            Irufemi::Log::OutPutLog(std::cout, "[WaveManager] Warning: No handler registered for event type: " +
                                                   nextEvent.eventType + "\n");
        }
    }
}

void WaveManagerComponent::OnDestroy() {
    spawnPointsMap_.clear();
    hasCachedSpawnPoints_ = false;
    cachedPlayerCart_.reset();
}

void WaveManagerComponent::CacheSpawnPoints() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    spawnPointsMap_.clear();
    const auto objs = scene->GetGameObjectsSnapshot();
    for (const auto& obj : objs) {
        if (!obj || obj->IsDestroyed() || !obj->GetIsActive()) {
            continue;
        }
        if (auto* sp = obj->GetComponent<Irufemi::SpawnPointComponent>()) {
            spawnPointsMap_[sp->GetWaveId()].push_back(obj);
        }
    }
}

std::vector<Irufemi::SpawnPointComponent*> WaveManagerComponent::GetSpawnPoints(const std::string& waveId) const {
    std::vector<Irufemi::SpawnPointComponent*> result;
    auto it = spawnPointsMap_.find(waveId);
    if (it == spawnPointsMap_.end()) {
        return result;
    }
    result.reserve(it->second.size());
    for (const auto& weakObj : it->second) {
        if (auto obj = weakObj.lock(); obj && !obj->IsDestroyed() && obj->GetIsActive()) {
            if (auto* sp = obj->GetComponent<Irufemi::SpawnPointComponent>()) {
                result.push_back(sp);
            }
        }
    }
    return result;
}

EnemySpawnerComponent* WaveManagerComponent::GetEnemySpawner() const {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return nullptr;
    }
    if (targetEnemySpawnerID_ != 0) {
        if (auto spawnerObj = scene->FindGameObjectByID(targetEnemySpawnerID_)) {
            if (auto spawner = spawnerObj->GetComponent<EnemySpawnerComponent>()) {
                return spawner;
            }
        }
    }
    // フォールバック: 従来のシーン内名前探索
    if (auto spawnerObj = scene->FindGameObject("EnemySpawner")) {
        return spawnerObj->GetComponent<EnemySpawnerComponent>();
    }
    return nullptr;
}

void WaveManagerComponent::OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) {
    if (targetSplineID_ != 0) {
        auto it = idMap.find(targetSplineID_);
        if (it != idMap.end()) {
            targetSplineID_ = it->second;
        }
    }
    if (targetEnemySpawnerID_ != 0) {
        auto it = idMap.find(targetEnemySpawnerID_);
        if (it != idMap.end()) {
            targetEnemySpawnerID_ = it->second;
        }
    }
}

void WaveManagerComponent::SaveLevelData() {
    SaveLevelData(levelDataPath_);
}

void WaveManagerComponent::SaveLevelData(const std::string& filePath) {
    nlohmann::json j;
    auto& eventsJson = j["Stage1_LevelData"]["Events"];
    eventsJson = nlohmann::json::array();

    for (const auto& ev : allEvents_) {
        nlohmann::json eventJson = ev.parameters;
        eventJson["TriggerDistance"] = ev.triggerDistance;
        eventJson["Type"] = ev.eventType;
        eventsJson.push_back(eventJson);
    }

    std::ofstream file(filePath);
    if (file.is_open()) {
        file << j.dump(4);
    } else {
        Irufemi::Log::OutPutLog(std::cerr, "[WaveManager] Error: Failed to open level data file for writing: " +
                                               filePath + "\n");
    }
}

void WaveManagerComponent::SortEventsByDistance() {
    std::sort(allEvents_.begin(), allEvents_.end(),
              [](const WaveEventData& a, const WaveEventData& b) { return a.triggerDistance < b.triggerDistance; });
}
