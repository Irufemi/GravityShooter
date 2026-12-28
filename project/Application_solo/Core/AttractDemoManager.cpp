#include "Core/AttractDemoManager.h"
#include <string_view>
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/JsonUtility.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Scene/IScene.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Platform/Input/InputManager.h"
#include "Platform/Input/Mouse.h"
#include "Scenes/Title/TitleSceneDirectorComponent.h"
#include "Scenes/Title/TitleMenuControllerComponent.h"
#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "UI/UISound.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include "Player/PlayerHealthComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "Level/StageIntroDirectorComponent.h"
#include "Effects/EffectManagerComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "Player/PlayerDamageVisualizerComponent.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace Irufemi;

namespace {
// 初期カーソル・ボタン・スイープデフォルト座標比率（UI論理解像度に対する正規化比率）
constexpr Irufemi::Vector2 kInitialSweepStartRatio = {0.5f, 650.0f / 720.0f};
constexpr Irufemi::Vector2 kDefaultStartButtonRatio = {0.5f, 420.0f / 720.0f};
constexpr Irufemi::Vector2 kDefaultHowToPlayButtonRatio = {0.5f, 490.0f / 720.0f};
constexpr Irufemi::Vector2 kDefaultOptionsButtonRatio = {0.5f, 560.0f / 720.0f};
constexpr Irufemi::Vector2 kDefaultSweepRightRatio = {820.0f / 1280.0f, 310.0f / 720.0f};
constexpr Irufemi::Vector2 kDefaultSweepCenterRatio = {0.5f, 210.0f / 720.0f};
constexpr Irufemi::Vector2 kDefaultSweepLeftRatio = {460.0f / 1280.0f, 330.0f / 720.0f};
constexpr float kDebrisSweepOffsetX = 40.0f;

// UI論理解像度から正規化比率を実座標へ変換
inline Irufemi::Vector2 ResolveUIPos(const Irufemi::IrufemiEngine* engine, const Irufemi::Vector2& ratio) {
    if (!engine) {
        return {0.0f, 0.0f};
    }
    const Irufemi::Vector2 uiRes = engine->GetUIResolution();
    return {uiRes.x * ratio.x, uiRes.y * ratio.y};
}

// タイトルデモタイムライン・遷移時間
constexpr float kTitleFadeTransitionDuration = 0.3f;
constexpr float kLaunchCancelFadeDuration = 0.2f;
constexpr float kTransitionShowcaseLaunchDelay = 3.00f;
constexpr float kShowcaseLaunchDelay = 1.50f;
constexpr float kSweepRightEndTime = 1.40f;
constexpr float kSweepCrossEndTime = 2.80f;
constexpr float kSweepSegmentDuration = 1.40f;
constexpr float kDemoPulseTriggerRatio = 0.45f;
constexpr float kParticleSweepToStartDuration = 1.20f;
constexpr float kParticleSweepToStartEndTime = 4.00f;
constexpr float kParticleStartHoverEndTime = 4.70f;
constexpr float kAttractSweepToHowToEndTime = 4.20f;
constexpr float kAttractHowToHoverEndTime = 5.60f;
constexpr float kAttractMoveToOptionsDuration = 0.50f;
constexpr float kAttractOptionsHoverEndTime = 7.00f;
constexpr float kAttractMoveToStartDuration = 0.60f;
constexpr float kAttractStartApproachEndTime = 8.00f;
constexpr float kAttractStartHoverEndTime = 8.60f;

// インゲーム・リザルトデモ制御パラメータ
constexpr int32_t kInstantKillDamage = 99999;
constexpr float kBossInstantKillDamage = 99999.0f;
constexpr float kInGameSkipEnableDelay = 0.30f;
constexpr float kFallbackIntroCompleteDelay = 3.0f;
constexpr float kGameOverShowcaseKillDelay = 1.50f;
constexpr float kInGameReturnTransitionDuration = 0.65f;
constexpr float kSkipReturnTransitionDuration = 0.35f;
const Irufemi::Vector4 kGravityTransitionColor = {0.005f, 0.015f, 0.035f, 1.0f};
constexpr float kResultClearWaitDuration = 4.00f;
constexpr float kResultGameOverWaitDuration = 1.80f;
constexpr float kResultParticleGameOverWaitDuration = 2.00f;
constexpr float kResultBgmFadeDuration = 0.75f;
constexpr float kResultTransitionDuration = 0.8f;
const Irufemi::Vector4 kResultTransitionColor = {0.01f, 0.03f, 0.06f, 1.0f};

// デモ案内HUDパラメータ
constexpr float kDemoHudFontScale = 22.0f;
constexpr int32_t kDemoHudSortingOrder = 1000;
constexpr float kDemoHudTopMarginY = 36.0f;
constexpr float kDemoHudBlinkSpeed = 2.8f;
constexpr float kDemoHudMinAlpha = 0.30f;
constexpr float kDemoHudAlphaRange = 0.55f;
constexpr float kDemoHudCyanR = 0.30f;
constexpr float kDemoHudCyanG = 0.90f;
constexpr float kDemoHudCyanB = 1.0f;
const Irufemi::Vector4 kDemoHudInitialColor = {kDemoHudCyanR, kDemoHudCyanG, kDemoHudCyanB, 0.0f};
constexpr float kDemoHudGoldR = 1.0f;
constexpr float kDemoHudGoldG = 0.85f;
constexpr float kDemoHudGoldB = 0.25f;

// 2次ベジェ曲線補間
inline Irufemi::Vector2 EvaluateQuadraticBezier(const Irufemi::Vector2& p0, const Irufemi::Vector2& p1,
                                                const Irufemi::Vector2& p2, float t) {
    float u = 1.0f - t;
    return {u * u * p0.x + 2.0f * u * t * p1.x + t * t * p2.x, u * u * p0.y + 2.0f * u * t * p1.y + t * t * p2.y};
}

// 3次エルミート補間（SmoothStep）
inline float SmoothStep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
} // namespace

AttractDemoManager::AttractDemoManager(const Config& config)
    : config_(config), isKioskLoopMode_(config.enabledOnStart), demoMode_(config.defaultMode) {}

