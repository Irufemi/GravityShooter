#include "Framework/Scene/BaseScene.h"
#include "Core/Profiler/CpuProfiler.h"
#include "Framework/Scene/SceneObjectRegistry.h"
#include "Renderer/DrawManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Audio/AudioManager.h"
#include "Platform/Input/InputManager.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"

#include "Renderer/Camera/OrbitCameraController.h"
#include "Renderer/Data/CameraForGPU.h"
#include "Renderer/Data/PointLight.h"
#include "Renderer/Data/SpotLight.h"
#include "Renderer/Data/DirectionalLight.h"
#include "Renderer/Data/AreaLight.h"
#include "Framework/GameObject/GameObject.h"
#include "Physics/CollisionManager.h"
#include "Renderer/System/ParticleGPU/GPUParticleManager.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"

#include "Framework/Scene/SceneSerializer.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Camera/TargetFollowComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Core/Utility/Log.h"
#include <format>
#include <iostream>
#include <chrono>
#include "Core/Utility/JsonUtility.h"
#include <algorithm>
#include <limits>

#ifdef USE_IMGUI
#include "Framework/UI/DebugUI.h"
#endif

namespace Irufemi {

BaseScene::BaseScene() {
    objectRegistry_ = std::make_unique<SceneObjectRegistry>();
}
BaseScene::~BaseScene() {
    ClearGameObjects();
}

std::shared_ptr<GameObject> BaseScene::FindGameObject(const std::string& name) {
    if (auto obj = objectRegistry_->FindByName(name)) {
        return obj;
    }
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    for (const auto& obj : pendingAdds_) {
        if (obj && !obj->IsDestroyed() && obj->GetName() == name) {
            return obj;
        }
    }
    return nullptr;
}

std::vector<std::shared_ptr<GameObject>> BaseScene::FindGameObjects(const std::string& name) {
    auto result = objectRegistry_->FindAllByName(name);
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    for (const auto& obj : pendingAdds_) {
        if (obj && !obj->IsDestroyed() && obj->GetName() == name) {
            result.push_back(obj);
        }
    }
    return result;
}

std::shared_ptr<GameObject> BaseScene::FindGameObjectByID(uint64_t instanceId) {
    if (auto obj = objectRegistry_->FindById(instanceId)) {
        return obj;
    }
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    for (const auto& obj : pendingAdds_) {
        if (obj && obj->GetInstanceID() == instanceId && !obj->IsDestroyed()) {
            return obj;
        }
    }
    return nullptr;
}

std::vector<std::shared_ptr<GameObject>> BaseScene::FindGameObjectsWithTag(const std::string& tag) {
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    std::vector<std::shared_ptr<GameObject>> all;
    all.reserve(gameObjects_.size() + pendingAdds_.size());
    all.insert(all.end(), gameObjects_.begin(), gameObjects_.end());
    all.insert(all.end(), pendingAdds_.begin(), pendingAdds_.end());
    return objectRegistry_->FindByTag(tag, all);
}

std::string BaseScene::GetUniqueObjectName(const std::string& baseName) {
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    return objectRegistry_->GenerateUniqueName(baseName, pendingAdds_);
}

void BaseScene::OnGameObjectNameChanged(const std::shared_ptr<GameObject>& obj, const std::string& oldName,
                                        const std::string& newName) {
    objectRegistry_->OnNameChanged(obj, oldName, newName);
}

void BaseScene::Initialize(IrufemiEngine* engine) {
    engine_ = engine;
    if (!engine_) {
        return;
    }

    // --- カメラマネージャーの初期化はエンジン側で行われるため、ここではメインカメラの登録のみ行う ---
    // ※ オーバーレイシーン（OverridesFrameData == false）の場合は下層の3Dカメラを保護するため上書き登録しない
    if (OverridesFrameData()) {
        auto mainCamera = std::make_shared<Camera>();
        mainCamera->Initialize(engine_->GetGameResolutionWidth(), engine_->GetGameResolutionHeight());
        mainCamera->SetTranslate({0.0f, 0.0f, -50.0f});
        mainCamera->UpdateMatrix();
        if (auto* camMgr = engine_->GetCameraManager()) {
            camMgr->AddCamera("Main", mainCamera);
        }
    }

    // --- デバッグカメラの初期化とマネージャーへの登録 ---
    debugCamera_ = std::make_shared<Camera>();
    debugCamera_->Initialize(engine_->GetGameResolutionWidth(), engine_->GetGameResolutionHeight());
    if (auto* camMgr = engine_->GetCameraManager()) {
        camMgr->AddCamera("Debug", debugCamera_);
    }

    debugCameraController_ = std::make_unique<OrbitCameraController>();
    // 初期状態の同期
    debugCameraController_->SyncTargetFromCamera(debugCamera_.get(), 50.0f);

    // --- デフォルトライティングの初期化 ---
    directionalLight_ = std::make_unique<DirectionalLight>();
    directionalLight_->color = {1.0f, 1.0f, 1.0f, 1.0f};
    directionalLight_->direction = {0.5f, -0.7f, 1.0f};
    if (auto* collisionMgr = engine_->GetCollisionManager()) {
        collisionMgr->Initialize(engine_->GetDebugPrimitiveRenderer());
    }
}

void BaseScene::Update() {
    if (!engine_) {
        return;
    }

    // デバッグカメラのトグル機能などをここに入れることも可能
    // 今回は各シーンが個別に実装しているケースを考慮し、Updateでのカメラ行列上書き処理を共通化
    // デバッグカメラの更新と切り替え処理
    if (isDebugCameraMode_ && debugCameraController_) {
        debugCameraController_->UpdateCameraInput(debugCamera_.get(), engine_->GetInputManager());
    }
    if (auto* camMgr = engine_->GetCameraManager()) {
        camMgr->Update();
    }

    bool isPlayMode = true;
#ifdef EditorMode
    if (engine_) {
        isPlayMode = engine_->IsPlayMode();
    }
#endif

    bool isPaused = false;
    if (engine_) {
        isPaused = (engine_->GetTimeScale() == 0.0f);
    }

    auto debugRenderer = engine_ ? engine_->GetDebugPrimitiveRenderer() : nullptr;
    if (debugRenderer && isPlayMode && !isPaused) {
        debugRenderer->BeginSimulationFrame();
    }

    // --- 遅延キューの処理 ---
    // Update ループ中に追加・削除要求された GameObject をフレーム冒頭の安全なタイミングで一括反映し、
    // イテレータ破壊およびスレッド競合を防ぐ。
    {
        std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
        for (auto& obj : pendingAdds_) {
            gameObjects_.push_back(obj);
            objectRegistry_->Register(obj);
            if (obj && !obj->IsSpawned()) {
                obj->NotifySpawned();
            }
        }
        pendingAdds_.clear();

        for (auto& obj : pendingRemoves_) {
            auto it = std::find(gameObjects_.begin(), gameObjects_.end(), obj);
            if (it != gameObjects_.end()) {
                gameObjects_.erase(it);
                objectRegistry_->Unregister(obj);
            }
        }
        pendingRemoves_.clear();
    }

    // --- Start() フェーズ ---
    // Unity 準拠のライフサイクル設計:
    // まだ1度も Start() していないルート GameObject（途中スポーン含む）に対し、
    // 全オブジェクトの登録完了後・初回 Update() の直前に1回だけ Start() を実行する。
    // （PlayMode 時のみ実行することで、エディタ編集中にゲームロジックが暴発するのを防ぐ）
    if (isPlayMode) {
        for (auto& obj : gameObjects_) {
            if (obj && !obj->GetParent() && !obj->IsDestroyed() && !obj->IsStarted()) {
                obj->Start();
            }
        }
    }

    // --- GameObject の更新 (バッチ並列化) ---
    // ルート GameObject 単位でチャンク分割して ThreadPool へ投入し、マルチコアで並列 Update する。
    // （子オブジェクトは親の Update 内から再帰的に更新されるため、ルートのみを対象にする）
    std::vector<GameObject*> updateTargets;
    updateTargets.reserve(gameObjects_.size());
    for (const auto& obj : gameObjects_) {
        if (obj && !obj->GetParent() && !obj->IsDestroyed()) {
            updateTargets.push_back(obj.get());
        }
    }

    const size_t updateCount = updateTargets.size();
    if (updateCount > 0) {
        ThreadPool* threadPool = engine_ ? engine_->GetThreadPool() : nullptr;
        size_t threadCount = threadPool ? threadPool->GetTotalThreadCount() : 0;

        // オブジェクト数が少数（16個以下）またはスレッドプール無しの場合は直列実行
        if (threadCount <= 1 || updateCount <= 16) {
            for (GameObject* obj : updateTargets) {
                obj->Update(isPlayMode);
            }
        } else {
            // スレッド数に応じて均等にチャンク分割（最大でも threadCount 個のタスクに集約）
            size_t numTasks = (std::min)(threadCount, (updateCount + 15) / 16);
            size_t chunkSize = (updateCount + numTasks - 1) / numTasks;

            std::vector<std::future<void>> updateFutures;
            updateFutures.reserve(numTasks);

            for (size_t taskIdx = 0; taskIdx < numTasks; ++taskIdx) {
                size_t start = taskIdx * chunkSize;
                size_t end = (std::min)(start + chunkSize, updateCount);
                if (start >= end) {
                    break;
                }

                updateFutures.push_back(threadPool->Enqueue([&updateTargets, start, end, isPlayMode]() {
                    for (size_t i = start; i < end; ++i) {
                        updateTargets[i]->Update(isPlayMode);
                    }
                }));
            }

            for (auto& future : updateFutures) {
                future.wait();
            }
        }
    }

    // --- Irufemi::Transform の DOD一括更新 ---
    // (GameObjectのUpdateによって移動した最新の位置を描画・当たり判定に反映させるため、必ずUpdateの後に呼ぶ)
    TransformComponent::UpdateAll();

    // PlayMode 時のみ衝突判定（イベント発火など）を行う
    if (isPlayMode && engine_) {
        engine_->GetCollisionManager()->CheckAllCollisions();
    } else if (engine_) {
        // 非プレイモード（エディタ・プレハブ編集モード）時もコライダーの登録・削除キューを同期
        engine_->GetCollisionManager()->FlushPendingCommands();
    }

    // 破棄フラグが立った子オブジェクトを一括削除 (GC)
    for (const auto& obj : gameObjects_) {
        if (obj) {
            obj->CleanupDestroyedChildren();
        }
    }

    // 破棄フラグが立ったオブジェクトを一括削除 (GC - C++20 std::erase_if) と同時にレジストリからも解除
    std::erase_if(gameObjects_, [this](const std::shared_ptr<GameObject>& obj) {
        if (!obj || obj->IsDestroyed()) {
            if (obj && objectRegistry_) {
                objectRegistry_->Unregister(obj);
            }
            return true;
        }
        return false;
    });

    if (debugRenderer && isPlayMode && !isPaused) {
        debugRenderer->EndSimulationFrame();
    }

    // オーバーレイシーン（OverridesFrameData == false）の場合は下層シーンのフレームデータを維持
    if (OverridesFrameData()) {
        SubmitFrameData();
    }
}

void BaseScene::Draw() {
    // --- GameObject の描画 (バッチ並列化) ---
    // Update と同様にルート GameObject 単位でチャンク分割し、コマンド生成・パケット登録を並列実行する。
    std::vector<GameObject*> drawTargets;
    drawTargets.reserve(gameObjects_.size());
    for (const auto& obj : gameObjects_) {
        if (obj && !obj->GetParent()) {
            drawTargets.push_back(obj.get());
        }
    }

    const size_t drawCount = drawTargets.size();
    if (drawCount > 0) {
        ThreadPool* threadPool = engine_ ? engine_->GetThreadPool() : nullptr;
        size_t threadCount = threadPool ? threadPool->GetTotalThreadCount() : 0;

        if (threadCount <= 1 || drawCount <= 16) {
            for (GameObject* obj : drawTargets) {
                obj->Draw();
            }
        } else {
            size_t numTasks = (std::min)(threadCount, (drawCount + 15) / 16);
            size_t chunkSize = (drawCount + numTasks - 1) / numTasks;

            std::vector<std::future<void>> drawFutures;
            drawFutures.reserve(numTasks);

            for (size_t taskIdx = 0; taskIdx < numTasks; ++taskIdx) {
                size_t start = taskIdx * chunkSize;
                size_t end = (std::min)(start + chunkSize, drawCount);
                if (start >= end) {
                    break;
                }

                drawFutures.push_back(threadPool->Enqueue([&drawTargets, start, end]() {
                    for (size_t i = start; i < end; ++i) {
                        drawTargets[i]->Draw();
                    }
                }));
            }

            for (auto& future : drawFutures) {
                future.wait();
            }
        }
    }

#ifdef EditorMode
    GameObject* selectedObj = nullptr;
    if (engine_) {
        auto sel = engine_->GetSelectedObject();
        if (sel) {
            selectedObj = sel.get();
        }
    }

    // 選択中のオブジェクトに対してアウトラインマスク用の描画コマンドを発行
    if (selectedObj) {
        selectedObj->DrawOutlineMask();
    }

    if (engine_) {
        engine_->GetCollisionManager()->DrawDebug(selectedObj);
    }
#elif defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    engine_->GetCollisionManager()->DrawDebug();
#endif

    if (engine_ && engine_->GetDebugPrimitiveRenderer()) {
        engine_->GetDebugPrimitiveRenderer()->Update();
        engine_->GetDebugPrimitiveRenderer()->Draw();
    }
}

void BaseScene::FlushPendingObjects() {
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    if (pendingAdds_.empty() && pendingRemoves_.empty()) {
        return;
    }

    for (auto& obj : pendingAdds_) {
        gameObjects_.push_back(obj);
        objectRegistry_->Register(obj);
        if (obj && !obj->IsSpawned()) {
            obj->NotifySpawned();
        }
    }
    pendingAdds_.clear();

    for (auto& obj : pendingRemoves_) {
        auto it = std::find(gameObjects_.begin(), gameObjects_.end(), obj);
        if (it != gameObjects_.end()) {
            gameObjects_.erase(it);
            objectRegistry_->Unregister(obj);
        }
    }
    pendingRemoves_.clear();
}

void BaseScene::WarmUpRenderState() {
    IRUFEMI_PROFILE_CATEGORY("Load", "BaseScene::WarmUpRenderState");
    // 1. 遅延登録キューのフラッシュ（ロード済みオブジェクトをリストに確定）
    FlushPendingObjects();

    // 2. 未実行オブジェクトの Start() を先行実行（Scene Priming: ゲーム実行中のみ開始し、Editモード時の暴発を防止）
    if (engine_ && engine_->IsPlayMode()) {
        for (auto& obj : gameObjects_) {
            if (obj && !obj->GetParent() && !obj->IsDestroyed() && !obj->IsStarted()) {
                obj->Start();
            }
        }
        primingIndex_ = gameObjects_.size();
    }

    // 3. 全Transformのワールド行列を一括計算 (DOD) - 第1パス: 各オブジェクトの初期Transformを確定
    TransformComponent::UpdateAll();

    // 4. カメラ追従などの依存Transformの初期同期 (Camera Cut)
    // 確定したターゲットのワールド座標を用いて、カメラを即座にスナップ
    for (auto& obj : gameObjects_) {
        if (obj && !obj->IsDestroyed()) {
            if (auto followComp = obj->GetComponent<TargetFollowComponent>()) {
                followComp->SnapToTarget();
            }
        }
    }

    // 5. カメラマネージャーの最新化
    if (engine_ && engine_->GetCameraManager()) {
        engine_->GetCameraManager()->Update();
    }

    // 5.5. 演出サブシステム（Voxel / GPU Particle）のシーン開始前ウォームアップ（旧パーティクルのクリア）
    // ※ 新シーン側の ParticleEmitterComponent::SyncRenderState() より先にクリアすることで、
    //    同期直後の新エミッター状態が消されない順序を保証する。
    // ※ スタック・オーバーレイシーン等の場合は既存演出の余韻を保護するためスキップ。
    if (ResetsGlobalSystemsOnWarmUp() && engine_) {
        if (auto vpm = engine_->GetVoxelParticleManager()) {
            vpm->WarmUp();
        }
        if (auto gpm = engine_->GetGPUParticleManager()) {
            gpm->WarmUp();
        }
    }

    // 6. 全GameObjectの描画前ステート同期（初期ポーズ評価・ボーン追従・スキニング予約・
    // バッチ/エミッター初期化・マスク描画パラメータ初期化）
    for (const auto& obj : gameObjects_) {
        if (obj && !obj->GetParent() && !obj->IsDestroyed()) {
            obj->SyncRenderState();
            auto maskComps = obj->GetComponentsInChildren<EffectMaskComponent>();
            for (auto mask : maskComps) {
                if (mask) {
                    mask->Update();
                }
            }
        }
    }

    // 7. 初回フレームデータ（カメラ行列、ライト、フォグ等）をレンダラーへ提出
    if (OverridesFrameData()) {
        SubmitFrameData();
    }
}

bool BaseScene::StepPriming(float maxTimeMs) {
    IRUFEMI_PROFILE_CATEGORY("Load", "BaseScene::StepPriming");
    // 1. 遅延登録キューのフラッシュ（初回あるいは動的追加分）
    FlushPendingObjects();

    auto startTime = std::chrono::steady_clock::now();

    // 2. タイムスライス方式で未実行オブジェクトの Start() を順次呼び出し
    if (engine_ && engine_->IsPlayMode()) {
        while (primingIndex_ < gameObjects_.size()) {
            // 指定した最大時間（ミリ秒）を超過した場合は次フレームへ処理を譲り、ローディング画面の描画を最優先
            auto elapsedMs =
                std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - startTime).count();
            if (elapsedMs >= maxTimeMs) {
                return false; // 未完了（次フレームへ継続）
            }

            auto& obj = gameObjects_[primingIndex_++];
            if (obj && !obj->GetParent() && !obj->IsDestroyed() && !obj->IsStarted()) {
                auto tStart0 = std::chrono::steady_clock::now();
                obj->Start();
                auto msObj =
                    std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tStart0).count();
                if (msObj > 4.0f) {
                    Log::OutPutLog(std::cout, std::format("[BaseScene-Perf] obj->Start() for '{}' took: {:.2f}ms\n",
                                                          obj->GetName(), msObj));
                }
            }

            // 1オブジェクトの実行で最大時間を超過した場合も直ちに抜けて描画を保証
            elapsedMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - startTime).count();
            if (elapsedMs >= maxTimeMs) {
                return false; // 未完了（次フレームへ継続）
            }
        }

        // 2.5. 時分割プリウォームタスク（ObjectPool::Prewarm等）を同一フレーム予算内で段階消化
        while (!primingTasks_.empty()) {
            auto elapsedMs =
                std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - startTime).count();
            if (elapsedMs >= maxTimeMs) {
                return false; // 未完了（次フレームへ継続）
            }

            bool taskDone = true;
            if (primingTasks_.front()) {
                taskDone = primingTasks_.front()();
            }
            if (taskDone) {
                primingTasks_.pop_front();
            }

            elapsedMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - startTime).count();
            if (elapsedMs >= maxTimeMs) {
                return false; // 未完了（次フレームへ継続）
            }
        }

        // 2.8. 不動点収束チェック:
        // Start() やプリウォームタスクの実行中に AddGameObject() / InstantiatePrefab() されたオブジェクトを
        // 再フラッシュし、未Startオブジェクトや新規プリウォームタスクが残っていれば次フレームへ継続する。
        FlushPendingObjects();
        if (primingIndex_ < gameObjects_.size() || !primingTasks_.empty()) {
            return false;
        }
    } else {
        primingIndex_ = gameObjects_.size();
        primingTasks_.clear();
    }

    // 3. 全てのオブジェクトの Start() およびプリウォームタスクが完了（不動点に収束）
    return true; // 完了
}

