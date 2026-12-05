#include "Level/TutorialDirectorComponent.h"

#include "Core/GameApplication.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Scene/SceneTransition.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "Platform/Input/InputManager.h"
#include "Input/GameAction.h"
#include "Audio/SoundHelper.h"
#include "Combat/Boss/BossComponent.h"
#include "Combat/EnemySpawnerComponent.h"
#include "Combat/ScoreManagerComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Level/EnemyBuilder.h"
#include "Level/StageIntroDirectorComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "UI/SpotlightFocusUIComponent.h"
#include "UI/TutorialHUDComponent.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Math/MathFunction.h"
#include <algorithm>
#include <windows.h>

void TutorialDirectorComponent::Initialize() {
    step_ = TutorialStep::WaitingIntro;
    stepTimer_ = 0.0f;
    pauseElapsedTimer_ = 0.0f;
    debrisRefillTimer_ = 0.0f;
    skipHoldTimer_ = 0.0f;
    isTransitioning_ = false;
    isTimePausedByTutorial_ = false;
    hasShownContinuePrompt_ = false;
    hasClearedFirstDebrisFocus_ = false;
    hasSpawnedInitialCluster_ = false;
    isSpotlightFocusedOnDebris_ = false;
    achievedMultiLockThrow_ = false;
    maxLockObservedInStep3_ = 0;
    stepEnemies_.clear();
}

void TutorialDirectorComponent::CacheReferences() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    if (auto player = scene->FindGameObject("Player")) {
        playerObj_ = player;
        gravityPlayer_ = player->GetComponent<GravityPlayerComponent>();
        targetingComp_ = player->GetComponent<PlayerTargetingComponent>();
        healthComp_ = player->GetComponent<PlayerHealthComponent>();
    }
    if (auto pathMgr = scene->FindGameObject("PathManager")) {
        splineComp_ = pathMgr->GetComponent<Irufemi::SplineComponent>();
    }
    if (auto cart = scene->FindGameObject("PlayerCart")) {
        playerFollower_ = cart->GetComponent<SplineFollowerComponent>();
    }
    if (auto dm = scene->FindGameObject("DebrisManager")) {
        debrisMgr_ = dm->GetComponent<DebrisManagerComponent>();
    }
    if (auto spawner = scene->FindGameObject("EnemySpawner")) {
        enemySpawner_ = spawner->GetComponent<EnemySpawnerComponent>();
    }
    if (auto boss = scene->FindGameObject("Boss")) {
        bossObj_ = boss;
        bossComp_ = boss->GetComponent<BossComponent>();
    }

    // シーン上の StageIntroDirectorComponent を探索
    introDirector_ = nullptr;
    for (const auto& obj : scene->GetGameObjects()) {
        if (!obj) {
            continue;
        }
        if (auto intro = obj->GetComponent<StageIntroDirectorComponent>()) {
            introDirector_ = intro;
            break;
        }
    }

    spotlight_ = SpotlightFocusUIComponent::GetOrCreate(scene);
    tutorialHud_ = TutorialHUDComponent::GetOrCreate(scene);
}