void AttractDemoManager::LoadConfigFromJson(const std::string& path) {
    nlohmann::json j;
    if (!Irufemi::JsonUtility::LoadFromFile(path, j)) {
        return; // ファイル未配置時はデフォルト値を安全に維持
    }
    if (j.contains("idleThreshold") && j["idleThreshold"].is_number()) {
        idleThreshold_ = (std::max)(0.5f, j["idleThreshold"].get<float>());
    }
    if (j.contains("inGameDuration") && j["inGameDuration"].is_number()) {
        inGameDuration_ = (std::max)(1.0f, j["inGameDuration"].get<float>());
    }
    if (j.contains("bossCombatShowcaseDuration") && j["bossCombatShowcaseDuration"].is_number()) {
        bossCombatShowcaseDuration_ = (std::max)(1.0f, j["bossCombatShowcaseDuration"].get<float>());
    }
    if (j.contains("f8CooldownDuration") && j["f8CooldownDuration"].is_number()) {
        f8CooldownDuration_ = (std::max)(0.05f, j["f8CooldownDuration"].get<float>());
    }
}

void AttractDemoManager::OnInitialize(IrufemiEngine* engine) {
    engine_ = engine;
    LoadConfigFromJson();
    previousScene_ = "";
    isKioskLoopMode_ = config_.enabledOnStart;
    isKioskModeActive_ = config_.enabledOnStart;
    isAttractModeActive_ = config_.enabledOnStart;
    demoMode_ = config_.defaultMode;
    isDemoPlaying_ = false;
    isDemoInGame_ = false;
    hasSubmitted_ = false;
    hasTriggeredReturn_ = false;
    wasF8Down_ = false;
    wasF7Down_ = false;
    wasF6Down_ = false;
    wasF5Down_ = false;
    f8CooldownTimer_ = 0.0f;
    idleTimer_ = 0.0f;
    demoTimeline_ = 0.0f;
    inGameTimer_ = 0.0f;
    combatTimer_ = 0.0f;
    resultTimer_ = 0.0f;

    // 現在のUI論理解像度からタイムライン基準座標を初期化
    posSweepStart_ = ResolveUIPos(engine_, kInitialSweepStartRatio);
    posSweepRight_ = ResolveUIPos(engine_, kDefaultSweepRightRatio);
    posSweepCenter_ = ResolveUIPos(engine_, kDefaultSweepCenterRatio);
    posSweepLeft_ = ResolveUIPos(engine_, kDefaultSweepLeftRatio);
    posHowToPlay_ = ResolveUIPos(engine_, kDefaultHowToPlayButtonRatio);
    posOptions_ = ResolveUIPos(engine_, kDefaultOptionsButtonRatio);
    posStart_ = ResolveUIPos(engine_, kDefaultStartButtonRatio);

    // 起動時デモが有効な場合、第1フレームが始まる前にあらかじめ初期カーソル位置を設定
    // （メインループの更新順序の隙間による画面中央からの瞬間ワープ外力を物理的に根絶）
    if (isKioskLoopMode_) {
        isDemoPlaying_ = true;
        if (auto input = engine_->GetInputManager()) {
            input->SetVirtualCursorPosition(posSweepStart_);
            if (auto mouse = input->GetMouse()) {
                mouse->SetVirtualPosition(posSweepStart_, true);
            }
        }
    }
}

void AttractDemoManager::OnFinalize() {
    StopAllDemo(false);
    CleanupDemoHud();
    isKioskModeActive_ = false;
    isAttractModeActive_ = false;
    engine_ = nullptr;
}

void AttractDemoManager::OnUpdate(float deltaTime) {
    if (!engine_) {
        return;
    }

#ifdef EditorMode
    // エディタ非Play（Edit）状態では、ゲームデモのタイマー更新や自動遷移を完全停止
    if (!engine_->IsPlayMode()) {
        isKioskModeActive_ = false;
        isAttractModeActive_ = false;
        isDemoPlaying_ = false;
        isDemoInGame_ = false;
        return;
    }
#endif

    if (deltaTime <= 0.0f) {
        return;
    }

    // 1. F8キーの監視（全シーン共通・最優先処理、多重発火防止クールダウン適用）
    UpdateF8Input(deltaTime);

    // 静的フラグの同期更新（ゲームコンポーネントからの入力遮断判定用）
    isKioskModeActive_ = isKioskLoopMode_;
    isAttractModeActive_ = (isKioskLoopMode_ || isDemoPlaying_ || isDemoInGame_);

    auto sm = engine_->GetSceneManager();
    if (!sm) {
        return;
    }

    const std::string& currentScene = sm->GetCurrent();

    // ベンチマークシーン滞在中はデモ・放置タイマーを一切稼働させない
    if (currentScene == GameScenes::Benchmark) {
        if (isKioskLoopMode_ || isDemoPlaying_ || isDemoInGame_) {
            StopAllDemo(false);
        }
        idleTimer_ = 0.0f;
        previousScene_ = currentScene;
        return;
    }

    bool sceneChanged = (currentScene != previousScene_);

    // 2. シーン遷移（Enter）時の初期化処理
    if (sceneChanged) {
        demoHudObj_.reset();
        demoHudText_ = nullptr;

        if (currentScene == GameScenes::InGame || currentScene == GameScenes::ParticleShowcase) {
            // Title から本編 InGame / ParticleShowcase に突入した瞬間
            inGameTimer_ = 0.0f;
            combatTimer_ = 0.0f;
            hasTriggeredReturn_ = false;
            isDemoPlaying_ = false; // タイトル用デモフラグは終了

            // ゲームシーンへの入力リーク防止：仮想マウスを即座にサニタイズ（手動マウス復帰）
            if (auto input = engine_->GetInputManager()) {
                if (auto mouse = input->GetMouse()) {
                    mouse->SetVirtualPosition({0.0f, 0.0f}, false);
                }
            }
        } else if (currentScene == GameScenes::Title) {
            // InGame から Title に帰還した瞬間
            isDemoInGame_ = false;
            hasTriggeredReturn_ = false;
            demoTimeline_ = 0.0f;
            idleTimer_ = 0.0f;
            hasSubmitted_ = false;
            hasTriggeredDemoPulse_ = false;

            if (auto input = engine_->GetInputManager()) {
                if (auto mouse = input->GetMouse()) {
                    mouse->SetVirtualPosition({0.0f, 0.0f}, false);
                }
            }

            // キオスク・デモモード中はタイトル帰還時に自動でタイトルデモを再起動（永続ループ保証）
            if (isKioskLoopMode_) {
                StartTitleDemo();
            }
        } else if (currentScene == GameScenes::Result) {
            // Result シーン突入時
            resultTimer_ = 0.0f;
            hasTriggeredReturn_ = false;
        }
        previousScene_ = currentScene;
    }

    // 3. 現在のシーンに応じた個別処理
    using SceneUpdateHandler = void (AttractDemoManager::*)(float);
    static const std::unordered_map<std::string, SceneUpdateHandler> kSceneUpdateHandlers = {
        {std::string(GameScenes::Title), &AttractDemoManager::UpdateTitleScene},
        {std::string(GameScenes::InGame), &AttractDemoManager::UpdateInGameScene},
        {std::string(GameScenes::ParticleShowcase), &AttractDemoManager::UpdateInGameScene},
        {std::string(GameScenes::Result), &AttractDemoManager::UpdateResultScene},
    };

    if (auto it = kSceneUpdateHandlers.find(currentScene); it != kSceneUpdateHandlers.end()) {
        (this->*(it->second))(deltaTime);
    } else {
        // その他のシーン（OptionsやHowToPlay等）では無操作タイマーをリセット
        idleTimer_ = 0.0f;
    }

    // 4. デモ案内HUD（AUTO DEMO / DEMO LOOP）の動的描画・点滅更新
    UpdateDemoHud(deltaTime);
}

