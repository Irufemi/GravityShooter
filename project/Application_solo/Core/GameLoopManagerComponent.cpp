#include "Core/GameApplication.h"
#include "Core/GameLoopManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Renderer/Font/FontManager.h"
#include "Framework/Scene/BaseScene.h"
#include "Engine/Irufemi.h"
#include "Scenes/Result/ResultScene.h"

#include "Player/PlayerHealthComponent.h"
#include "Player/PlayerDamageVisualizerComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "Platform/Input/InputManager.h"
#include "Input/GameAction.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include "Core/AttractDemoManager.h"
#include "Combat/ScoreManagerComponent.h"
#include "UI/ScoreHUDComponent.h"
#include "UI/PlayerStatusHUDComponent.h"
#include "UI/SpotlightFocusUIComponent.h"
#include "UI/TutorialHUDComponent.h"
#include "Level/StageIntroDirectorComponent.h"
#include "Core/Utility/Log.h"
#include <iostream>
#include <windows.h>

using namespace Irufemi;

namespace {
// 初回シールド敵遭遇スポットライト演出パラメータ
const Irufemi::Vector4 kShieldHintOverlayColor = {0.02f, 0.04f, 0.08f, 0.56f};
const Irufemi::Vector4 kShieldHintPrimaryRingColor = {1.00f, 0.25f, 0.85f, 1.00f};
const Irufemi::Vector4 kShieldHintSecondaryRingColor = {0.25f, 0.85f, 1.00f, 0.45f};
constexpr float kShieldHintPrimaryRadiusPx = 62.0f;
constexpr float kShieldHintSecondaryRadiusPx = 92.0f;
constexpr float kShieldHintFocusFadeInSec = 0.20f;
constexpr float kShieldHintFocusFadeOutSec = 0.22f;
constexpr float kShieldHintAlertVolume = 0.85f;
constexpr float kShieldHintAlertPitch = 1.1f;
constexpr float kShieldHintDecideVolume = 0.75f;
constexpr float kShieldHintDecidePitch = 1.1f;

// ボス逃げ切り警告・敗北演出パラメータ
const Irufemi::Vector4 kWarning30SecBannerColor = {1.0f, 0.45f, 0.15f, 1.0f};
constexpr float kWarning30SecBannerDurationSec = 3.0f;
const Irufemi::Vector4 kWarning10SecBannerColor = {1.0f, 0.15f, 0.15f, 1.0f};
constexpr float kWarning10SecBannerDurationSec = 2.8f;
const Irufemi::Vector4 kBossEscapedBannerColor = {1.0f, 0.15f, 0.2f, 1.0f};
constexpr float kBossEscapedBannerDurationSec = 2.2f;
constexpr float kBossEscapedBgmFadeSec = 0.40f;

// プレイヤー死亡時BGMフェード時間 (秒)
constexpr float kPlayerDiedBgmFadeSec = 0.20f;
} // namespace

GameLoopManagerComponent::~GameLoopManagerComponent() {
    CleanupResources();
}

void GameLoopManagerComponent::OnDestroy() {
    CleanupResources();
}

void GameLoopManagerComponent::CleanupResources() {
    // シールドヒントによるポーズ中に破棄された場合に備え、タイムスケールを復元
    if (isShieldHintPaused_) {
        if (auto engine = GetEngine()) {
            engine->SetTimeScale(1.0f);
        }
        isShieldHintPaused_ = false;
    }
    // プレイヤー・ボス側へ登録した死亡イベントリスナーとコールバックを解除
    if (auto player = playerObj_.lock()) {
        if (auto health = player->GetComponent<PlayerHealthComponent>()) {
            if (playerDiedListenerId_ != 0) {
                health->RemoveOnPlayerDiedListener(playerDiedListenerId_);
                playerDiedListenerId_ = 0;
            }
            health->SetOnDeathSequenceFinished(nullptr);
        }
        if (auto visualizer = player->GetComponent<PlayerDamageVisualizerComponent>()) {
            visualizer->SetOnDeathSequenceCompleted(nullptr);
        }
    }
    if (auto boss = bossObj_.lock()) {
        if (auto b = boss->GetComponent<BossComponent>()) {
            if (bossDiedListenerId_ != 0) {
                b->RemoveOnBossDiedListener(bossDiedListenerId_);
                bossDiedListenerId_ = 0;
            }
            b->SetOnDeathSequenceFinished(nullptr);
        }
    }
    playerObj_.reset();
    bossObj_.reset();
    playerCartObj_.reset();
    stageIntroDirectorObj_.reset();
}