void TutorialDirectorComponent::Start() {
    CacheReferences();

    // 1. ボスはチュートリアルでは完全に休眠・非表示
    if (auto boss = bossObj_.lock()) {
        if (bossComp_) {
            bossComp_->CleanupSubEntities();
        }
        boss->SetActive(false);
    }

    // 2. プレイヤーは無敵＆レールはループ周回（練習中に終端で詰まない設計）
    if (healthComp_) {
        healthComp_->SetGodMode(true);
    }
    if (playerFollower_) {
        playerFollower_->SetLooping(true);
    }
    if (debrisMgr_) {
        debrisMgr_->SetAutoSupplyEnabled(false);
        debrisMgr_->ClearAllDebris();
    }

    // 3. HUDはイントロ完了まで非表示
    if (tutorialHud_) {
        tutorialHud_->SetVisible(false);
    }

    // 4. 行動検知コールバックの登録
    if (gravityPlayer_) {
        gravityPlayer_->SetOnPullSucceededCallback([this](int currentOrbitCount, bool /*wasShieldSteal*/) {
            if (step_ == TutorialStep::Step1_Pull && !hasClearedFirstDebrisFocus_ && currentOrbitCount >= 1) {
                hasClearedFirstDebrisFocus_ = true;
                isSpotlightFocusedOnDebris_ = false;
                if (spotlight_) {
                    spotlight_->ClearFocus(0.25f);
                }
            }
        });

        gravityPlayer_->SetOnThrowStartedCallback([this](int lockCount, int /*throwCount*/) {
            if (step_ == TutorialStep::Step3_MultiLock && lockCount >= 2) {
                achievedMultiLockThrow_ = true;
            }
        });
    }

    if (targetingComp_) {
        targetingComp_->SetOnTargetMarkedCallback([this](size_t currentLockCount) {
            if (step_ == TutorialStep::Step3_MultiLock) {
                maxLockObservedInStep3_ = (std::max)(maxLockObservedInStep3_, static_cast<int>(currentLockCount));
            }
        });
    }

    // イントロ演出が無い構成なら即座に Step 1 へ
    if (!introDirector_ || introDirector_->IsActive()) {
        EnterStep(TutorialStep::Step1_Pull);
    }
}

void TutorialDirectorComponent::OnDestroy() {
    // 時間停止が残留しないよう必ず TimeScale を復元（RAII/終了時フェイルセーフ）
    SetTutorialTimePaused(false);
    if (auto engine = GetEngine()) {
        engine->SetTimeScale(1.0f);
    }
    if (spotlight_) {
        spotlight_->ClearFocus(0.01f);
    }
    if (tutorialHud_) {
        tutorialHud_->SetPromptBlink(false);
    }
    if (gravityPlayer_) {
        gravityPlayer_->SetPullEnabled(true);
        gravityPlayer_->SetMarkEnabled(true);
        gravityPlayer_->SetThrowEnabled(true);
        gravityPlayer_->SetOnPullSucceededCallback(nullptr);
        gravityPlayer_->SetOnThrowStartedCallback(nullptr);
    }
    if (targetingComp_) {
        targetingComp_->SetOnTargetMarkedCallback(nullptr);
    }
    if (healthComp_) {
        healthComp_->SetGodMode(false);
    }
}

void TutorialDirectorComponent::SetTutorialTimePaused(bool paused) {
    if (auto engine = GetEngine()) {
        engine->SetTimeScale(paused ? 0.0f : 1.0f);
    }
    isTimePausedByTutorial_ = paused;
    if (paused) {
        pauseElapsedTimer_ = 0.0f;
        hasShownContinuePrompt_ = false;
    }
}

bool TutorialDirectorComponent::IsPullInputPressed() const {
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    if (!input) {
        return false;
    }
    return InputHelper::IsActionPressed(input, GameAction::Pull) || input->IsKeyPressed('E') ||
           input->IsLeftTriggerPressed() || input->IsButtonPressed(XINPUT_GAMEPAD_LEFT_SHOULDER);
}

bool TutorialDirectorComponent::IsContinueInputPressed() const {
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    if (!input) {
        return false;
    }
    return InputHelper::IsActionPressed(input, GameAction::UI_Submit) || input->IsKeyPressed(VK_SPACE) ||
           input->IsKeyPressed(VK_RETURN) || input->IsMouseButtonPressed(Irufemi::Mouse::Button::Left) ||
           input->IsButtonPressed(XINPUT_GAMEPAD_A);
}