bool BaseScene::IsPrimingCompleted() const {
    if (engine_ && engine_->IsPlayMode()) {
        std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
        return primingIndex_ >= gameObjects_.size() && primingTasks_.empty() && pendingAdds_.empty();
    }
    return true;
}

void BaseScene::EnqueuePrimingTask(std::function<bool()> stepFunc) {
    if (!stepFunc) {
        return;
    }
    primingTasks_.push_back(std::move(stepFunc));
}

void BaseScene::AddGameObject(std::shared_ptr<GameObject> obj) {
    if (obj) {
        std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
        obj->SetScene(this);
        if (std::find(pendingAdds_.begin(), pendingAdds_.end(), obj) == pendingAdds_.end() &&
            std::find(gameObjects_.begin(), gameObjects_.end(), obj) == gameObjects_.end()) {
            pendingAdds_.push_back(obj);
        }
    }
}

void BaseScene::InsertGameObject(std::shared_ptr<GameObject> obj, size_t index) {
    // Insert は直接 gameObjects_ を操作するため、今回はそのまま mutex で保護し直接追加（または仕様に合わせて変更）。
    // 基本的に実行時の並行 Insert は想定しないが、安全のためロック。
    if (!obj) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    obj->SetScene(this);
    if (index >= gameObjects_.size()) {
        gameObjects_.push_back(obj);
    } else {
        gameObjects_.insert(gameObjects_.begin() + index, obj);
    }
    objectRegistry_->Register(obj);
}