void AttractDemoManager::UpdateF8Input(float deltaTime) {
    if (!config_.enableDevHotkeys) {
        return;
    }
    if (f8CooldownTimer_ > 0.0f) {
        f8CooldownTimer_ -= deltaTime;
    }

    auto inputManager = engine_->GetInputManager();
    if (!inputManager) {
        return;
    }

    // InputManager によるF8キー押下の検知
    bool isF8Down = inputManager->IsKeyPressed(VK_F8) || inputManager->IsKeyDown(VK_F8);

    // F5キーでパーティクル実演デモ（ParticleShowcase）を即時テスト開始
    bool isF5Down = inputManager->IsKeyPressed(VK_F5) || inputManager->IsKeyDown(VK_F5);
    bool f5Triggered = isF5Down && !wasF5Down_;
    wasF5Down_ = isF5Down;

    if (f5Triggered) {
        demoMode_ = DemoMode::ParticleShowcase;
        isKioskLoopMode_ = true;
        isKioskModeActive_ = true;
        isAttractModeActive_ = true;
        inGameTimer_ = 0.0f;
        auto sm = engine_->GetSceneManager();
        if (sm) {
            if (sm->GetCurrent() == GameScenes::Title) {
                StartTitleDemo();
            } else if (sm->GetCurrent() == GameScenes::InGame) {
                hasTriggeredReturn_ = false;
            } else {
                sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::Fade, kTitleFadeTransitionDuration);
            }
        }
    }

    // F6キーで自機を強制撃破（ゲームオーバー演出デバッグ・実演確認用）
    bool isF6Down = inputManager->IsKeyPressed(VK_F6) || inputManager->IsKeyDown(VK_F6);
    bool f6Triggered = isF6Down && !wasF6Down_;
    wasF6Down_ = isF6Down;

    if (f6Triggered) {
        auto sm = engine_->GetSceneManager();
        if (sm && sm->GetCurrent() == GameScenes::InGame) {
            if (auto baseScene = dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene())) {
                if (auto player = baseScene->FindGameObject("Player")) {
                    if (auto health = player->GetComponent<PlayerHealthComponent>()) {
                        health->TakeDamage(kInstantKillDamage);
                    }
                }
            }
        }
    }

    // F7キーでデモモードを循環切り替え
    bool isF7Down = inputManager->IsKeyPressed(VK_F7) || inputManager->IsKeyDown(VK_F7);
    bool f7Triggered = isF7Down && !wasF7Down_;
    wasF7Down_ = isF7Down;

    if (f7Triggered) {
        CycleNextDemoMode();
        auto sm = engine_->GetSceneManager();
        if (isKioskLoopMode_ && sm && sm->GetCurrent() == GameScenes::Title) {
            // モード切り替え時にデモタイムラインを即座に再起動
            StartTitleDemo();
        }
    }

    // 物理的なキー押下エッジ判定（前フレームOFF → 今フレームON）
    bool f8Triggered = isF8Down && !wasF8Down_;
    wasF8Down_ = isF8Down;

    // クールダウン中、または押された瞬間でなければ無視（多重発火を完全に防止）
    if (!f8Triggered || f8CooldownTimer_ > 0.0f) {
        return;
    }

    // 多重発火ガード開始（300ms）
    f8CooldownTimer_ = f8CooldownDuration_;

    // すでにデモ中（放置デモ・出撃中・InGame中含む）またはキオスクループ中の場合は【完全停止】
    if (isKioskLoopMode_ || isDemoPlaying_ || isDemoInGame_) {
        StopAllDemo(true);
    } else {
        // 通常待機中の場合は【キオスク固定デモ開始】
        isKioskLoopMode_ = true;
        auto sm = engine_->GetSceneManager();
        if (sm && sm->GetCurrent() == GameScenes::Title) {
            StartTitleDemo();
        } else if (sm) {
            sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::Fade, kTitleFadeTransitionDuration);
        }
    }
}