void TutorialDirectorComponent::EnterStep(TutorialStep nextStep) {
    step_ = nextStep;
    stepTimer_ = 0.0f;
    debrisRefillTimer_ = 0.0f;
    hasShownContinuePrompt_ = false;
    if (tutorialHud_) {
        tutorialHud_->SetPromptBlink(false);
    }

    switch (step_) {
    case TutorialStep::Step1_Pull: {
        SetTutorialTimePaused(false);
        hasClearedFirstDebrisFocus_ = false;
        hasSpawnedInitialCluster_ = false;
        isSpotlightFocusedOnDebris_ = false;
        if (playerFollower_) {
            playerFollower_->SetSpeedMultiplier(kStep1SpeedMultiplier_);
        }
        if (gravityPlayer_) {
            gravityPlayer_->SetPullEnabled(true);
            gravityPlayer_->SetMarkEnabled(false);
            gravityPlayer_->SetThrowEnabled(false);
        }
        // 突入直後のカメラ追従・FOV安定を待ってから初回クラスター＆HUDを表示（一瞬の文面チラつき防止）
        if (tutorialHud_) {
            tutorialHud_->SetVisible(false);
        }
        break;
    }

    case TutorialStep::Step1_GaugeTip: {
        // 解説を確実に読めるよう完全停止（最初からメイン行に解説本文を固定表示し、下段のみ点滅案内へ切替）
        SetTutorialTimePaused(true);
        if (tutorialHud_) {
            tutorialHud_->SetVisible(true);
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 03 : 重力捕捉",
                                      L"CALIBRATION OK // 左上 DEBRIS 残量インジケータ同期完了",
                                      L"CALIBRATION COMPLETE");
            tutorialHud_->TriggerStepClearFlash(L"CALIBRATION COMPLETE");
        }
        SoundHelper::Play(GameSE::FcsOnline, 0.85f, 1.15f);

        // 左上 DEBRIS ゲージ領域を HUD_PlayerStatusRoot の実座標から動的算出して角丸ハイライト
        if (spotlight_) {
            Irufemi::Vector2 rootPos = {45.0f, 32.0f};
            if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
                if (auto statusRoot = scene->FindGameObject("HUD_PlayerStatusRoot")) {
                    if (auto t = statusRoot->GetTransform()) {
                        const auto& p = t->GetPosition();
                        rootPos = {p.x, p.y};
                    }
                }
            }
            spotlight_->SetOverlayColor({0.02f, 0.04f, 0.08f, 0.52f});
            spotlight_->SetRingColor({0.25f, 0.95f, 1.00f, 1.00f});
            spotlight_->FocusRoundedRectScreen({rootPos.x + 115.0f, rootPos.y + 38.0f}, {124.0f, 16.0f}, 8.0f, 0.18f);
        }
        break;
    }

    case TutorialStep::Step2_Single: {
        SetTutorialTimePaused(false);
        if (playerFollower_) {
            playerFollower_->SetSpeedMultiplier(kStep2SpeedMultiplier_);
        }
        if (spotlight_) {
            spotlight_->ClearFocus(0.22f);
        }
        if (gravityPlayer_) {
            gravityPlayer_->SetPullEnabled(true);
            gravityPlayer_->SetMarkEnabled(true);
            gravityPlayer_->SetThrowEnabled(true);
        }
        stepEnemies_.clear();
        SpawnTutorialEnemy({0.0f, 0.5f}, 55.0f);

        if (tutorialHud_) {
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 02 / 03 : 質量投擲",
                                      L"[左クリック / RT] 標的を狙い 瓦礫を投擲せよ",
                                      L"TARGET STATUS : 標的を撃破（0 / 1）");
        }
        break;
    }

    case TutorialStep::Step2_ClearWait: {
        // 残骸質量ドロップの説明を確実に読めるよう完全停止（最初からメイン行に解説本文を固定表示）
        SetTutorialTimePaused(true);
        if (tutorialHud_) {
            tutorialHud_->SetVisible(true);
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 02 / 03 : 質量投擲",
                                      L"TARGET DESTROYED // 残骸質量ドロップ確認 — 再回収可能", L"TARGET DESTROYED");
            tutorialHud_->TriggerStepClearFlash(L"TARGET DESTROYED");
        }
        SoundHelper::Play(GameSE::HudSnap, 0.85f, 1.15f);
        break;
    }

    case TutorialStep::Step3_MultiLock: {
        SetTutorialTimePaused(false);
        if (playerFollower_) {
            playerFollower_->SetSpeedMultiplier(kStep3SpeedMultiplier_);
        }
        achievedMultiLockThrow_ = false;
        maxLockObservedInStep3_ = 0;
        if (gravityPlayer_) {
            gravityPlayer_->SetPullEnabled(true);
            gravityPlayer_->SetMarkEnabled(true);
            gravityPlayer_->SetThrowEnabled(true);
        }
        EnsureDebrisAvailable(3);

        // V字3機編隊を前方60mに配置（攻撃なし）
        stepEnemies_.clear();
        SpawnTutorialEnemy({0.0f, 2.5f}, 60.0f);
        SpawnTutorialEnemy({-6.5f, -0.5f}, 62.0f);
        SpawnTutorialEnemy({6.5f, -0.5f}, 62.0f);

        if (tutorialHud_) {
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 03 / 03 : マルチロック一斉掃射",
                                      L"[右クリック / RB] で複数ロック → [左クリック / RT] 一斉投擲",
                                      L"TARGET STATUS : V字編隊を撃破（残り 3 機）");
        }
        break;
    }

    case TutorialStep::Completed: {
        SetTutorialTimePaused(false);
        if (spotlight_) {
            spotlight_->ClearFocus(0.20f);
        }
        if (tutorialHud_) {
            std::wstring msg = achievedMultiLockThrow_ ? L"EXCELLENT MULTI-LOCK // STAGE 1 へ出撃"
                                                       : L"CALIBRATION OK // STAGE 1 へ出撃";
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION COMPLETE", L"火器管制システム較正完了 — STAGE 1 へ出撃",
                                      msg);
            tutorialHud_->TriggerStepClearFlash(msg);
        }
        if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
            scoreMgr->TriggerCenterBanner(L"FCS CALIBRATION COMPLETE", L"LAUNCHING TO STAGE 1...",
                                          {0.30f, 1.00f, 0.70f, 1.00f}, 1.6f);
        }
        SoundHelper::Play(GameSE::RankStamp, 0.9f, 1.0f);
        break;
    }

    default:
        break;
    }
}