void BaseScene::RemoveGameObject(std::shared_ptr<GameObject> obj) {
    if (!obj) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    if (std::find(pendingRemoves_.begin(), pendingRemoves_.end(), obj) == pendingRemoves_.end()) {
        pendingRemoves_.push_back(obj);
    }
}

void BaseScene::ClearGameObjects() {
    std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
    for (auto& obj : gameObjects_) {
        if (obj && !obj->IsDestroyed()) {
            obj->Destroy();
        }
    }
    for (auto& obj : pendingAdds_) {
        if (obj && !obj->IsDestroyed()) {
            obj->Destroy();
        }
    }
    // 逆順（後から追加・構築された依存コンポーネントから先）にコンポーネントを解放して破棄順依存のクラッシュを防止
    for (auto& obj : gameObjects_) {
        if (obj) {
            obj->ClearComponents();
        }
    }
    for (auto& obj : pendingAdds_) {
        if (obj) {
            obj->ClearComponents();
        }
    }
    gameObjects_.clear();
    pendingAdds_.clear();
    pendingRemoves_.clear();
    objectRegistry_->Clear();

    // シーン上の全オブジェクトが消去されたため、エンジン側の物理・描画・パーティクルの残留データを完全にクリア
    if (engine_) {
        if (auto cm = engine_->GetCollisionManager()) {
            cm->Clear();
        }
        if (auto dm = engine_->GetDrawManager()) {
            dm->ClearAllQueues();
        }
        if (auto pm = engine_->GetGPUParticleManager()) {
            pm->ClearAllParticles();
        }
        if (auto vm = engine_->GetVoxelParticleManager()) {
            vm->Clear();
        }
    }
}