void AttractDemoManager::UpdateTitleScene(float deltaTime) {
    auto inputManager = engine_->GetInputManager();
    if (!inputManager) {
        return;
    }

    // キオスクループ中かつデモ未開始なら即始動
    if (isKioskLoopMode_ && !isDemoPlaying_) {
        StartTitleDemo();
    }

    auto sm = engine_->GetSceneManager();
    auto currentScenePtr = sm ? dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene()) : nullptr;

    // 出撃演出中かどうかをチェック
    TitleSceneDirectorComponent* dirComp = nullptr;
    if (currentScenePtr) {
        if (auto menuMgr = currentScenePtr->FindGameObject("MenuManager")) {
            dirComp = menuMgr->GetComponent<TitleSceneDirectorComponent>();
        }
        if (!dirComp) {
            for (auto& obj : currentScenePtr->GetGameObjectsSnapshot()) {
                if (obj && (dirComp = obj->GetComponent<TitleSceneDirectorComponent>())) {
                    break;
                }
            }
        }
    }

    if (dirComp && dirComp->IsLaunching()) {
        // 出撃シーケンス実行中は演出を見守るためタイムライン更新を待機
        return;
    }

    // デモ再生中の場合
    if (isDemoPlaying_) {
        // キオスク固定モードでない場合は手動入力で即座にデモ解除（Wake-up on any input）
        if (!isKioskLoopMode_) {
            if (inputManager->HasAnyInput()) {
                StopTitleDemo();
                return;
            }
        }

        demoTimeline_ += deltaTime;

        Irufemi::Vector2 targetCursorPos = posSweepStart_;

        // === 【モード分岐 1, 3, 4】画面遷移ショーケース / ゲームオーバー実演 / クリア実演 ===
        if (demoMode_ == DemoMode::TransitionShowcase || demoMode_ == DemoMode::GameOverShowcase ||
            demoMode_ == DemoMode::ClearShowcase) {
            targetCursorPos = posStart_;

            float launchDelay =
                (demoMode_ == DemoMode::TransitionShowcase) ? kTransitionShowcaseLaunchDelay : kShowcaseLaunchDelay;
            if (demoTimeline_ >= launchDelay) {
                TriggerDemoGameLaunch(currentScenePtr, dirComp);
            }
        }
        // === 【モード分岐 5】パーティクル完全実演（ParticleShowcase）：流体星雲撹拌・重力パルス・STARTホバー出撃 ===
        else if (demoMode_ == DemoMode::ParticleShowcase) {
            // 区間1 (0.00s〜1.40s): 画面下部から右ガレキ密集エリアへ加速侵入（星雲引き波トレイル）
            if (demoTimeline_ < kSweepRightEndTime) {
                float t = SmoothStep(demoTimeline_ / kSweepSegmentDuration);
                targetCursorPos.x = std::lerp(posSweepStart_.x, posSweepRight_.x, t);
                targetCursorPos.y = std::lerp(posSweepStart_.y, posSweepRight_.y, t);
            }
            // 区間2 (1.40s〜2.80s): 右ガレキから自機頭上を経由し、左ガレキへS字クロス通過
            else if (demoTimeline_ < kSweepCrossEndTime) {
                float t = (demoTimeline_ - kSweepRightEndTime) / kSweepSegmentDuration;
                targetCursorPos = EvaluateQuadraticBezier(posSweepRight_, posSweepCenter_, posSweepLeft_, t);

                // 自機頭上クロス（t ≒ 0.45
                // 付近）で全ガレキ一斉共鳴衝撃波を発火（星雲の引き波はカーソル軌跡で優美に表現）
                if (t >= kDemoPulseTriggerRatio && !hasTriggeredDemoPulse_) {
                    hasTriggeredDemoPulse_ = true;
                    if (dirComp) {
                        dirComp->TriggerGravitationalShockwave(1.0f);
                    }
                }
            }
            // 区間3 (2.80s〜4.00s): 左ガレキから「GAME START」へ滑らかに吸い寄せ合流
            else if (demoTimeline_ < kParticleSweepToStartEndTime) {
                float t = SmoothStep((demoTimeline_ - kSweepCrossEndTime) / kParticleSweepToStartDuration);
                targetCursorPos.x = std::lerp(posSweepLeft_.x, posStart_.x, t);
                targetCursorPos.y = std::lerp(posSweepLeft_.y, posStart_.y, t);
            }
            // 区間4 (4.00s〜4.70s): STARTボタン上でピタッと静止ホバー（拡大・発光演出）
            else if (demoTimeline_ < kParticleStartHoverEndTime) {
                targetCursorPos = posStart_;
            }
            // 区間5 (4.70s〜): GAME START 決定および出撃演出（Afterglow・小惑星Voxel破砕）を開始
            else {
                targetCursorPos = posStart_;
                TriggerDemoGameLaunch(currentScenePtr, dirComp);
            }
        }
        // === 【モード分岐 2】通常アトラクトデモ（StandardAttract） ===
        else {
            // 【Phase 1】 0.00s 〜 4.20s : S字重力スラローム＆星雲歪み・パルス実演
            if (demoTimeline_ < kSweepRightEndTime) {
                // 区間1 (0.00s〜1.40s): 画面下部から右ガレキ密集エリアへ鋭く加速侵入（星雲引き波が大きく伸びる）
                float t = SmoothStep(demoTimeline_ / kSweepSegmentDuration);
                targetCursorPos.x = std::lerp(posSweepStart_.x, posSweepRight_.x, t);
                targetCursorPos.y = std::lerp(posSweepStart_.y, posSweepRight_.y, t);
            } else if (demoTimeline_ < kSweepCrossEndTime) {
                // 区間2 (1.40s〜2.80s): 右ガレキから自機頭上を経由し、左ガレキへS字クロス通過
                float t = (demoTimeline_ - kSweepRightEndTime) / kSweepSegmentDuration;
                targetCursorPos = EvaluateQuadraticBezier(posSweepRight_, posSweepCenter_, posSweepLeft_, t);

                // 自機頭上クロス（t ≒ 0.5
                // 付近）で全ガレキ一斉共鳴衝撃波を発火（星雲の引き波はカーソル軌跡で優美に表現）
                if (t >= kDemoPulseTriggerRatio && !hasTriggeredDemoPulse_) {
                    hasTriggeredDemoPulse_ = true;
                    if (dirComp) {
                        dirComp->TriggerGravitationalShockwave(1.0f);
                    }
                }
            } else if (demoTimeline_ < kAttractSweepToHowToEndTime) {
                // 区間3 (2.80s〜4.20s): 左ガレキからメニュー「HOW TO PLAY」へ滑らかに吸い寄せ合流
                float t = SmoothStep((demoTimeline_ - kSweepCrossEndTime) / kSweepSegmentDuration);
                targetCursorPos.x = std::lerp(posSweepLeft_.x, posHowToPlay_.x, t);
                targetCursorPos.y = std::lerp(posSweepLeft_.y, posHowToPlay_.y, t);
            }
            // 【Phase 2-1】 4.20s 〜 5.60s : 「HOW TO PLAY」上でピタッと静止ホバー（拡大演出をじっくり魅せる）
            else if (demoTimeline_ < kAttractHowToHoverEndTime) {
                targetCursorPos = posHowToPlay_;
            }
            // 【Phase 2-2】 5.60s 〜 7.00s : 「OPTIONS」へ移動し、ピタッと静止ホバー（UI行き来の心地よさ）
            else if (demoTimeline_ < kAttractOptionsHoverEndTime) {
                float t = SmoothStep(std::clamp(
                    (demoTimeline_ - kAttractHowToHoverEndTime) / kAttractMoveToOptionsDuration, 0.0f, 1.0f));
                targetCursorPos.x = std::lerp(posHowToPlay_.x, posOptions_.x, t);
                targetCursorPos.y = std::lerp(posHowToPlay_.y, posOptions_.y, t);
                // 6.10s 〜 7.00s の間は posOptions_ 上で完全静止
            }
            // 【Phase 2-3】 7.00s 〜 8.00s : 本命「GAME START」へスッと吸い寄せ
            else if (demoTimeline_ < kAttractStartApproachEndTime) {
                float t = SmoothStep(std::clamp(
                    (demoTimeline_ - kAttractOptionsHoverEndTime) / kAttractMoveToStartDuration, 0.0f, 1.0f));
                targetCursorPos.x = std::lerp(posOptions_.x, posStart_.x, t);
                targetCursorPos.y = std::lerp(posOptions_.y, posStart_.y, t);
            }
            // 【Phase 2-4】 8.00s 〜 8.60s : STARTボタン上で一瞬のタメ（呼吸・出撃への期待感）
            else if (demoTimeline_ < kAttractStartHoverEndTime) {
                targetCursorPos = posStart_;
            }
            // 【Phase 3】 8.60s 〜 : GAME START クリック決定 ＆ 出撃演出発火
            else {
                targetCursorPos = posStart_;
                TriggerDemoGameLaunch(currentScenePtr, dirComp);
            }
        }

        // 仮想カーソル座標を反映（出撃決定後は上書きを終了してサニタイズ）
        if (!hasSubmitted_) {
            inputManager->SetVirtualCursorPosition(targetCursorPos);
            if (auto mouse = inputManager->GetMouse()) {
                mouse->SetVirtualPosition(targetCursorPos, true);
            }
        } else {
            if (auto mouse = inputManager->GetMouse()) {
                mouse->SetVirtualPosition({0.0f, 0.0f}, false);
            }
        }
    }
    // 通常待機中の場合（無操作アイドル監視）
    else {
        if (inputManager->HasAnyInput()) {
            idleTimer_ = 0.0f;
        } else {
            idleTimer_ += deltaTime;
            // 審査・通常プレイ環境では自動デモ遷移を行わず、プレイヤーの自由な操作待ちを維持
        }
    }
}

