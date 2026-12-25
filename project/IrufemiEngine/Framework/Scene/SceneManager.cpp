#include "Framework/Scene/SceneManager.h"
#include <cstdint>
#include "Core/Profiler/CpuProfiler.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Audio/AudioManager.h"
#include "Renderer/DrawManager.h"
#include "Framework/Scene/IScene.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Platform/Input/Mouse.h"
#include "Framework/Scene/SceneSerializer.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include "Renderer/System/ParticleGPU/GPUParticleManager.h"
#include "Physics/CollisionManager.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Fluid/FluidSimulation2D.h"
#include "Core/Utility/Log.h"
#include <iostream>
#include <chrono>

namespace Irufemi {

namespace {
/**
 * @class DataDrivenScene
 * @brief JSONファイルのみから構築される汎用シーン
 */
class DataDrivenScene : public BaseScene {
public:
    DataDrivenScene(const std::string& sceneFilePath) : sceneFilePath_(sceneFilePath) {}
    virtual ~DataDrivenScene() = default;

    void Initialize(IrufemiEngine* engine) override {
        BaseScene::Initialize(engine);
        SceneSerializer::Load(this, sceneFilePath_);
    }

private:
    std::string sceneFilePath_;
};
} // namespace

SceneManager::SceneManager(IrufemiEngine* engine) : engine_(engine) {}

SceneManager::~SceneManager() {
    if (initFuture_.valid()) {
        initFuture_.wait();
    }
}

// 登録順を保持しつつ登録
void SceneManager::Register(std::string_view name, Factory f) {
    std::string key(name);
    auto it = factories_.find(key);
    if (it == factories_.end()) {
        order_.push_back(key); // 新規登録時のみ順序リストに追加
        factories_.emplace(key, std::move(f));
    } else {
        it->second = std::move(f); // 既存は上書きのみ(順序は変えない)
    }
}

// シーン切替要求(次の Update 冒頭で反映)
void SceneManager::Request(std::string_view next) {
    pending_ = std::string(next);
}

// 即時切替(初期化時など)
bool SceneManager::ChangeTo(std::string_view next) {
    auto it = factories_.find(std::string(next));
    if (it == factories_.end()) {
        return false;
    }

    // シーン破棄前にGPU処理の完了を待つ (リソース解放中のアクセス違反を防ぐ)
    engine_->GetDirectXCommon()->WaitForGPU();

    // シーン破棄前に、現在のスタックの全シーンを終了させる
    for (auto it = sceneStack_.rbegin(); it != sceneStack_.rend(); ++it) {
        it->scene->OnExit();
        it->scene->Finalize();
    }
    sceneStack_.clear();

    // 次のシーンへ行く前にパーティクルの状態をクリア
    if (engine_->GetVoxelParticleManager()) {
        engine_->GetVoxelParticleManager()->Clear();
    }

    // シーン切り替え時にポストプロセスの状態とパラメータを自動リセット
    if (engine_->GetPostProcessManager()) {
        engine_->GetPostProcessManager()->Reset();
    }

    // シーン切り替え時にコリジョンマネージャーの残留コライダーと衝突履歴を安全にクリア
    if (engine_->GetCollisionManager()) {
        engine_->GetCollisionManager()->Clear();
    }

    // シーン切り替え時にカメラマネージャーの残留カメラをクリア
    if (engine_->GetCameraManager()) {
        engine_->GetCameraManager()->Clear();
    }

    // シーン切り替え時にプレハブキャッシュをクリア（古いシーンのプレハブ残留によるメモリリーク防止）
    SceneSerializer::ClearCache();

    SceneStackItem item;
    item.name = std::string(next);
    item.scene = it->second();

    // シーンにエンジンコンテキストを確実に先行バインドし、JSONロード完了まで初期化中フラグを維持
    isInitializing_ = true;
    item.scene->Initialize(engine_);

    // データがあればロード
    bool hasData = SceneSerializer::Load(item.scene.get(), std::string(next));

    // データがなくてエディタモードなら、初期状態を自動生成
#ifdef EditorMode
    if (!hasData) {
        SceneSerializer::Save(item.scene.get(), std::string(next));
    }
#endif
    isInitializing_ = false;

    // 準備完了バリア（Readiness Barrier）:
    // 同期切替であっても、Start()/プリウォームの収束と保留中の非同期アセットロード完了を待機してから
    // 初回描画ウォームアップへ進むことで、シーン開始直後のモデルポップインを構造的に防ぐ。
    while (true) {
        constexpr float kSyncPrimingStepBudgetMs = 1000.0f;
        bool primingDone = item.scene->StepPriming(kSyncPrimingStepBudgetMs);
        bool assetsDone = !engine_->IsAssetLoading();
        if (primingDone && assetsDone) {
            break;
        }
        if (!assetsDone) {
            if (!engine_->WaitForAssetLoading()) {
                break; // 安全タイムアウト時は無限ループを防いで抜ける
            }
        }
    }

    item.scene->OnEnter();           // シーン開始
    item.scene->WarmUpRenderState(); // 初回描画ステートのウォームアップ

    sceneStack_.push_back(std::move(item));
    wasLoading_ = false;

    engine_->SetTimeScale(1.0f); // 時間の進みもリセット
    engine_->SetCursorLocked(!sceneStack_.back().scene->IsCursorVisible());
    return true;
}

void SceneManager::PushScene(std::string_view name) {
    std::string key(name);
    auto it = factories_.find(key);
    if (it == factories_.end()) {
        return;
    }

    // 重ねるだけのシーン遷移では既存リソースを破棄しないため、GPUの完了待機は不要（FPS低下・スパイクの原因となるため削除）
    // engine_->GetDirectXCommon()->WaitForGPU();

    if (!sceneStack_.empty()) {
        // 現在の最前面シーンをサスペンド状態にする（バックグラウンドへ）
        sceneStack_.back().scene->OnSuspend();
    }

    SceneStackItem item;
    item.name = std::string(name);
    item.scene = it->second();

    // 重複シーンのオーディオ一時停止処理へ委譲（SE等の個別カテゴリ制御はシーン側にカプセル化）
    if (!sceneStack_.empty()) {
        item.scene->OnSuspendAudio(engine_);
    }

    // シーンにエンジンコンテキストを確実に先行バインド
    item.scene->Initialize(engine_);

    // データがあればロード
    bool hasData = SceneSerializer::Load(item.scene.get(), std::string(name));

    // データがなくてエディタモードなら、初期状態を自動生成
#ifdef EditorMode
    if (!hasData) {
        SceneSerializer::Save(item.scene.get(), std::string(name));
    }
#endif

    item.scene->OnEnter();           // 新しいシーン開始
    item.scene->WarmUpRenderState(); // 初回描画ステートのウォームアップ

    sceneStack_.push_back(std::move(item));

    engine_->SetCursorLocked(!sceneStack_.back().scene->IsCursorVisible());
}

void SceneManager::PopScene() {
    if (sceneStack_.empty()) {
        return;
    }

    engine_->GetDirectXCommon()->WaitForGPU();

    bool shouldClearParticles = sceneStack_.back().scene->ShouldClearParticlesOnPop();

    // 最前面のシーンの終了処理
    sceneStack_.back().scene->OnExit();
    sceneStack_.back().scene->Finalize();
    sceneStack_.pop_back();

    // オーバーレイ復帰時にゲーム内エフェクトが消滅するのを防ぐため、明示要求時のみクリア
    if (shouldClearParticles) {
        if (engine_->GetVoxelParticleManager()) {
            engine_->GetVoxelParticleManager()->Clear();
        }
        if (engine_->GetGPUParticleManager()) {
            engine_->GetGPUParticleManager()->ClearAllParticles();
        }
    }

    if (!sceneStack_.empty()) {
        // 次のシーンが最前面に復帰するためレジューム処理を行う
        sceneStack_.back().scene->OnResume();
        sceneStack_.back().scene->OnResumeAudio(engine_);
        engine_->SetCursorLocked(!sceneStack_.back().scene->IsCursorVisible());
    } else {
        engine_->SetCursorLocked(false);
    }
}

void SceneManager::TransitionTo(std::string_view next, SceneTransition::Type type, float duration, EaseType easeType,
                                const std::optional<Irufemi::Vector4>& customColor) {
    if (transitionPhase_ != TransitionPhase::None) {
        return; // 二重遷移防止
    }

    pendingTransition_ = std::string(next);
    pendingType_ = type;
    pendingDuration_ = duration;
    pendingEaseType_ = easeType;
    pendingColor_ = customColor;
    transitionPhase_ = TransitionPhase::Closing;

    engine_->GetSceneTransition()->Start(type, duration, true, easeType, customColor);
}

void SceneManager::LoadScene(const std::string& sceneJsonName, SceneTransition::Type type, float duration,
                             EaseType easeType, const std::optional<Irufemi::Vector4>& customColor) {
    // 未登録の場合、DataDrivenScene を生成するファクトリを自動登録
    if (factories_.find(sceneJsonName) == factories_.end()) {
        Register(sceneJsonName, [sceneJsonName]() { return std::make_unique<DataDrivenScene>(sceneJsonName); });
    }

    // 通常の遷移処理に回す
    TransitionTo(sceneJsonName, type, duration, easeType, customColor);
}

bool SceneManager::UpdateLoadStatus() {
    bool isLoading = IsLoading();

    if (isLoading) {
        // ロード画面のアニメーションなどのための時間加算は実時間で行う
        loadingTimer_ += engine_->GetRealDeltaTime();

        // 0.3秒かけてふわっとフェードイン
        if (loadingFadeInDuration_ > 0.001f) {
            loadingFadeAlpha_ = (std::min)(1.0f, loadingTimer_ / loadingFadeInDuration_);
        } else {
            loadingFadeAlpha_ = 1.0f;
        }
    } else if (transitionPhase_ != TransitionPhase::Opening) {
        loadingTimer_ = 0.0f;
        loadingFadeAlpha_ = 0.0f;
    }

    if (isLoading != wasLoading_) {
        if (isLoading) {
            // ロード中はマウスカーソルを表示させる
            engine_->SetCursorLocked(false);
        } else {
            // ロード完了時に、現在のシーン本来の設定に戻す
            if (!sceneStack_.empty()) {
                engine_->SetCursorLocked(!sceneStack_.back().scene->IsCursorVisible());
            }
        }
        wasLoading_ = isLoading;
    }
    return isLoading;
}

void SceneManager::ProcessImmediateTransition() {
    if (!pending_.empty()) {
        // 起動直後（前のシーンが存在しない初回ブート）は、初回フレームから 100% 不透明で
        // ローディング画面を提示する（First-Frame Atomicity: 真っ黒・フェードイン待ちラグの排除）
        const bool isColdBoot = sceneStack_.empty();

        pendingTransition_ = pending_;
        StartAsyncInitialize(pending_); // 即時切替の場合も非同期初期化を開始する
        transitionPhase_ = TransitionPhase::Initializing;
        pending_.clear();

        if (isColdBoot) {
            loadingTimer_ = loadingFadeInDuration_;
            loadingFadeAlpha_ = 1.0f;
        }
    }
}

void SceneManager::ProcessTransitionPhase(bool& isLoading) {
    if (transitionPhase_ == TransitionPhase::Closing) {
        // フェードアウト完了待ち
        if (engine_->GetSceneTransition()->IsOutFinished()) {
            // 新しいシーンに非同期で切り替え、裏ロード開始
            StartAsyncInitialize(pendingTransition_);
            transitionPhase_ = TransitionPhase::Initializing; // 初期化フェーズへ
            isLoading = UpdateLoadStatus(); // 即座に最新のロード状況（isLoading=true, loadingFadeAlpha等）を同期反映
        }
    } else if (transitionPhase_ == TransitionPhase::Initializing) {
        // バックグラウンドでのシーン破棄・初期化完了待ち
        if (!initFuture_.valid()) {
            // フェイルセーフ: 非同期タスクが起動されなかった場合（未登録シーン等）に Initializing
            // で永久停止しないよう安全復帰
            Log::OutPutLog(std::cerr,
                           "[SceneManager] Warning: TransitionPhase::Initializing entered with invalid initFuture_. "
                           "Recovering to None.\n");
            pendingTransition_.clear();
            isInitializing_ = false;
            isAsyncInitializing_.store(false);
            transitionPhase_ = TransitionPhase::None;
        } else if (initFuture_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            try {
                initFuture_.get(); // ワーカースレッドの完了待機および例外の再スロー
            } catch (const std::exception& e) {
                Log::OutPutLog(std::cerr,
                               std::string("[SceneManager] Scene async initialization failed: ") + e.what() + "\n");
            } catch (...) {
                Log::OutPutLog(std::cerr, "[SceneManager] Scene async initialization failed with unknown exception\n");
            }

            {
                std::lock_guard<std::mutex> lock(nextSceneMutex_);
                if (nextScene_) {
                    SceneStackItem item;
                    item.name = pendingTransition_;
                    item.scene = std::move(nextScene_);
                    // ここではまだ呼ばない（ロード完了後に呼ぶ）
                    sceneStack_.push_back(std::move(item));
                }
            }

            pendingTransition_.clear(); // ロード完了後にクリアする
            isInitializing_ = false;
            isAsyncInitializing_.store(false);

            // ポーズ可能なシーンかどうかに応じてマウスをロック
            if (!sceneStack_.empty()) {
                engine_->SetCursorLocked(!sceneStack_.back().scene->IsCursorVisible());
            }

            transitionPhase_ = TransitionPhase::LoadingWait; // ロード待機フェーズへ
            if (loadMetrics_.active) {
                auto now = std::chrono::steady_clock::now();
                loadMetrics_.waitStartTime = now;
                loadMetrics_.asyncInitMs =
                    std::chrono::duration<double, std::milli>(now - loadMetrics_.loadStartTime).count();
                loadMetrics_.primingFrames = 0;
                loadMetrics_.primingDoneRecorded = false;
                loadMetrics_.assetDoneRecorded = false;
            }
            // ※従来のメインスレッド一括 WarmUpRenderState() は廃止。
            // LoadingWait フェーズにて、描画ループを回しながらタイムスライス（StepPriming）で毎フレーム分散実行します。
        }
    } else if (transitionPhase_ == TransitionPhase::LoadingWait) {
        // タイムスライス初期化（StepPriming）:
        // 一括 Start() による数秒フリーズ（25〜30FPS低下）を防ぐため、毎フレーム最大
        // primingBudgetMs_（4.0ms予算）分だけ 初期化を分散消化し、ローディング画面の 60FPS 描画を維持する。
        bool isPrimingDone = true;
        if (!sceneStack_.empty()) {
            IRUFEMI_PROFILE_CATEGORY("Load", "SceneManager::StepPriming");
            auto t0 = std::chrono::steady_clock::now();
            isPrimingDone = sceneStack_.back().scene->StepPriming(primingBudgetMs_);
            auto ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (ms > primingBudgetMs_ * 2.0f) {
                Log::OutPutLog(std::cout,
                               std::format("[SceneManager] Warning: StepPriming took: {:.2f}ms (Budget: {:.2f}ms)\n",
                                           ms, primingBudgetMs_));
            }
        }

        bool isAssetLoading = engine_->IsAssetLoading();
        bool durationMet = (loadingTimer_ >= minLoadingDuration_);

        if (loadMetrics_.active) {
            auto now = std::chrono::steady_clock::now();
            if (!loadMetrics_.primingDoneRecorded) {
                ++loadMetrics_.primingFrames;
                if (isPrimingDone) {
                    loadMetrics_.primingDoneTime = now;
                    loadMetrics_.primingDoneRecorded = true;
                }
            }
            if (!loadMetrics_.assetDoneRecorded && !isAssetLoading) {
                loadMetrics_.assetDoneTime = now;
                loadMetrics_.assetDoneRecorded = true;
            }
        }

        // 全オブジェクトのStart()完了 かつ 全アセットのロード完了 かつ 最低表示保証時間を満たすのを待つ
        if (isPrimingDone && !isAssetLoading && durationMet) {
            transitionPhase_ = TransitionPhase::Opening;
            loadingDismissTimer_ = 0.0f;

            // ---------------------------------------------------------
            // 【重要】フェードイン中 (Opening) は Update() がスキップされるため、
            // そのまま Draw() が呼ばれると、未初期化の定数バッファ（ゼロ行列）や
            // 前シーンのカメラデータが使われてしまい、深刻な点滅・描画崩れが発生する。
            // これを防ぐため、ゲームロジック（Update）は動かさずに、描画ステート・
            // GPUスキニング予約・初回フレームデータ提出（WarmUpRenderState）のみを安全に済ませる。
            // ---------------------------------------------------------
            auto tWarmUp0 = std::chrono::steady_clock::now();
            if (!sceneStack_.empty()) {
                IRUFEMI_PROFILE_CATEGORY("Load", "SceneManager::OnEnterAndWarmUp");
                sceneStack_.back().scene->OnEnter(); // ロード完了直後にBGM再生等を開始
                sceneStack_.back().scene->WarmUpRenderState();
            }
            const double warmUpMs =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tWarmUp0).count();

            if (loadMetrics_.active) {
                auto openingStart = std::chrono::steady_clock::now();
                const double totalLoadMs =
                    std::chrono::duration<double, std::milli>(openingStart - loadMetrics_.loadStartTime).count();
                const auto primingDoneAt =
                    loadMetrics_.primingDoneRecorded ? loadMetrics_.primingDoneTime : openingStart;
                const auto assetDoneAt = loadMetrics_.assetDoneRecorded ? loadMetrics_.assetDoneTime : openingStart;
                const double primingCompleteMs =
                    std::chrono::duration<double, std::milli>(primingDoneAt - loadMetrics_.waitStartTime).count();
                const double assetCompleteMs =
                    std::chrono::duration<double, std::milli>(assetDoneAt - loadMetrics_.waitStartTime).count();
                const auto realWorkDoneAt = (primingDoneAt > assetDoneAt) ? primingDoneAt : assetDoneAt;
                const double artificialWaitMs =
                    (std::max)(0.0, std::chrono::duration<double, std::milli>(tWarmUp0 - realWorkDoneAt).count());

                Log::OutPutLog(
                    std::cout,
                    std::format("[SceneManager-Perf] Load breakdown for '{}': Total={:.2f}ms | AsyncInit={:.2f}ms | "
                                "PrimingComplete={:.2f}ms ({} frames) | AssetComplete={:.2f}ms | "
                                "ArtificialWait(minLoadingDuration)={:.2f}ms | WarmUp={:.2f}ms\n",
                                loadMetrics_.sceneName, totalLoadMs, loadMetrics_.asyncInitMs, primingCompleteMs,
                                loadMetrics_.primingFrames, assetCompleteMs, artificialWaitMs, warmUpMs));
                loadMetrics_.active = false;
            }

            // --profile-load 有効時はロード完了（Opening突入）タイミングでセッションを終了・レポート出力
            if (loadProfilingEnabled_) {
                auto& profiler = CpuProfiler::GetInstance();
                if (ownsLoadProfileSession_ ||
                    (profiler.IsSessionActive() && profiler.GetCurrentSessionName() == "BootLoad")) {
                    profiler.EndSession();
                    ownsLoadProfileSession_ = false;
                }
            }

            // ロードが完了した瞬間に、フェードインを開始する
            engine_->GetSceneTransition()->Start(pendingType_, pendingDuration_, false, pendingEaseType_,
                                                 pendingColor_);
        }
    } else if (transitionPhase_ == TransitionPhase::Opening) {
        // Openingフェーズ：新シーンの描画を開始しつつ、ローディング画面を0.5秒かけてフェードアウト
        loadingDismissTimer_ += engine_->GetRealDeltaTime();
        float fadeProgress =
            (loadingFadeDuration_ > 0.001f) ? (std::min)(1.0f, loadingDismissTimer_ / loadingFadeDuration_) : 1.0f;
        loadingFadeAlpha_ = 1.0f - fadeProgress;

        // ポストプロセス演出完了 かつ ローディング画面フェードアウト完了で遷移終了
        if (engine_->GetSceneTransition()->IsFinished() && fadeProgress >= 1.0f) {
            transitionPhase_ = TransitionPhase::None;
            loadingFadeAlpha_ = 0.0f;
            loadingTimer_ = 0.0f;

            // 遷移完了マイルストーン：トランジション演出（PostUI）の完全終了保証
            if (auto ppm = engine_->GetPostProcessManager()) {
                ppm->ResetPostUI();
            }
        }
    }