size_t BaseScene::GetGameObjectIndex(std::shared_ptr<GameObject> obj) const {
    auto it = std::find(gameObjects_.begin(), gameObjects_.end(), obj);
    if (it != gameObjects_.end()) {
        return std::distance(gameObjects_.begin(), it);
    }
    return (std::numeric_limits<size_t>::max)();
}

void BaseScene::SubmitFrameData() {
    if (!engine_ || !engine_->GetCameraManager()) {
        return;
    }
    Camera* activeCam = engine_->GetCameraManager()->GetActiveCamera();
    if (!activeCam) {
        return;
    }

    CameraForGPU cameraForGpu;
    cameraForGpu.view = activeCam->GetViewMatrix();
    cameraForGpu.projection = activeCam->GetPerspectiveFovMatrix();
    cameraForGpu.worldPosition = activeCam->GetTranslate();

    std::vector<PointLight*> pLights;
    for (const auto& light : pointLights_) {
        pLights.push_back(light.get());
    }
    std::vector<SpotLight*> sLights;
    for (const auto& light : spotLights_) {
        sLights.push_back(light.get());
    }
    std::vector<AreaLight*> aLights;
    for (const auto& light : areaLights_) {
        aLights.push_back(light.get());
    }

    if (directionalLight_) {
        engine_->GetDrawManager()->SetFrameData(cameraForGpu, engine_->GetGameTime(), engine_->GetGameDeltaTime(),
                                                *directionalLight_, pLights, sLights, aLights,
                                                {activeCam->GetViewportWidth(), activeCam->GetViewportHeight()});
    }
}