void AttractDemoManager::UpdateInGameScene(float deltaTime) {
    if (hasTriggeredReturn_) {
        return;
    }

    // デモによる出撃中（またはF8キオスクループ中）でなければ通常プレイなので何もしない
    if (!isDemoInGame_ && !isKioskLoopMode_) {
        return;
    }

    auto sm = engine_->GetSceneManager();
    if (!sm) {
        return;
    }

    // フェードイン（ロード・暗転明け）が完了するまではタイマー進行・スキップを待機
    // （フェードイン中に TransitionTo を呼ぶと SceneManager の二重遷移ガードに弾かれて戻れなくなるのを防止）
    if (sm->IsLoading() || sm->IsTransitioning()) {
        return;
    }

    inGameTimer_ += deltaTime;

    auto inputManager = engine_->GetInputManager();

    // スキップ判定（画面表示後 0.30秒以降）
    // ※ F8キオスク固定展示中は操作遮断のため手動スキップしない
    // ※ 通常放置デモから遷移した場合のみ、プレイヤーが操作した瞬間に即座にタイトルへ戻す
    bool userSkip = false;
    if (!isKioskLoopMode_ && inputManager && inGameTimer_ > kInGameSkipEnableDelay) {
        if (inputManager->HasAnyInput()) {
            userSkip = true;
        }
    }

    if (userSkip) {
        // 手動スキップされた場合はデモを完全解除して通常タイトルに戻す
        StopAllDemo(true);
        return;
    }

    // パーティクル完全実演モードの場合：
    // 専用テストステージ（ParticleShowcase）上の ParticleShowcaseDirectorComponent が
    // ガレキ引き寄せ・敵ロックオン・直撃3D Voxel破砕・敵弾シールド防御・クライマックス演出の全シーケンスを完全統括。
    if (demoMode_ == DemoMode::ParticleShowcase) {
        return;
    }

    // クリア演出実演モードの場合：スタート演出（Warp-In &
    // FCS起動）をフル再生し、通常戦闘・対峙を5.0秒見せた後にボスを撃破
    if (demoMode_ == DemoMode::ClearShowcase) {
        auto currentScene = dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene());
        bool isIntroActive = false;
        if (currentScene) {
            // スタート演出（StageIntroDirectorComponent）の状態を確認
            StageIntroDirectorComponent* introComp = nullptr;
            if (auto mgrObj = currentScene->FindGameObject("GameManager")) {
                introComp = mgrObj->GetComponent<StageIntroDirectorComponent>();
            }
            if (!introComp) {
                if (auto introObj = currentScene->FindGameObject("StageIntroDirector")) {
                    introComp = introObj->GetComponent<StageIntroDirectorComponent>();
                }
            }
            if (!introComp) {
                for (const auto& obj : currentScene->GetGameObjectsSnapshot()) {
                    if (obj && (introComp = obj->GetComponent<StageIntroDirectorComponent>())) {
                        break;
                    }
                }
            }

            if (introComp) {
                isIntroActive = introComp->IsActive();
            } else {
                // イントロコンポーネントが存在しない場合は画面表示3秒以降を戦闘とみなす
                isIntroActive = (inGameTimer_ > kFallbackIntroCompleteDelay);
            }
        }

        // スタート演出が完了して通常戦闘に入ったら対峙タイマーを進める
        if (isIntroActive) {
            combatTimer_ += deltaTime;
        }

        if (combatTimer_ >= bossCombatShowcaseDuration_ && !hasTriggeredReturn_) {
            if (currentScene) {
                BossComponent* bossComp = nullptr;
                if (auto bossObj = currentScene->FindGameObject("Boss")) {
                    bossComp = bossObj->GetComponent<BossComponent>();
                }
                if (!bossComp) {
                    for (const auto& obj : currentScene->GetGameObjectsSnapshot()) {
                        if (obj && (bossComp = obj->GetComponent<BossComponent>())) {
                            break;
                        }
                    }
                }
                if (bossComp && bossComp->GetHp() > 0.0f) {
                    hasTriggeredReturn_ = true;
                    bossComp->ApplyCoreDamage(kBossInstantKillDamage);
                }
            }
        }
        return; // ボス撃破シーケンス完了後にResultManager側でResultへ移行するため、通常の時間切れ帰還はスキップ
    }

    // ゲームオーバー演出実演モードの場合：イントロ閃光をスキップし、通常飛行を1.50秒見せた後に自機を撃破
    if (demoMode_ == DemoMode::GameOverShowcase) {
        auto currentScene = dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene());
        if (currentScene) {
            // ワープイントロ演出（2.8秒）をスキップし、自機とカメラを即座に通常戦闘姿勢にスタンバイ
            if (auto introObj = currentScene->FindGameObject("StageIntroDirector")) {
                if (auto intro = introObj->GetComponent<StageIntroDirectorComponent>()) {
                    intro->SkipIntroSequence();
                }
            }
        }

        if (inGameTimer_ >= kGameOverShowcaseKillDelay && !hasTriggeredReturn_) {
            if (currentScene) {
                if (auto player = currentScene->FindGameObject("Player")) {
                    if (auto health = player->GetComponent<PlayerHealthComponent>()) {
                        if (!health->IsDead()) {
                            health->TakeDamage(kInstantKillDamage);
                        }
                    }
                }
            }
        }
        return; // 自機の死亡シーケンス完了後にResultManager側でResultへ移行するため、通常の時間切れ帰還はスキップ
    }

    // タイムアウト判定（画面が明るくなってから実機映像を魅せて自動フェード帰還）
    if (inGameTimer_ >= inGameDuration_) {
        hasTriggeredReturn_ = true;
        isDemoInGame_ = false;

        // 空間歪曲・重力跳躍音を発声
        SoundHelper::Play(GameSE::GravityWarp);

        // 単なる黒フェードから、事象の地平線への空間吸い込み・重力色収差遷移へ昇華
        sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::GravitySingularity,
                         kInGameReturnTransitionDuration, EaseType::EaseInCubic, kGravityTransitionColor);
    }
}