    // ロード中かどうかを最新の状態で再評価する（非同期初期化が開始された直後を考慮）
    isLoading = IsLoading();
}

void SceneManager::UpdateActiveScenes() {
    if (!sceneStack_.empty()) {
        // ※フェードイン中 (Opening) は Update を呼ばないよう制限
        if (transitionPhase_ != TransitionPhase::Opening) {
            // 上層（末尾）から順に、UpdateBlocking が true のシーンを見つける
            int32_t updateStartIndex = static_cast<int32_t>(sceneStack_.size()) - 1;
            for (int32_t i = static_cast<int32_t>(sceneStack_.size()) - 1; i >= 0; --i) {
                updateStartIndex = i;
                if (sceneStack_[i].scene->IsUpdateBlocking()) {
                    break;
                }
            }
            // 見つけたシーンから上層へ順番に Update を実行
            size_t initialSize = sceneStack_.size();
            for (int32_t i = updateStartIndex; i < static_cast<int32_t>(sceneStack_.size()); ++i) {
                sceneStack_[i].scene->Update();
                // Update中にPush/Popが行われた場合は、誤作動（同じ入力での即座の反応等）を防ぐためループを抜ける
                if (sceneStack_.size() != initialSize) {
                    break;
                }
            }
        }
    }
}