void GameLoopManagerComponent::Initialize() {
    // ゲーム進行状態・イベントID・各種警告/ヒントフラグを初期状態へリセット
    state_ = State::Playing;
    playerObj_.reset();
    bossObj_.reset();
    playerCartObj_.reset();
    stageIntroDirectorObj_.reset();
    playerDiedListenerId_ = 0;
    bossDiedListenerId_ = 0;
    hasTriggeredShieldHint_ = false;
    isShieldHintPaused_ = false;
    hasShownShieldHintPrompt_ = false;
    shieldHintPauseTimer_ = 0.0f;
    hasWarned30Sec_ = false;
    hasWarned10Sec_ = false;
    isWaitingEscapeResult_ = false;
    escapeResultTimer_ = 0.0f;

    // 事前キャッシュ: ResultScene で使用するテキストのSDF生成をバックグラウンドで事前に行う
    if (auto engine = GetEngine()) {
        if (auto fm = engine->GetFontManager()) {
            fm->PrecacheText("toro_glitch", L"STAGE CLEAR");
            fm->PrecacheText("toro_glitch", L"GAME OVER");
            fm->PrecacheText("toro_glitch", L"Press SPACE to Return");
        }
    }
}

void GameLoopManagerComponent::Start() {
    BindTargets();

    // インゲーム用 HUD ＆ スコアシステムの自動プロビジョニング
    if (gameObject_) {
        if (auto scene = gameObject_->GetScene()) {
            ScoreManagerComponent::GetOrCreate(scene);
            ScoreHUDComponent::GetOrCreate(scene);
            PlayerStatusHUDComponent::GetOrCreate(scene);

            // 戦闘中の初回シールド遭遇演出でフォント生成ヒッチや1フレーム遅延が起きないよう事前プロビジョニング
            SpotlightFocusUIComponent::GetOrCreate(scene);
            if (auto hud = TutorialHUDComponent::GetOrCreate(scene)) {
                hud->SetVisible(false);
            }
        }
    }
}

bool GameLoopManagerComponent::BindTargets() {
    if (!gameObject_ || !gameObject_->GetScene()) {
        return false;
    }

    auto scene = gameObject_->GetScene();

    // プレイヤー参照を取得し、死亡イベントおよび演出完了コールバックを購読
    if (playerObj_.expired() && !targetPlayerName_.empty()) {
        if (auto playerObj = scene->FindGameObject(targetPlayerName_)) {
            playerObj_ = playerObj;
            if (auto playerHealth = playerObj->GetComponent<PlayerHealthComponent>()) {
                playerDiedListenerId_ = playerHealth->AddOnPlayerDiedListener([this]() { OnPlayerDied(); });
            }
            // 演出責任者（SSOT: PlayerDamageVisualizerComponent）のフェーズ完了コールバックを主軸に接続
            if (auto visualizer = playerObj->GetComponent<PlayerDamageVisualizerComponent>()) {
                visualizer->SetOnDeathSequenceCompleted([this]() { OnDeathSequenceFinished(); });
            } else if (auto playerHealth = playerObj->GetComponent<PlayerHealthComponent>()) {
                playerHealth->SetOnDeathSequenceFinished([this]() { OnDeathSequenceFinished(); });
            }
        }
    }

    // ボス参照を取得し、撃破イベントおよび撃破演出完了コールバックを購読
    if (bossObj_.expired() && !targetBossName_.empty()) {
        if (auto bossObj = scene->FindGameObject(targetBossName_)) {
            if (auto boss = bossObj->GetComponent<BossComponent>()) {
                bossObj_ = bossObj;
                bossDiedListenerId_ = boss->AddOnBossDiedListener([this]() { OnBossDied(); });
                boss->SetOnDeathSequenceFinished([this]() { OnDeathSequenceFinished(); });
            }
        }
    }

    // ボス逃げ切り距離監視のためプレイヤーカート参照を取得
    if (playerCartObj_.expired()) {
        if (auto cartObj = scene->FindGameObject("PlayerCart")) {
            playerCartObj_ = cartObj;
        }
    }

    return !playerObj_.expired() && !bossObj_.expired();
}

void GameLoopManagerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Result Time Scale", &timeScaleAtResult_);
    RegisterProperty("Target Player Name", &targetPlayerName_);
    RegisterProperty("Target Boss Name", &targetBossName_);
    RegisterProperty("Warning 30s Distance", &warning30SecDist_);
    RegisterProperty("Warning 10s Distance", &warning10SecDist_);
    RegisterProperty("Boss Escape Distance", &bossEscapeDist_);
}

void GameLoopManagerComponent::TryTriggerFirstShieldEncounter(
    const std::shared_ptr<Irufemi::GameObject>& enemyObj,
    const std::vector<std::shared_ptr<Irufemi::GameObject>>& shieldObjs) {
    // 既出・非プレイ中・デモ再生中・チュートリアルシーンでは発火させない
    if (hasTriggeredShieldHint_ || shieldObjs.empty() || state_ != State::Playing ||
        AttractDemoManager::IsAttractModeActive()) {
        return;
    }
    auto engine = GetEngine();
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!engine || !scene) {
        return;
    }
    // チュートリアルシーンでは発火しない
    if (auto sm = engine->GetSceneManager()) {
        if (sm->GetCurrent() == GameScenes::Tutorial) {
            return;
        }
    }

    // ポーズ状態へ移行し、ゲームの進行時間を停止
    hasTriggeredShieldHint_ = true;
    isShieldHintPaused_ = true;
    hasShownShieldHintPrompt_ = false;
    shieldHintPauseTimer_ = 0.0f;

    engine->SetTimeScale(0.0f);

    // Multi-Spot SDF 階層ハイライト:
    // Primary（各シールド）を鮮明なマゼンタ脈動リングで個別強調、Secondary（敵本体）を控えめシアン枠で文脈表示
    if (auto spotlight = SpotlightFocusUIComponent::GetOrCreate(scene)) {
        spotlight->SetOverlayColor(kShieldHintOverlayColor);
        spotlight->SetRingColor(kShieldHintPrimaryRingColor);
        spotlight->SetSecondaryRingColor(kShieldHintSecondaryRingColor);
        spotlight->FocusMultipleWorldObjects(shieldObjs, kShieldHintPrimaryRadiusPx, enemyObj,
                                             kShieldHintSecondaryRadiusPx, kShieldHintFocusFadeInSec);
    }
    if (auto hud = TutorialHUDComponent::GetOrCreate(scene)) {
        hud->SetSkipHintVisible(false);
        hud->SetVisible(true);
        hud->SetPromptBlink(false);
        hud->SetStepInfo(L"// FCS TACTICAL ALERT : SHIELDED TARGET",
                         L"シールド展開中は本体防御 — 瓦礫投擲で破壊、または [E / LT] で強奪せよ",
                         L"SHIELD DETECTED // 強奪すれば自機の弾として即座に撃ち返せる");
    }
    SoundHelper::Play(GameSE::FcsOnline, kShieldHintAlertVolume, kShieldHintAlertPitch);
}