void TutorialDirectorComponent::SpawnTutorialEnemy(const Irufemi::Vector2& formationOffset, float targetDist) {
    if (!enemySpawner_) {
        return;
    }
    EnemyBuilder builder(enemySpawner_);
    builder.WithPrefab("resources/prefabs/Enemy_GravityGolem.json")
        .WithTargetDistance(targetDist)
        .WithCombatDuration(999.0f)
        .WithShootInterval(999.0f)
        .WithBulletSpeed(25.0f)
        .WithSpeed(18.0f)
        .WithBehaviorType(EnemyBehaviorType::StandardGunner);

    if (splineComp_ && playerFollower_) {
        builder.WithRailTrackingParams(splineComp_, playerFollower_, targetDist + 22.0f, targetDist, formationOffset);
    }

    if (Irufemi::GameObject* enemyObj = builder.Build({0.0f, 0.0f, 0.0f}, {0.0f, 3.14159265f, 0.0f}, 1.0f)) {
        stepEnemies_.push_back(enemyObj->shared_from_this());
    }
}

int TutorialDirectorComponent::CountAliveTutorialEnemies() const {
    int alive = 0;
    for (const auto& enemy : stepEnemies_) {
        if (!enemy || !enemy->GetIsActive() || enemy->IsDestroyed()) {
            continue;
        }
        if (auto comp = enemy->GetComponent<RailShooterEnemyComponent>()) {
            if (comp->IsAlive()) {
                alive++;
            }
        }
    }
    return alive;
}