void SceneManager::Update() {
    // 1. ロード状況の確認とカーソル制御
    bool isLoading = UpdateLoadStatus();

#if defined(_DEBUG) || defined(EditorMode) || defined(DEVELOPMENT)
    // デバッグ用の即時リロード機能（ゲームプレイの R キー「ロックオン解除」と競合しないよう Ctrl+Shift+R に限定）
    if (auto* input = engine_->GetInputManager();
        input && input->IsKeyDown(VK_CONTROL) && input->IsKeyDown(VK_SHIFT) && input->IsKeyPressed('R')) {
        const Key& currentScene = GetCurrent();
        // ロード中や遷移中でなければリロード要求を発行
        if (!currentScene.empty() && !isLoading && pending_.empty() && transitionPhase_ == TransitionPhase::None) {
            Request(currentScene);
        }
    }
#endif

    // 2. 即時シーン切り替え要求の処理
    ProcessImmediateTransition();

    // 3. 遷移プロセスの更新
    ProcessTransitionPhase(isLoading);

    // ロード中であれば、ここで更新を止めてLoadingUIだけアニメーションさせる
    if (isLoading) {
        return;
    }

    // 4. ロード完了時のみ、シーン自体のUpdateを回す
    UpdateActiveScenes();
}

void SceneManager::Draw() {
    // ロード中（非同期初期化やアセット読み込み中）は新シーンの Update がまだ呼ばれておらず、
    // 未初期化の行列で描画されてしまう（しろ飛び等の原因になる）ため、背景の描画をスキップする。
    // （画面はクリアカラーで塗りつぶされ、維持されたトランジションエフェクトで覆われる）
    if (IsLoading()) {
        return;
    }

    if (!sceneStack_.empty()) {
        // 上層（末尾）から順に、DrawBlocking が true のシーンを見つける
        int32_t drawStartIndex = static_cast<int32_t>(sceneStack_.size()) - 1;
        for (int32_t i = static_cast<int32_t>(sceneStack_.size()) - 1; i >= 0; --i) {
            drawStartIndex = i;
            if (sceneStack_[i].scene->IsDrawBlocking()) {
                break;
            }
        }
        // 見つけたシーンから上層へ順番に Draw を実行
        for (int32_t i = drawStartIndex; i < static_cast<int32_t>(sceneStack_.size()); ++i) {
            sceneStack_[i].scene->Draw();
        }
    }
}