void AttractDemoManager::UpdateResultScene(float deltaTime) {
    if (hasTriggeredReturn_) {
        return;
    }

    // デモによる出撃中（またはF8キオスクループ中）でなければ通常プレイなので何もしない
    if (!isDemoInGame_ && !isKioskLoopMode_) {
        return;
    }

    auto sm = engine_->GetSceneManager();
    if (!sm) {
        return;
    }

    if (sm->IsLoading() || sm->IsTransitioning()) {
        return;
    }

    resultTimer_ += deltaTime;

    // リザルト文字および暗幕をじっくり視認させた後に自動ループ遷移
    // （GameOverShowcase: 1.80秒後 / ClearShowcase: ランクスタンプ確認のため 4.00秒後）
    float waitDuration =
        (demoMode_ == DemoMode::ClearShowcase) ? kResultClearWaitDuration : kResultGameOverWaitDuration;
    if (demoMode_ == DemoMode::ParticleShowcase) {
        waitDuration = AttractDemoManager::IsParticleShowcaseTargetClear() ? kResultClearWaitDuration
                                                                           : kResultParticleGameOverWaitDuration;
    }

    if (resultTimer_ >= waitDuration) {
        hasTriggeredReturn_ = true;

        // BGMの滑らかなフェードアウト (0.75秒で対数減衰)
        if (auto am = engine_->GetAudioManager()) {
            am->FadeCategoryVolume(AudioCategory::BGM, 0.0f, kResultBgmFadeDuration);
        }

        if (demoMode_ == DemoMode::ParticleShowcase) {
            // パーティクル実演モード：次回周回用にクリア実演とゲームオーバー実演を交互に切り替え
            AttractDemoManager::ToggleParticleShowcaseTarget();
            // タイトルへ滑らかに帰還し、タイトル演出〜出撃演出から再スタート（完全アトラクトループ）
            sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::RadialBlur, kResultTransitionDuration,
                             EaseType::EaseInCubic, kResultTransitionColor);
        } else if (demoMode_ == DemoMode::GameOverShowcase || demoMode_ == DemoMode::ClearShowcase) {
            // 単体ショーケースデモ中は Title を経由せず InGame へ再遷移する
            sm->TransitionTo(GameScenes::InGame, Irufemi::SceneTransition::Type::RadialBlur, kResultTransitionDuration,
                             EaseType::EaseInCubic, kResultTransitionColor);
        } else {
            // 通常アトラクトデモなら Title へ帰還
            sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::RadialBlur, kResultTransitionDuration,
                             EaseType::EaseInCubic, kResultTransitionColor);
        }
    }
}