void GameLoopManagerComponent::Update() {
    if (state_ == State::Playing) {
        // 本編初回シールド敵遭遇のインタラクティブ・ポーズ解除処理
        if (isShieldHintPaused_) {
            auto engine = GetEngine();
            auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
            if (engine && scene) {
                bool isTopScene = true;
                if (auto sm = engine->GetSceneManager()) {
                    if (sm->GetCurrentScene() != scene) {
                        isTopScene = false;
                    }
                }
                if (isTopScene) {
                    // 誤操作による即時スキップを防ぐため、最小表示時間の経過後に再開入力を受け付ける
                    shieldHintPauseTimer_ += engine->GetRealDeltaTime();
                    if (shieldHintPauseTimer_ >= kShieldHintMinDisplaySec_) {
                        if (!hasShownShieldHintPrompt_) {
                            if (auto hud = TutorialHUDComponent::GetOrCreate(scene)) {
                                hud->SetStepInfo(
                                    L"// FCS TACTICAL ALERT : SHIELDED TARGET",
                                    L"シールド展開中は本体防御 — 瓦礫投擲で破壊、または [E / LT] で強奪せよ",
                                    L">> PRESS [E / LT] / [SPACE] 戦闘再開 <<");
                                hud->SetPromptBlink(true);
                            }
                            hasShownShieldHintPrompt_ = true;
                        }
                        if (auto input = engine->GetInputManager()) {
                            bool pullPressed = InputHelper::IsActionPressed(input, GameAction::Pull) ||
                                               input->IsKeyPressed('E') || input->IsLeftTriggerPressed() ||
                                               input->IsButtonPressed(XINPUT_GAMEPAD_LEFT_SHOULDER);
                            bool continuePressed = InputHelper::IsActionPressed(input, GameAction::UI_Submit) ||
                                                   input->IsKeyPressed(VK_SPACE) || input->IsKeyPressed(VK_RETURN) ||
                                                   input->IsMouseButtonPressed(Irufemi::Mouse::Button::Left) ||
                                                   input->IsButtonPressed(XINPUT_GAMEPAD_A);
                            if (pullPressed || continuePressed) {
                                // ポーズを解除してスポットライト・HUDを閉じ、Pull入力時はそのまま強奪アクションを実行
                                isShieldHintPaused_ = false;
                                engine->SetTimeScale(1.0f);
                                if (auto spotlight = SpotlightFocusUIComponent::GetOrCreate(scene)) {
                                    spotlight->ClearFocus(kShieldHintFocusFadeOutSec);
                                }
                                if (auto hud = TutorialHUDComponent::GetOrCreate(scene)) {
                                    hud->SetPromptBlink(false);
                                    hud->SetVisible(false);
                                }
                                if (pullPressed) {
                                    if (auto player = playerObj_.lock()) {
                                        if (auto gp = player->GetComponent<GravityPlayerComponent>()) {
                                            gp->ExecutePullAction();
                                        }
                                    }
                                } else {
                                    SoundHelper::Play(GameSE::MenuDecide, kShieldHintDecideVolume,
                                                      kShieldHintDecidePitch);
                                }
                            }
                        }
                    }
                }
            }
        }

        // 遅延生成されたターゲット（プレイヤー・ボス・カート）を一定間隔で再バインド
        if (playerObj_.expired() || bossObj_.expired() || playerCartObj_.expired()) {
            if (auto engine = GetEngine()) {
                float dt = engine->GetRealDeltaTime();
                bindRetryTimer_ += dt;
                if (bindRetryTimer_ >= kBindRetryInterval_) {
                    bindRetryTimer_ = 0.0f;
                    BindTargets();
                }
            }
        }

        // ボス戦の残り距離チェック（2段階Warningポップアップ ＆ 逃げ切り敗北）
        UpdateBossEscapeCheck();

        // ポーズ画面呼び出しトリガー（ESCキー または ゲームパッド STARTボタン）
        // ※ デモプレイ中（放置デモまたはF8キオスク固定展示）およびステージイントロ中/スキップ直後は呼び出さない
        bool isIntroBlockingPause = false;
        if (gameObject_) {
            if (auto introComp = gameObject_->GetComponent<StageIntroDirectorComponent>()) {
                isIntroBlockingPause = introComp->ShouldBlockPauseInput();
            }
        }
        if (!isIntroBlockingPause) {
            auto introObj = stageIntroDirectorObj_.lock();
            if (!introObj || introObj->IsDestroyed()) {
                if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
                    introObj = scene->FindGameObject("StageIntroDirector");
                    stageIntroDirectorObj_ = introObj;
                }
            }
            if (introObj) {
                if (auto introComp = introObj->GetComponent<StageIntroDirectorComponent>()) {
                    isIntroBlockingPause = introComp->ShouldBlockPauseInput();
                }
            }
        }
        if (!AttractDemoManager::IsAttractModeActive() && !isIntroBlockingPause) {
            if (auto engine = GetEngine()) {
                if (auto input = engine->GetInputManager()) {
                    bool triggerPause = InputHelper::IsActionPressed(input, GameAction::Pause);
                    if (triggerPause) {
                        if (auto sm = engine->GetSceneManager()) {
                            sm->PushScene(GameScenes::Pause);
                        }
                    }
                }
            }
        }
    } else if (isWaitingEscapeResult_) {
        // ボス逃げ切りバナー演出の終了を待ってからリザルト画面へ遷移
        if (auto engine = GetEngine()) {
            escapeResultTimer_ += engine->GetRealDeltaTime();
            if (escapeResultTimer_ >= kEscapeResultDelaySec_) {
                isWaitingEscapeResult_ = false;
                OnDeathSequenceFinished();
            }
        }
    }
}