void BaseScene::DrawDebugTabItem() {
#ifdef USE_IMGUI
    if (ImGui::BeginTabBar("SceneSubTabs")) {
        // --- 1. Camera タブ ---
        if (ImGui::BeginTabItem("Camera")) {
            bool prevMode = isDebugCameraMode_;
            if (ImGui::Checkbox("Debug Camera Mode", &isDebugCameraMode_)) {
                if (isDebugCameraMode_ && !prevMode) {
                    // デバッグモードON時: 現在のアクティブカメラの名前を記憶し、状態をコピーする
                    previousActiveCameraName_ = engine_->GetCameraManager()->GetActiveCameraName();
                    Camera* activeCam = engine_->GetCameraManager()->GetActiveCamera();
                    if (activeCam && activeCam != debugCamera_.get()) {
                        debugCamera_->SetTranslate(activeCam->GetTranslate());
                        debugCamera_->SetRotate(activeCam->GetRotate());
                        debugCamera_->SetViewMatrix(activeCam->GetViewMatrix());
                        debugCamera_->SetPerspectiveFovMatrix(activeCam->GetPerspectiveFovMatrix());
                        debugCameraController_->SyncTargetFromCamera(debugCamera_.get());
                    }
                    engine_->GetCameraManager()->SetActiveCamera("Debug");
                } else if (!isDebugCameraMode_ && prevMode) {
                    // デバッグモードOFF時: 記憶しておいたカメラに戻す
                    if (previousActiveCameraName_.empty() || previousActiveCameraName_ == "Debug") {
                        previousActiveCameraName_ = "Main";
                    }
                    engine_->GetCameraManager()->SetActiveCamera(previousActiveCameraName_);
                }
            }
            if (isDebugCameraMode_ && debugCameraController_ && debugCamera_) {
                if (ImGui::Button("Top-Down")) {
                    debugCameraController_->SetPreset(OrbitCameraController::Preset::TopDown, debugCamera_.get());
                }
                ImGui::SameLine();
                if (ImGui::Button("Diagonal")) {
                    debugCameraController_->SetPreset(OrbitCameraController::Preset::Diagonal, debugCamera_.get());
                }
                ImGui::SameLine();
                if (ImGui::Button("Front")) {
                    debugCameraController_->SetPreset(OrbitCameraController::Preset::Front, debugCamera_.get());
                }
                ImGui::SameLine();
                if (ImGui::Button("Sync to Main")) {
                    Camera* mainCam = engine_->GetCameraManager()->GetCamera("Main");
                    if (mainCam) {
                        debugCamera_->SetTranslate(mainCam->GetTranslate());
                        debugCamera_->SetRotate(mainCam->GetRotate());
                        debugCameraController_->SyncTargetFromCamera(debugCamera_.get());
                    }
                }
                ImGui::Separator();
                ImGui::Text("Debug Camera Controls (Orbit/Pan/Zoom)");
                debugCamera_->DrawDebugContents();
            } else {
                Camera* activeCam = engine_->GetCameraManager()->GetActiveCamera();
                if (activeCam) {
                    activeCam->DrawDebugContents();
                }
            }
            ImGui::EndTabItem();
        }

        // --- 2. Lights タブ (内部で BeginTabItem("Lights") を実行) ---
        DebugUI::DebugLights(directionalLight_.get(), pointLights_, spotLights_, areaLights_);

        ImGui::EndTabBar();
    }
#endif
}