void AttractDemoManager::StartTitleDemo() {
    isDemoPlaying_ = true;
    demoTimeline_ = 0.0f;
    hasSubmitted_ = false;
    hasTriggeredDemoPulse_ = false;
    isAttractModeActive_ = true;

    // 各ボタン・スイープ基準点の最新スクリーン座標を取得・キャッシュ
    posSweepStart_ = ResolveUIPos(engine_, kInitialSweepStartRatio);
    posSweepCenter_ = ResolveUIPos(engine_, kDefaultSweepCenterRatio);
    posSweepLeft_ = ResolveUIPos(engine_, kDefaultSweepLeftRatio);
    posStart_ = GetButtonCenter("Btn_Start", ResolveUIPos(engine_, kDefaultStartButtonRatio));
    posHowToPlay_ = GetButtonCenter("Btn_HowToPlay", ResolveUIPos(engine_, kDefaultHowToPlayButtonRatio));
    posOptions_ = GetButtonCenter("Btn_Options", ResolveUIPos(engine_, kDefaultOptionsButtonRatio));

    // 画面手前にいるガレキの最新スクリーン座標を取得し、必中かすめポイントとして動的設定
    posSweepRight_ = ResolveUIPos(engine_, kDefaultSweepRightRatio);
    if (auto sm = engine_->GetSceneManager()) {
        if (auto currentScene = dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene())) {
            TitleSceneDirectorComponent* dirComp = nullptr;
            if (auto menuMgr = currentScene->FindGameObject("MenuManager")) {
                dirComp = menuMgr->GetComponent<TitleSceneDirectorComponent>();
            }
            if (!dirComp) {
                for (auto& obj : currentScene->GetGameObjectsSnapshot()) {
                    if (obj && (dirComp = obj->GetComponent<TitleSceneDirectorComponent>())) {
                        break;
                    }
                }
            }
            if (dirComp) {
                Irufemi::Vector2 debrisPos;
                if (dirComp->GetClosestFrontDebrisScreenPos(debrisPos)) {
                    // ガレキの至近距離（反発半径の内側約40px）を確実に通過
                    posSweepRight_ = {debrisPos.x + kDebrisSweepOffsetX, debrisPos.y};
                }
            }
        }
    }

    // 初期仮想カーソル位置を設定
    if (auto input = engine_->GetInputManager()) {
        input->SetVirtualCursorPosition(posSweepStart_);
        if (auto mouse = input->GetMouse()) {
            mouse->SetVirtualPosition(posSweepStart_, true);
        }
    }
}

void AttractDemoManager::StopTitleDemo() {
    isDemoPlaying_ = false;
    idleTimer_ = 0.0f;
    demoTimeline_ = 0.0f;
    hasSubmitted_ = false;
    hasTriggeredDemoPulse_ = false;
    isAttractModeActive_ = (isKioskLoopMode_ || isDemoInGame_);
    if (auto hudObj = demoHudObj_.lock(); hudObj && !isAttractModeActive_) {
        hudObj->SetActive(false);
    }

    // 仮想マウスの上書きを解除して手動マウスへ復帰
    if (engine_) {
        if (auto input = engine_->GetInputManager()) {
            if (auto mouse = input->GetMouse()) {
                mouse->SetVirtualPosition({0.0f, 0.0f}, false);
            }
        }
    }
}

void AttractDemoManager::StopAllDemo(bool returnToTitle) {
    isKioskLoopMode_ = false;
    isDemoPlaying_ = false;
    isDemoInGame_ = false;
    hasSubmitted_ = false;
    hasTriggeredDemoPulse_ = false;
    idleTimer_ = 0.0f;
    demoTimeline_ = 0.0f;
    inGameTimer_ = 0.0f;
    isKioskModeActive_ = false;
    isAttractModeActive_ = false;
    if (auto hudObj = demoHudObj_.lock()) {
        hudObj->SetActive(false);
    }

    // 仮想マウス解除
    if (engine_) {
        if (auto input = engine_->GetInputManager()) {
            if (auto mouse = input->GetMouse()) {
                mouse->SetVirtualPosition({0.0f, 0.0f}, false);
            }
        }
    }

    if (!returnToTitle || !engine_) {
        return;
    }

    auto sm = engine_->GetSceneManager();
    if (!sm) {
        return;
    }

    const std::string& currentScene = sm->GetCurrent();
    if (currentScene != GameScenes::Title) {
        hasTriggeredReturn_ = true;
        // 即時スキップ時も空間収束でテンポよく（0.35秒）Titleへ帰還
        sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::GravitySingularity,
                         kSkipReturnTransitionDuration, EaseType::EaseInQuad, kGravityTransitionColor);
    } else {
        // タイトル画面で出撃中にデモ停止された場合、タイトルを再初期化して通常待機に戻す
        auto currentScenePtr = dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene());
        if (currentScenePtr) {
            TitleSceneDirectorComponent* dirComp = nullptr;
            if (auto menuMgr = currentScenePtr->FindGameObject("MenuManager")) {
                dirComp = menuMgr->GetComponent<TitleSceneDirectorComponent>();
            }
            if (dirComp && dirComp->IsLaunching()) {
                sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::Fade, kLaunchCancelFadeDuration);
            }
        }
    }
}

Irufemi::Vector2 AttractDemoManager::GetButtonCenter(const std::string& btnName,
                                                     const Irufemi::Vector2& fallbackPos) const {
    if (!engine_) {
        return fallbackPos;
    }
    if (auto sm = engine_->GetSceneManager()) {
        if (auto scene = dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene())) {
            if (auto btnObj = scene->FindGameObject(btnName)) {
                if (auto t = btnObj->GetComponent<Irufemi::TransformComponent>()) {
                    const auto& pos = t->GetPosition();
                    return {pos.x, pos.y};
                }
            }
        }
    }
    return fallbackPos;
}