IScene* SceneManager::GetCurrentScene() const {
    return sceneStack_.empty() ? nullptr : sceneStack_.back().scene.get();
}

const SceneManager::Key& SceneManager::GetCurrent() const {
    static const Key emptyKey = "";
    return sceneStack_.empty() ? emptyKey : sceneStack_.back().name;
}

// 並び順は登録順
std::vector<SceneManager::Key> SceneManager::GetRegisteredKeys() const {
    return order_;
}

bool SceneManager::IsLoading() const {
    // シーン遷移フェーズ中（非同期初期化中またはアセット完了・最低保証待機中）をロード状態とみなす
    // ゲームプレイ進行中（None）にバックグラウンドタスク等で誤ってロード画面が割り込むのを防止
    if (transitionPhase_ == TransitionPhase::Initializing) {
        return true;
    }
    if (transitionPhase_ == TransitionPhase::LoadingWait) {
        return true;
    }
    return false;
}

bool SceneManager::ShouldDrawLoadingScreen() const {
    // 初期化中およびロード待機中は描画
    if (transitionPhase_ == TransitionPhase::Initializing || transitionPhase_ == TransitionPhase::LoadingWait) {
        return true;
    }
    // Opening中（新シーン突入時）は、フェードアウトが完全に完了するまで描画を継続
    if (transitionPhase_ == TransitionPhase::Opening && loadingFadeAlpha_ > 0.001f) {
        return true;
    }
    return false;
}