bool TutorialDirectorComponent::AreAllTutorialEnemiesDefeated() const {
    if (stepEnemies_.empty()) {
        return false;
    }
    return CountAliveTutorialEnemies() == 0;
}

void TutorialDirectorComponent::SpawnTutorialAnomalyCluster(float forwardOffsetDist) {
    if (!debrisMgr_) {
        return;
    }

    // カメラ視線軸を基準に、手前母岩（画面中央やや上）＋周囲の大小破片3個の有機的な重力異常クラスターを配置
    struct OffsetSpec {
        float distOffset;
        float rightOffset;
        float upOffset;
        float scaleMult;
    };
    static constexpr OffsetSpec kClusterLayout[] = {
        {0.0f, 0.0f, 0.6f, 1.18f},  // 手前・カメラ正面中央の母岩（スポットライト最優先候補）
        {3.2f, -3.6f, 1.9f, 0.88f}, // 左上の衛星破片
        {4.5f, 3.4f, -0.4f, 0.96f}, // 右下の衛星破片
        {6.8f, 1.4f, 1.8f, 0.82f},  // 奥の衛星破片
    };

    // 最優先: 現在のアクティブカメラのワールド行列（視線軸）基準で配置し、カーブ中でも美しい正面画角を保証
    if (auto engine = GetEngine()) {
        if (auto camMgr = engine->GetCameraManager()) {
            if (auto cam = camMgr->GetActiveCamera()) {
                const auto& wm = cam->GetWorldMatrix();
                Irufemi::Vector3 camPos = {wm.m[3][0], wm.m[3][1], wm.m[3][2]};
                Irufemi::Vector3 rightVec =
                    Irufemi::Math::Normalize(Irufemi::Vector3{wm.m[0][0], wm.m[0][1], wm.m[0][2]});
                Irufemi::Vector3 upVec = Irufemi::Math::Normalize(Irufemi::Vector3{wm.m[1][0], wm.m[1][1], wm.m[1][2]});
                Irufemi::Vector3 fwdVec =
                    Irufemi::Math::Normalize(Irufemi::Vector3{wm.m[2][0], wm.m[2][1], wm.m[2][2]});

                for (const auto& spec : kClusterLayout) {
                    float d = forwardOffsetDist + spec.distOffset;
                    Irufemi::Vector3 worldPos = {
                        camPos.x + fwdVec.x * d + rightVec.x * spec.rightOffset + upVec.x * spec.upOffset,
                        camPos.y + fwdVec.y * d + rightVec.y * spec.rightOffset + upVec.y * spec.upOffset,
                        camPos.z + fwdVec.z * d + rightVec.z * spec.rightOffset + upVec.z * spec.upOffset,
                    };
                    debrisMgr_->SpawnDebrisAt(worldPos, spec.scaleMult);
                }
                return;
            }
        }
    }

    // フォールバック: カメラ未取得時は自機前方へ配置
    if (auto player = playerObj_.lock()) {
        if (auto pt = player->GetTransform()) {
            Irufemi::Vector3 basePos = pt->GetWorldPosition();
            Irufemi::Vector3 fwd = pt->GetWorldForward();
            Irufemi::Vector3 rightVec = Irufemi::Math::Normalize(Irufemi::Vector3{fwd.z, 0.0f, -fwd.x});
            for (const auto& spec : kClusterLayout) {
                float d = forwardOffsetDist + spec.distOffset;
                Irufemi::Vector3 worldPos = {
                    basePos.x + fwd.x * d + rightVec.x * spec.rightOffset,
                    basePos.y + spec.upOffset,
                    basePos.z + fwd.z * d + rightVec.z * spec.rightOffset,
                };
                debrisMgr_->SpawnDebrisAt(worldPos, spec.scaleMult);
            }
        }
    }
}