void AttractDemoManager::UpdateDemoHud(float deltaTime) {
    if (!engine_) {
        return;
    }
    auto sm = engine_->GetSceneManager();
    if (!sm) {
        return;
    }
    auto baseScene = dynamic_cast<Irufemi::BaseScene*>(sm->GetCurrentScene());
    if (!baseScene) {
        return;
    }

    bool isDemoActive = isAttractModeActive_;

    if (!isDemoActive) {
        if (auto hudObj = demoHudObj_.lock()) {
            hudObj->SetActive(false);
        }
        demoHudBlinkTimer_ = 0.0f;
        return;
    }

    // UI論理解像度を動的取得
    const Irufemi::Vector2 uiRes = engine_->GetUIResolution();

    // シーン遷移や未初期化・破棄時に現在のシーンへHUDを生成・バインド
    auto hudObj = demoHudObj_.lock();
    if (!hudObj || hudObj->IsDestroyed() || hudObj->GetScene() != baseScene) {
        demoHudText_ = nullptr;
        if (auto existing = baseScene->FindGameObject("DemoAttractHUD")) {
            hudObj = existing;
            demoHudObj_ = existing;
            demoHudText_ = existing->GetComponent<Irufemi::TextRendererComponent>();
        } else {
            auto newHudObj = std::make_shared<Irufemi::GameObject>("DemoAttractHUD");
            baseScene->AddGameObject(newHudObj);
            newHudObj->SetIsSerializable(false); // シーン保存汚染を防止
            newHudObj->SetHideInHierarchy(true);

            auto textComp = newHudObj->AddComponent<Irufemi::TextRendererComponent>();
            if (textComp) {
                textComp->SetFontId("NotoSansJP-Bold");
                textComp->SetText(L"AUTO DEMO   |   PRESS ANY KEY");
                textComp->SetAlignment(TextAlignment::Center);
                textComp->SetBaseScale(kDemoHudFontScale);
                textComp->SetLayer(Irufemi::UILayer::SystemOverlay);
                textComp->SetSortingOrder(kDemoHudSortingOrder);
                textComp->SetColor(kDemoHudInitialColor);
                demoHudText_ = textComp.get();
            }
            newHudObj->Initialize();
            hudObj = newHudObj;
            demoHudObj_ = newHudObj;
        }
    }

    if (!hudObj || !demoHudText_) {
        return;
    }

    // スコアHUDとの重なりを防止し、画面上部中央に配置
    if (auto t = hudObj->GetTransform()) {
        t->SetPosition({uiRes.x * 0.5f, kDemoHudTopMarginY, 0.0f});
    }

    // 最前面システムオーバーレイ層の描画プライオリティを確実に保証
    demoHudText_->SetAlignment(TextAlignment::Center);
    demoHudText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    demoHudText_->SetSortingOrder(kDemoHudSortingOrder);

    hudObj->SetActive(true);
    demoHudBlinkTimer_ += deltaTime * kDemoHudBlinkSpeed;

    // サイン波による優雅なアルファ脈動（0.30〜0.85）
    float pulse = std::sin(demoHudBlinkTimer_) * 0.5f + 0.5f;
    float blinkAlpha = kDemoHudMinAlpha + pulse * kDemoHudAlphaRange;

    // F8ループ展示中なら誰でも直感的にわかる専用文言（黄金色）に切り替え
    if (isKioskLoopMode_) {
        static constexpr std::array<std::wstring_view, 5> kKioskModeLabels = {
            L"DEMO: CLEAR SHOWCASE   |   F7: MODE   |   F8: EXIT",
            L"DEMO: GAME OVER SHOWCASE   |   F6: KILL   |   F7: MODE   |   F8: EXIT",
            L"DEMO: TRANSITION SHOWCASE   |   F7: MODE   |   F8: EXIT",
            L"DEMO: STANDARD ATTRACT   |   F7: MODE   |   F8: EXIT",
            L"DEMO: PARTICLE SHOWCASE (ETHEREAL VOXEL & FLUID FX)   |   F5: TEST   |   F7: MODE   |   F8: EXIT",
        };
        const size_t modeIdx = static_cast<size_t>(demoMode_);
        const std::wstring targetText(modeIdx < kKioskModeLabels.size() ? kKioskModeLabels[modeIdx]
                                                                        : kKioskModeLabels[0]);
        if (demoHudText_->GetText() != targetText) {
            demoHudText_->SetText(targetText);
        }
        demoHudText_->SetColor({kDemoHudGoldR, kDemoHudGoldG, kDemoHudGoldB, blinkAlpha}); // 黄金色
    } else {
        if (demoHudText_->GetText() != L"AUTO DEMO   |   PRESS ANY KEY") {
            demoHudText_->SetText(L"AUTO DEMO   |   PRESS ANY KEY");
        }
        demoHudText_->SetColor({kDemoHudCyanR, kDemoHudCyanG, kDemoHudCyanB, blinkAlpha}); // サイバーシアン
    }
}

void AttractDemoManager::CleanupDemoHud() {
    if (auto hudObj = demoHudObj_.lock()) {
        hudObj->Destroy();
    }
    demoHudObj_.reset();
    demoHudText_ = nullptr;
}

void AttractDemoManager::TriggerDemoGameLaunch(Irufemi::BaseScene* currentScene, TitleSceneDirectorComponent* dirComp) {
    if (hasSubmitted_) {
        return;
    }
    hasSubmitted_ = true;
    UISound::PlayDecide();

    if (currentScene) {
        if (auto menuMgr = currentScene->FindGameObject("MenuManager")) {
            if (auto menuCtrl = menuMgr->GetComponent<TitleMenuControllerComponent>()) {
                menuCtrl->TriggerScreenFlash();
                menuCtrl->StartDismissAnimation();
                menuCtrl->SetLaunching(true);
            }
            if (dirComp) {
                isDemoInGame_ = true;
                std::string targetScene = (demoMode_ == DemoMode::ParticleShowcase)
                                              ? std::string(GameScenes::ParticleShowcase)
                                              : std::string(GameScenes::InGame);
                dirComp->SetNextSceneName(targetScene);
                dirComp->StartLaunchSequence();
            }
        }
    }
}