// ── 入力ヘルパ ──
bool BaseScene::DownVK(uint8_t vk) const {
    return engine_->GetInputManager()->IsKeyDown(vk);
}
bool BaseScene::PressedVK(uint8_t vk) const {
    return engine_->GetInputManager()->IsKeyPressed(vk);
}
bool BaseScene::ReleasedVK(uint8_t vk) const {
    return engine_->GetInputManager()->IsKeyReleased(vk);
}

std::shared_ptr<GameObject> BaseScene::InstantiatePrefab(const std::string& prefabPath,
                                                         const Irufemi::Vector3& position) {
    auto obj = SceneSerializer::LoadPrefab(prefabPath);
    if (obj) {
        // プレハブリンク機能により、プレハブ由来でもシリアライズ可能とする
        obj->SetIsSerializable(true);
        obj->SetSourcePrefabPath(prefabPath);

        if (auto transform = obj->GetComponent<TransformComponent>()) {
            transform->SetPosition(position);
        }
        AddGameObject(obj);
    }
    return obj;
}

bool BaseScene::DownDIK(uint8_t dik) const {
    return engine_->GetInputManager()->IsKeyDownDIK(dik);
}
bool BaseScene::PressedDIK(uint8_t dik) const {
    return engine_->GetInputManager()->IsKeyPressedDIK(dik);
}
bool BaseScene::ReleasedDIK(uint8_t dik) const {
    return engine_->GetInputManager()->IsKeyReleasedDIK(dik);
}