void TutorialDirectorComponent::EnsureDebrisAvailable(int minStockPlusField) {
    if (!debrisMgr_ || !gravityPlayer_) {
        return;
    }
    if (gravityPlayer_->GetOrbitingDebrisCount() < minStockPlusField) {
        if (auto player = playerObj_.lock()) {
            if (auto pt = player->GetTransform()) {
                PullCandidateInfo existing = debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), 95.0f);
                if (!existing.isValid || !existing.isInScreen) {
                    SpawnTutorialAnomalyCluster(28.0f);
                }
            }
        }
    }
}

void TutorialDirectorComponent::UpdateSkipInput(float dt) {
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    if (!input || isTransitioning_) {
        return;
    }

    bool holdingSkip = input->IsKeyDown(VK_TAB) || input->IsButtonDown(XINPUT_GAMEPAD_BACK);
    if (holdingSkip) {
        skipHoldTimer_ += dt;
        if (tutorialHud_) {
            tutorialHud_->SetSkipProgress(skipHoldTimer_ / kSkipHoldDuration_);
        }
        if (skipHoldTimer_ >= kSkipHoldDuration_) {
            SoundHelper::Play(GameSE::MenuDecide, 0.8f, 1.0f);
            TransitionToInGame();
        }
    } else if (skipHoldTimer_ > 0.0f) {
        skipHoldTimer_ = (std::max)(0.0f, skipHoldTimer_ - dt * 3.0f);
        if (tutorialHud_) {
            tutorialHud_->SetSkipProgress(skipHoldTimer_ / kSkipHoldDuration_);
        }
    }
}

void TutorialDirectorComponent::TransitionToInGame() {
    if (isTransitioning_) {
        return;
    }
    isTransitioning_ = true;
    SetTutorialTimePaused(false);

    if (spotlight_) {
        spotlight_->ClearFocus(0.15f);
    }
    if (tutorialHud_) {
        tutorialHud_->SetPromptBlink(false);
    }
    if (auto engine = GetEngine()) {
        if (auto sm = engine->GetSceneManager()) {
            sm->TransitionTo(std::string(GameScenes::InGame), Irufemi::SceneTransition::Type::Fade, 0.5f);
        }
    }
}