void GameLoopManagerComponent::UpdateBossEscapeCheck() {
    auto bossObj = bossObj_.lock();
    auto cartObj = playerCartObj_.lock();
    if (!bossObj || !cartObj) {
        return;
    }

    auto bossComp = bossObj->GetComponent<BossComponent>();
    auto follower = cartObj->GetComponent<SplineFollowerComponent>();
    if (!bossComp || !follower) {
        return;
    }

    // ボスが戦闘起動済みかつ生存している間のみ監視
    if (!bossComp->IsCombatActive() || bossComp->GetHp() <= 0.0f) {
        return;
    }

    const float currentDist = follower->GetCurrentDistance();

    // カートの走行距離に応じて2段階の警告バナーを表示し、境界到達で逃げ切り敗北とする
    if (!hasWarned30Sec_ && currentDist >= warning30SecDist_) {
        hasWarned30Sec_ = true;
        if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
            scoreMgr->TriggerCenterBanner(L"WARNING // TARGET ESCAPING", L"30 SECONDS LEFT — DESTROY IT NOW!",
                                          kWarning30SecBannerColor, kWarning30SecBannerDurationSec);
        }
    }

    if (!hasWarned10Sec_ && currentDist >= warning10SecDist_) {
        hasWarned10Sec_ = true;
        if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
            scoreMgr->TriggerCenterBanner(L"CRITICAL // FINAL 10 SECONDS!", L"TARGET APPROACHING ESCAPE BOUNDARY!",
                                          kWarning10SecBannerColor, kWarning10SecBannerDurationSec);
        }
    }

    if (currentDist >= bossEscapeDist_) {
        OnBossEscaped();
    }
}

void GameLoopManagerComponent::OnBossEscaped() {
    if (state_ != State::Playing) {
        return;
    }
    // 逃げ切り敗北として終了状態へ移行し、リザルト遷移前の演出待機を開始
    state_ = State::Finished;
    isClear_ = false;
    isWaitingEscapeResult_ = true;
    escapeResultTimer_ = 0.0f;

    if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
        scoreMgr->TriggerCenterBanner(L"MISSION FAILED // TARGET ESCAPED", L"GRAVITY SINGULARITY LOST...",
                                      kBossEscapedBannerColor, kBossEscapedBannerDurationSec);
    }

    if (auto player = playerObj_.lock()) {
        if (auto health = player->GetComponent<PlayerHealthComponent>()) {
            health->SetGodMode(true);
        }
    }

    if (auto engine = GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            SoundHelper::Play(GameSE::ResultImpact);
            am->FadeCategoryVolume(AudioCategory::BGM, 0.0f, kBossEscapedBgmFadeSec);
        }
        engine->SetTimeScale(timeScaleAtResult_);
    }
}

void GameLoopManagerComponent::OnBossDied() {
    if (state_ != State::Playing) {
        return;
    }
    state_ = State::Finished;
    isClear_ = true;
    if (auto player = playerObj_.lock()) {
        if (auto health = player->GetComponent<PlayerHealthComponent>()) {
            health->SetGodMode(true); // ゲームクリア時に被弾しないようにする
        }
        if (auto visualizer = player->GetComponent<PlayerDamageVisualizerComponent>()) {
            visualizer->ResetVisuals(); // クリア時に被弾演出・グリッチを即座にリセット
        }
    }
    if (auto engine = GetEngine()) {
        SoundHelper::Play(GameSE::ResultImpact);
        engine->SetTimeScale(timeScaleAtResult_);
    }
}

void GameLoopManagerComponent::OnPlayerDied() {
    if (state_ != State::Playing) {
        return;
    }
    state_ = State::Finished;
    isClear_ = false;
    if (auto engine = GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            SoundHelper::Play(GameSE::ResultImpact);
            // 死亡の瞬間、BGMを急消音（0.20秒フェード）して爆発前の真空の静寂を際立たせる
            am->FadeCategoryVolume(AudioCategory::BGM, 0.0f, kPlayerDiedBgmFadeSec);
        }
        engine->SetTimeScale(timeScaleAtResult_);
    }
}

void GameLoopManagerComponent::OnDeathSequenceFinished() {
    // リザルト画面表示前にプレイヤーの被弾エフェクトをリセットし、結果シーンをプッシュ
    if (auto player = playerObj_.lock()) {
        if (auto visualizer = player->GetComponent<PlayerDamageVisualizerComponent>()) {
            visualizer->ResetVisuals(); // リザルト表示前に被弾演出を完全にクリア
        }
    }
    ResultScene::SetIsClear(isClear_);
    if (auto engine = GetEngine()) {
        if (auto sceneManager = engine->GetSceneManager()) {
            sceneManager->PushScene(GameScenes::Result);
        }
    }
}