bool BaseScene::IsButtonDown(unsigned short button) const {
    return engine_->GetInputManager()->IsButtonDown(button);
}
bool BaseScene::IsButtonPressed(unsigned short button) const {
    return engine_->GetInputManager()->IsButtonPressed(button);
}

nlohmann::json BaseScene::Serialize() const {
    nlohmann::json j;
    j["version"] = 1;

    nlohmann::json settings = nlohmann::json::object();
    if (directionalLight_) {
        nlohmann::json dl;
        dl["color"] = {directionalLight_->color.x, directionalLight_->color.y, directionalLight_->color.z,
                       directionalLight_->color.w};
        dl["direction"] = {directionalLight_->direction.x, directionalLight_->direction.y,
                           directionalLight_->direction.z};
        dl["intensity"] = directionalLight_->intensity;
        settings["directionalLight"] = dl;
    }
    // settings が空でなければ追加（今回は DirectionalLight が必ずある前提）
    if (!settings.empty()) {
        j["settings"] = settings;
    }

    nlohmann::json goArray = nlohmann::json::array();
    for (const auto& obj : gameObjects_) {
        // 親がいない（ルートの）オブジェクトのみをシリアライズ（子は再帰的に処理される）
        if (obj && !obj->GetParent() && !obj->IsDestroyed() && obj->IsSerializable()) {
            goArray.push_back(obj->Serialize());
        }
    }
    j["gameObjects"] = goArray;

    return j;
}