void TutorialDirectorComponent::Update() {
    auto engine = GetEngine();
    if (!engine || isTransitioning_) {
        return;
    }

    // PauseScene 等の別シーンが前面に重なっている間は入力検知・進行を一時停止（入力競合防止）
    if (auto sm = engine->GetSceneManager()) {
        if (gameObject_ && sm->GetCurrentScene() != gameObject_->GetScene()) {
            return;
        }
    }

    float realDt = engine->GetRealDeltaTime();
    stepTimer_ += realDt;
    if (isTimePausedByTutorial_) {
        pauseElapsedTimer_ += realDt;
    }

    // イントロ完了後であればいつでも長押しスキップ可能
    if (step_ != TutorialStep::WaitingIntro) {
        UpdateSkipInput(realDt);
    }

    switch (step_) {
    case TutorialStep::WaitingIntro: {
        if (!introDirector_ || introDirector_->IsActive()) {
            EnterStep(TutorialStep::Step1_Pull);
        }
        break;
    }

    case TutorialStep::Step1_Pull: {
        int currentCount = gravityPlayer_ ? gravityPlayer_->GetOrbitingDebrisCount() : 0;

        // 初回フォーカスによるインタラクティブ・ポーズ中：最小表示時間後に [E / LT] 1押しで即再開＆引き寄せ発動
        if (isTimePausedByTutorial_ && !hasClearedFirstDebrisFocus_) {
            if (pauseElapsedTimer_ >= kMinPromptDisplaySec_) {
                if (!hasShownContinuePrompt_ && tutorialHud_) {
                    tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 03 : 重力捕捉",
                                              L"[E / LT] 浮遊質量（瓦礫）を 3個 回収せよ",
                                              L">> PRESS [E / LT] 浮遊質量を捕捉して再開 <<");
                    tutorialHud_->SetPromptBlink(true);
                    hasShownContinuePrompt_ = true;
                }
                if (IsPullInputPressed()) {
                    SetTutorialTimePaused(false);
                    hasClearedFirstDebrisFocus_ = true;
                    isSpotlightFocusedOnDebris_ = false;
                    if (spotlight_) {
                        spotlight_->ClearFocus(0.25f);
                    }
                    if (tutorialHud_) {
                        tutorialHud_->SetPromptBlink(false);
                    }
                    // 2度押しを要求せず、この同じ1押しで即座に目の前のガレキを引き寄せる
                    if (gravityPlayer_) {
                        gravityPlayer_->ExecutePullAction();
                    }
                }
            }
            break;
        }

        // 突入演出直後のカメラ追従・FOVが完全に水平安定するまで待機してから初回クラスターを配置
        if (!hasSpawnedInitialCluster_) {
            if (stepTimer_ < kStep1FocusDelaySec_) {
                break;
            }
            hasSpawnedInitialCluster_ = true;
            SpawnTutorialAnomalyCluster(26.0f);
            break; // 次フレームの描画位置確定後にスポットライト停止へ移行
        }

        // 実際の引き寄せ処理と100%同一のSSOT選定関数を参照し、強調対象と吸われる瓦礫のズレを根絶
        if (debrisMgr_) {
            if (auto player = playerObj_.lock()) {
                if (auto pt = player->GetTransform()) {
                    PullCandidateInfo candidate = debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), 95.0f);

                    // 通り過ぎて視界内に瓦礫が無くなった場合のみ、前方に新しい破片群を配置
                    if (!candidate.isValid || !candidate.isInScreen) {
                        debrisRefillTimer_ += realDt;
                        if (debrisRefillTimer_ >= 0.45f) {
                            debrisRefillTimer_ = 0.0f;
                            SpawnTutorialAnomalyCluster(25.0f);
                            candidate = debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), 95.0f);
                        }
                    } else {
                        debrisRefillTimer_ = 0.0f;
                    }

                    // 初回1個目が視界に入った瞬間、時間を完全停止してSDFスポットライト＆HUDで注目誘導
                    if (!hasClearedFirstDebrisFocus_ && spotlight_ && candidate.isValid && candidate.isInScreen) {
                        spotlight_->SetOverlayColor({0.02f, 0.04f, 0.08f, 0.56f});
                        spotlight_->SetRingColor({0.20f, 0.92f, 1.00f, 1.00f});
                        spotlight_->FocusWorldPosition(candidate.worldPos, 72.0f, 0.22f);
                        isSpotlightFocusedOnDebris_ = true;
                        if (tutorialHud_) {
                            tutorialHud_->SetVisible(true);
                            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 03 : 重力捕捉",
                                                      L"[E / LT] 浮遊質量（瓦礫）を 3個 回収せよ",
                                                      L"浮遊質量を捕捉して回収せよ");
                        }
                        SoundHelper::Play(GameSE::FcsOnline, 0.7f, 1.0f);
                        SetTutorialTimePaused(true);
                        break;
                    }
                }
            }
        }

        // 進捗表示更新
        if (tutorialHud_) {
            int clamped = (std::min)(currentCount, kStep1TargetDebrisCount_);
            std::wstring bars;
            for (int i = 0; i < kStep1TargetDebrisCount_; ++i) {
                bars += (i < clamped) ? L"■ " : L"□ ";
            }
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 03 : 重力捕捉",
                                      L"[E / LT] 浮遊質量（瓦礫）を 3個 回収せよ",
                                      L"PROGRESS  [ " + bars + L"]  " + std::to_wstring(clamped) + L" / " +
                                          std::to_wstring(kStep1TargetDebrisCount_));
        }

        if (currentCount >= kStep1TargetDebrisCount_) {
            EnterStep(TutorialStep::Step1_GaugeTip);
        }
        break;
    }

    case TutorialStep::Step1_GaugeTip: {
        // 最小表示時間経過後、決定キーまたは [E / LT] が押されるまで表示を維持
        if (pauseElapsedTimer_ >= kMinPromptDisplaySec_) {
            if (!hasShownContinuePrompt_ && tutorialHud_) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 03 : 重力捕捉",
                                          L"CALIBRATION OK // 左上 DEBRIS 残量インジケータ同期完了",
                                          L">> PRESS [SPACE / ENTER / A] 次へ進む <<");
                tutorialHud_->SetPromptBlink(true);
                hasShownContinuePrompt_ = true;
            }
            if (IsContinueInputPressed() || IsPullInputPressed()) {
                SoundHelper::Play(GameSE::MenuDecide, 0.75f, 1.1f);
                EnterStep(TutorialStep::Step2_Single);
            }
        }
        break;
    }

    case TutorialStep::Step2_Single: {
        // 弾切れで詰まないように適宜前方へ瓦礫を供給
        debrisRefillTimer_ += realDt;
        if (debrisRefillTimer_ >= 2.0f) {
            debrisRefillTimer_ = 0.0f;
            EnsureDebrisAvailable(1);
        }

        if (AreAllTutorialEnemiesDefeated()) {
            EnterStep(TutorialStep::Step2_ClearWait);
        }
        break;
    }

    case TutorialStep::Step2_ClearWait: {
        // 最小表示時間経過後、決定キーが押されるまで残骸ドロップ解説を維持
        if (pauseElapsedTimer_ >= kMinPromptDisplaySec_) {
            if (!hasShownContinuePrompt_ && tutorialHud_) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 02 / 03 : 質量投擲",
                                          L"TARGET DESTROYED // 残骸質量ドロップ確認 — 再回収可能",
                                          L">> PRESS [SPACE / ENTER / A] 次へ進む <<");
                tutorialHud_->SetPromptBlink(true);
                hasShownContinuePrompt_ = true;
            }
            if (IsContinueInputPressed()) {
                SoundHelper::Play(GameSE::MenuDecide, 0.75f, 1.1f);
                EnterStep(TutorialStep::Step3_MultiLock);
            }
        }
        break;
    }

    case TutorialStep::Step3_MultiLock: {
        debrisRefillTimer_ += realDt;
        if (debrisRefillTimer_ >= 2.0f) {
            debrisRefillTimer_ = 0.0f;
            EnsureDebrisAvailable(3);
        }

        int alive = CountAliveTutorialEnemies();
        size_t lockCount = targetingComp_ ? targetingComp_->GetQueuedTargets().size() : 0;

        if (tutorialHud_) {
            if (lockCount >= 2) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 03 / 03 : マルチロック一斉掃射",
                                          L"マルチロック捕捉中 — [左クリック / RT] で一斉投擲",
                                          L"LOCKED: " + std::to_wstring(lockCount) + L"  /  残り " +
                                              std::to_wstring(alive) + L" 機");
            } else {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 03 / 03 : マルチロック一斉掃射",
                                          L"[右クリック / RB] で複数ロック → [左クリック / RT] 一斉投擲",
                                          L"TARGET STATUS : V字編隊を撃破（残り " + std::to_wstring(alive) + L" 機）");
            }
        }

        if (AreAllTutorialEnemiesDefeated()) {
            EnterStep(TutorialStep::Completed);
        }
        break;
    }

    case TutorialStep::Completed: {
        if (stepTimer_ >= kCompletedMinDisplaySec_) {
            if (!hasShownContinuePrompt_ && tutorialHud_) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION COMPLETE", L"火器管制システム較正完了 — STAGE 1 へ出撃",
                                          L">> PRESS [SPACE / ENTER / A] STAGE 1 へ出撃 <<");
                tutorialHud_->SetPromptBlink(true);
                hasShownContinuePrompt_ = true;
            }
            if (IsContinueInputPressed() || stepTimer_ >= kCompletedAutoAdvanceSec_) {
                TransitionToInGame();
            }
        }
        break;
    }

    default:
        break;
    }
}