void SceneManager::StartAsyncInitialize(const Key& next) {
    auto it = factories_.find(std::string(next));
    if (it == factories_.end()) {
        return;
    }

    // 先行する非同期初期化タスクが存在する場合は完了を待機して多重起動・リソース競合を防止
    if (initFuture_.valid()) {
        initFuture_.wait();
        try {
            initFuture_.get();
        } catch (...) {
        }
    }

    auto tMainStart = std::chrono::steady_clock::now();

    // シーン遷移ロード計測セッションの開始（BenchmarkRunner 等で既にアクティブな場合は上書きしない）
    if (loadProfilingEnabled_) {
        auto& profiler = CpuProfiler::GetInstance();
        if (!profiler.IsSessionActive()) {
            profiler.BeginSession("SceneLoad_" + next);
            ownsLoadProfileSession_ = true;
        }
    }

    loadMetrics_ = LoadMetrics{};
    loadMetrics_.sceneName = next;
    loadMetrics_.loadStartTime = tMainStart;
    loadMetrics_.active = true;

    IRUFEMI_PROFILE_CATEGORY("Load", "SceneManager::StartAsyncInitialize:" + next);

    Factory factory = it->second;
    Key previousScene = GetCurrent();
    isAsyncInitializing_.store(true);
    isInitializing_ = true;
    wasLoading_ = false;
    engine_->SetTimeScale(1.0f); // 時間の進みをリセット

    // 退場シーン側の音声維持ポリシーは sceneStack_ を破棄する前に確定させる
    bool shouldStopSE = true;
    if (!sceneStack_.empty() && sceneStack_.back().scene) {
        shouldStopSE = sceneStack_.back().scene->ShouldStopSEOnTransition();
    }

    // --- 【重要】---
    // シーン破棄前に、現在溜まっている描画・コンピュートタスクを破棄する。
    engine_->GetDrawManager()->ClearAllQueues();

    // 一線級エンジン（UE5 GameThread + D3D12 Deferred Deletion Queue）標準設計:
    // ゲームオブジェクトの論理破棄（OnExit / Finalize / OnDestroy）はメインスレッド上で安全に完結させ、
    // GPUリソースおよびディスクリプタの実体解放は DirectXCommon::ReleaseAfterFence / FreeAfterFence により
    // GPUフェンス完了後まで自動遅延させる（WaitForGPU によるブロッキングとワーカースレッド競合を両方根絶）。
    if (!sceneStack_.empty()) {
        auto tTeardown0 = std::chrono::steady_clock::now();
        for (auto rit = sceneStack_.rbegin(); rit != sceneStack_.rend(); ++rit) {
            rit->scene->OnExit();
            rit->scene->Finalize();
        }
        sceneStack_.clear();
        SceneSerializer::ClearCache();
        auto msTeardown =
            std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tTeardown0).count();
        Log::OutPutLog(
            std::cout,
            std::format(
                "[SceneManager-Perf] [MainThread] Scene teardown finished in: {:.2f}ms (Deferred GPU release)\n",
                msTeardown));
    }

    // 次のシーンへ行く前にパーティクルの状態をクリア
    if (engine_->GetVoxelParticleManager()) {
        engine_->GetVoxelParticleManager()->Clear();
    }
    if (engine_->GetGPUParticleManager()) {
        engine_->GetGPUParticleManager()->ClearAllParticles();
    }

    // シーン切り替え時にポストプロセスの環境状態（PreUI）とパラメータを自動リセット（暗幕等のPostUI演出は維持）
    if (engine_->GetPostProcessManager()) {
        engine_->GetPostProcessManager()->Reset(PostProcessManager::Layer::PreUI);
    }

    // シーン切り替え時にコリジョンマネージャーの残留コライダーと衝突履歴を安全にクリア
    if (engine_->GetCollisionManager()) {
        engine_->GetCollisionManager()->Clear();
    }

    // シーン切り替え時にカメラマネージャーの残留カメラをクリア
    if (engine_->GetCameraManager()) {
        engine_->GetCameraManager()->Clear();
    }

    // シーン切り替え時に前シーン・遷移演出の残留SEを確実に停止・破棄（新シーンへの音漏れを根絶）
    // ※ただし、退場するシーンが音声維持を要求している場合（Titleからの出撃など）は、シームレスな出撃ジェット音の突入同期を保護・維持する
    if (engine_->GetAudioManager() && shouldStopSE) {
        engine_->GetAudioManager()->StopCategory(Irufemi::AudioCategory::SE);
    }

    // シーン切り替え時に流体シミュレーションの残存運動量・渦を完全にゼロクリア（シーン間での速度累積バグを根絶）
    if (auto fluid = engine_->GetFluidSimulation()) {
        fluid->Reset();
    }

    auto msMainTearDown =
        std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tMainStart).count();
    Log::OutPutLog(
        std::cout,
        std::format("[SceneManager-Perf] StartAsyncInitialize MainThread handoff took: {:.2f}ms (Zero GPU blocking)\n",
                    msMainTearDown));

    initFuture_ = std::async(std::launch::async, [this, factory, next]() {
        // 例外発生時でも確実に isAsyncInitializing_ を解除する RAII ガード
        struct AsyncInitFlagGuard {
            std::atomic<bool>& flag;
            ~AsyncInitFlagGuard() {
                flag.store(false);
            }
        } asyncFlagGuard{isAsyncInitializing_};

        IRUFEMI_PROFILE_CATEGORY("Load", "Scene::AsyncWorker:" + next);
        auto tWorker0 = std::chrono::steady_clock::now();
        Log::OutPutLog(std::cout, "[SceneManager-Perf] [WorkerThread] Start async loading for: " + next + "\n");

        // 新しいシーンを生成
        auto newScene = factory();

        // 初期化（裏ロード: シーンにエンジンコンテキストを先行バインド）
        auto tInit0 = std::chrono::steady_clock::now();
        {
            IRUFEMI_PROFILE_CATEGORY("Load", "Scene::Initialize:" + next);
            newScene->Initialize(engine_);
        }
        auto msInit = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tInit0).count();

        // データがあればロード
        auto tLoad0 = std::chrono::steady_clock::now();
        bool hasData = false;
        {
            IRUFEMI_PROFILE_CATEGORY("Load", "SceneSerializer::Load:" + next);
            hasData = SceneSerializer::Load(newScene.get(), next);
        }
        auto msLoad = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tLoad0).count();

        // データがなくてエディタモードなら、初期状態を自動生成
#ifdef EditorMode
        if (!hasData) {
            SceneSerializer::Save(newScene.get(), next);
        }
#endif

        // メインスレッドへ渡すための準備
        {
            std::lock_guard<std::mutex> lock(nextSceneMutex_);
            nextScene_ = std::move(newScene);
        }

        auto msTotalWorker =
            std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - tWorker0).count();
        Log::OutPutLog(std::cout,
                       std::format("[SceneManager-Perf] [WorkerThread] Finished async load for: {} in {:.2f}ms "
                                   "(newScene->Initialize: {:.2f}ms, SceneSerializer::Load: {:.2f}ms)\n",
                                   next, msTotalWorker, msInit, msLoad));

        isAsyncInitializing_.store(false);
    });
}

} // namespace Irufemi