void BaseScene::Deserialize(const nlohmann::json& j) {
    if (j.contains("settings")) {
        const auto& settings = j["settings"];
        if (settings.contains("directionalLight")) {
            const auto& dl = settings["directionalLight"];
            if (!directionalLight_) {
                directionalLight_ = std::make_unique<DirectionalLight>();
            }
            if (dl.contains("color") && dl["color"].size() == 4) {
                directionalLight_->color = {dl["color"][0], dl["color"][1], dl["color"][2], dl["color"][3]};
            }
            if (dl.contains("direction") && dl["direction"].size() == 3) {
                directionalLight_->direction = {dl["direction"][0], dl["direction"][1], dl["direction"][2]};
            }
            if (dl.contains("intensity")) {
                directionalLight_->intensity = dl["intensity"];
            }
        }
    }

    // 古い形式（ルートが配列）への後方互換性対応
    const nlohmann::json* goArray = nullptr;
    if (j.is_array()) {
        goArray = &j;
    } else if (j.contains("gameObjects") && j["gameObjects"].is_array()) {
        goArray = &j["gameObjects"];
    } else {
        Log::OutPutLog(std::cerr, "[BaseScene] Warning: Invalid JSON format. 'gameObjects' array not found.\n");
    }

    if (goArray) {
        for (const auto& objJson : *goArray) {
            auto obj = std::make_shared<GameObject>();
            obj->SetScene(this);
            obj->Deserialize(objJson);
            obj->Initialize();
            AddGameObject(obj);
        }
    }
}

void BaseScene::Finalize() {
    ClearGameObjects();
}

DirectionalLight* BaseScene::GetDirectionalLight() const {
    return directionalLight_.get();
}

void BaseScene::SetDirectionalLight(std::unique_ptr<DirectionalLight> light) {
    directionalLight_ = std::move(light);
}

const std::vector<std::unique_ptr<PointLight>>& BaseScene::GetPointLights() const {
    return pointLights_;
}

void BaseScene::AddPointLight(std::unique_ptr<PointLight> light) {
    if (light) {
        pointLights_.push_back(std::move(light));
    }
}

const std::vector<std::unique_ptr<SpotLight>>& BaseScene::GetSpotLights() const {
    return spotLights_;
}

void BaseScene::AddSpotLight(std::unique_ptr<SpotLight> light) {
    if (light) {
        spotLights_.push_back(std::move(light));
    }
}

const std::vector<std::unique_ptr<AreaLight>>& BaseScene::GetAreaLights() const {
    return areaLights_;
}

void BaseScene::AddAreaLight(std::unique_ptr<AreaLight> light) {
    if (light) {
        areaLights_.push_back(std::move(light));
    }
}

void BaseScene::OnSuspendAudio(IrufemiEngine* engine) {
    if (IsAudioBlocking() && engine) {
        if (auto am = engine->GetAudioManager()) {
            am->PauseCategory(Irufemi::AudioCategory::SE);
        }
    }
}

void BaseScene::OnResumeAudio(IrufemiEngine* engine) {
    if (IsAudioBlocking() && engine) {
        if (auto am = engine->GetAudioManager()) {
            am->ResumeCategory(Irufemi::AudioCategory::SE);
        }
    }
}

} // namespace Irufemi
