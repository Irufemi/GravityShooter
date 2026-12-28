#include "Level/TutorialDirectorComponent.h"
#include <cstdint>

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
#include "Combat/EnemyBeamComponent.h"
#include "Combat/EnemySpawnerComponent.h"
#include "Combat/ScoreManagerComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Level/EnemyBuilder.h"
#include "Level/StageIntroDirectorComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "UI/SpotlightFocusUIComponent.h"
#include "UI/TutorialHUDComponent.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Math/MathFunction.h"
#include <algorithm>
#include <windows.h>

namespace {

// 入力・回避判定パラメータ
constexpr float kStickDeadZone = 0.15f;
constexpr float kMinEvadeDirLength = 0.1f;

// 進行しきい値・補給最小在庫数
constexpr int32_t kMultiLockMinCount = 2;
constexpr int32_t kStep2MinDebrisStock = 1;
constexpr int32_t kStep3MinDebrisStock = 3;

// スポットライト演出時間・半径
constexpr float kDestroySpotlightFadeSec = 0.01f;
constexpr float kSkipSpotlightFadeSec = 0.15f;
constexpr float kGaugeSpotlightFadeSec = 0.18f;
constexpr float kStepTransitionSpotlightFadeSec = 0.20f;
constexpr float kStep2SpotlightFadeSec = 0.22f;
constexpr float kWorldSpotlightFadeSec = 0.22f;
constexpr float kPullSpotlightFadeSec = 0.25f;
constexpr float kWorldSpotlightRadius = 72.0f;

// スポットライト UI 座標・サイズ・カラー
const Irufemi::Vector2 kDefaultStatusRootPos = {45.0f, 32.0f};
constexpr float kGaugeSpotlightOffsetX = 115.0f;
constexpr float kDebrisGaugeOffsetY = 38.0f;
const Irufemi::Vector2 kDebrisGaugeSize = {124.0f, 16.0f};
constexpr float kDebrisGaugeCornerRadius = 8.0f;
constexpr float kShiftGaugeOffsetY = 55.0f;
const Irufemi::Vector2 kShiftGaugeSize = {124.0f, 14.0f};
constexpr float kShiftGaugeCornerRadius = 7.0f;
const Irufemi::Vector4 kUiSpotlightOverlayColor = {0.02f, 0.04f, 0.08f, 0.52f};
const Irufemi::Vector4 kUiSpotlightRingColor = {0.25f, 0.95f, 1.00f, 1.00f};
const Irufemi::Vector4 kWorldSpotlightOverlayColor = {0.02f, 0.04f, 0.08f, 0.56f};
const Irufemi::Vector4 kWorldSpotlightRingColor = {0.20f, 0.92f, 1.00f, 1.00f};

// 完了バナー演出
const Irufemi::Vector4 kCompletedBannerColor = {0.30f, 1.00f, 0.70f, 1.00f};
constexpr float kCompletedBannerDurationSec = 1.6f;

// SE 再生パラメータ
constexpr float kTipSeVolume = 0.85f;
constexpr float kTipSePitch = 1.15f;
constexpr float kStep4IntroSeVolume = 0.80f;
constexpr float kStep4IntroSePitch = 0.90f;
constexpr float kCompletedSeVolume = 0.9f;
constexpr float kSkipSeVolume = 0.8f;
constexpr float kWorldFocusSeVolume = 0.7f;
constexpr float kContinueSeVolume = 0.75f;
constexpr float kContinueSePitch = 1.1f;
constexpr float kBeamEvadePromptSeVolume = 0.90f;
constexpr float kBeamEvadePromptSePitch = 1.25f;

// チュートリアル敵配置・挙動パラメータ
const Irufemi::Vector2 kStep2EnemyOffset = {0.0f, 0.5f};
constexpr float kStep2EnemyTargetDist = 55.0f;
const Irufemi::Vector2 kStep3LeaderOffset = {0.0f, 2.5f};
constexpr float kStep3LeaderTargetDist = 60.0f;
const Irufemi::Vector2 kStep3LeftWingOffset = {-6.5f, -0.5f};
const Irufemi::Vector2 kStep3RightWingOffset = {6.5f, -0.5f};
constexpr float kStep3WingTargetDist = 62.0f;
constexpr float kTutorialEnemyCombatDurationSec = 999.0f;
constexpr float kTutorialEnemyShootIntervalSec = 999.0f;
constexpr float kTutorialEnemyBulletSpeed = 25.0f;
constexpr float kTutorialEnemyMoveSpeed = 18.0f;
constexpr float kTutorialEnemyApproachOffsetDist = 22.0f;
const Irufemi::Vector3 kTutorialEnemySpawnRot = {0.0f, 3.14159265f, 0.0f};

// 瓦礫クラスター配置・補給パラメータ
struct ClusterOffsetSpec {
    float distOffset;
    float rightOffset;
    float upOffset;
    float scaleMult;
};
constexpr ClusterOffsetSpec kClusterLayout[] = {
    {0.0f, 0.0f, 0.6f, 1.18f},  // 手前・カメラ正面中央の母岩（スポットライト最優先候補）
    {3.2f, -3.6f, 1.9f, 0.88f}, // 左上の衛星破片
    {4.5f, 3.4f, -0.4f, 0.96f}, // 右下の衛星破片
    {6.8f, 1.4f, 1.8f, 0.82f},  // 奥の衛星破片
};
constexpr float kDebrisPullSearchRadius = 95.0f;
constexpr float kDebrisEnsureSpawnDist = 28.0f;
constexpr float kStep1InitialClusterDist = 26.0f;
constexpr float kStep1RefillClusterDist = 25.0f;
constexpr float kStep1DebrisRefillIntervalSec = 0.45f;
constexpr float kCombatDebrisRefillIntervalSec = 2.0f;

// スキップ・シーン遷移・ビームフォールバック
constexpr float kSkipDecayRate = 3.0f;
constexpr float kInGameTransitionFadeSec = 0.5f;
const Irufemi::Vector3 kFallbackBeamTargetOffset = {0.0f, 0.0f, -50.0f};

} // namespace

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
    hasFiredTutorialBeam_ = false;
    hasPausedForBeamEvade_ = false;
    hasEvadedTutorialBeam_ = false;
    postEvadeTimer_ = 0.0f;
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
        railPlayerComp_ = player->GetComponent<RailShooterPlayerComponent>();
    }
    if (auto pathMgr = scene->FindGameObject("PathManager")) {
        pathMgrObj_ = pathMgr;
        splineComp_ = pathMgr->GetComponent<Irufemi::SplineComponent>();
    }
    if (auto cart = scene->FindGameObject("PlayerCart")) {
        playerCartObj_ = cart;
        playerFollower_ = cart->GetComponent<SplineFollowerComponent>();
    }
    if (auto dm = scene->FindGameObject("DebrisManager")) {
        debrisMgrObj_ = dm;
        debrisMgr_ = dm->GetComponent<DebrisManagerComponent>();
    }
    if (auto spawner = scene->FindGameObject("EnemySpawner")) {
        enemySpawnerObj_ = spawner;
        enemySpawner_ = spawner->GetComponent<EnemySpawnerComponent>();
    }
    if (auto boss = scene->FindGameObject("Boss")) {
        bossObj_ = boss;
        bossComp_ = boss->GetComponent<BossComponent>();
        bossBeam_ = boss->GetComponent<EnemyBeamComponent>();
    }

    // シーン上の StageIntroDirectorComponent を探索
    introDirector_ = nullptr;
    introDirectorObj_.reset();
    for (const auto& obj : scene->GetGameObjectsSnapshot()) {
        if (!obj) {
            continue;
        }
        if (auto intro = obj->GetComponent<StageIntroDirectorComponent>()) {
            introDirectorObj_ = obj;
            introDirector_ = intro;
            break;
        }
    }

    spotlight_ = SpotlightFocusUIComponent::GetOrCreate(scene);
    spotlightObj_ = (spotlight_ && spotlight_->GetGameObject()) ? spotlight_->GetGameObject()->weak_from_this()
                                                                : std::weak_ptr<Irufemi::GameObject>{};
    tutorialHud_ = TutorialHUDComponent::GetOrCreate(scene);
    tutorialHudObj_ = (tutorialHud_ && tutorialHud_->GetGameObject()) ? tutorialHud_->GetGameObject()->weak_from_this()
                                                                      : std::weak_ptr<Irufemi::GameObject>{};
}

void TutorialDirectorComponent::ValidateCachedReferences() {
    auto isAlive = [](const std::weak_ptr<Irufemi::GameObject>& weakObj) -> bool {
        auto obj = weakObj.lock();
        return obj && !obj->IsDestroyed();
    };

    if (!isAlive(playerObj_)) {
        gravityPlayer_ = nullptr;
        targetingComp_ = nullptr;
        healthComp_ = nullptr;
        railPlayerComp_ = nullptr;
    }
    if (!isAlive(pathMgrObj_)) {
        splineComp_ = nullptr;
    }
    if (!isAlive(playerCartObj_)) {
        playerFollower_ = nullptr;
    }
    if (!isAlive(debrisMgrObj_)) {
        debrisMgr_ = nullptr;
    }
    if (!isAlive(enemySpawnerObj_)) {
        enemySpawner_ = nullptr;
    }
    if (!isAlive(bossObj_)) {
        bossComp_ = nullptr;
        bossBeam_ = nullptr;
    }
    if (!isAlive(introDirectorObj_)) {
        introDirector_ = nullptr;
    }
    if (!isAlive(spotlightObj_)) {
        spotlight_ = nullptr;
    }
    if (!isAlive(tutorialHudObj_)) {
        tutorialHud_ = nullptr;
    }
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
        gravityPlayer_->SetOnPullSucceededCallback([this](int32_t currentOrbitCount, bool /*wasShieldSteal*/) {
            if (step_ == TutorialStep::Step1_Pull && !hasClearedFirstDebrisFocus_ && currentOrbitCount >= 1) {
                hasClearedFirstDebrisFocus_ = true;
                isSpotlightFocusedOnDebris_ = false;
                if (spotlight_) {
                    spotlight_->ClearFocus(kPullSpotlightFadeSec);
                }
            }
        });

        gravityPlayer_->SetOnThrowStartedCallback([this](int32_t lockCount, int32_t /*throwCount*/) {
            if (step_ == TutorialStep::Step3_MultiLock && lockCount >= kMultiLockMinCount) {
                achievedMultiLockThrow_ = true;
            }
        });
    }

    if (targetingComp_) {
        targetingComp_->SetOnTargetMarkedCallback([this](size_t currentLockCount) {
            if (step_ == TutorialStep::Step3_MultiLock) {
                maxLockObservedInStep3_ = (std::max)(maxLockObservedInStep3_, static_cast<int32_t>(currentLockCount));
            }
        });
    }

    // イントロ演出が無い構成なら即座に Step 1 へ
    if (!introDirector_ || introDirector_->IsActive()) {
        EnterStep(TutorialStep::Step1_Pull);
    }
}

void TutorialDirectorComponent::OnDestroy() {
    // 他オブジェクトが先に破棄されている場合の Use-After-Free を防ぐため、生存確認済み参照のみ操作する
    ValidateCachedReferences();

    // 時間停止が残留しないよう必ず TimeScale を復元（RAII/終了時フェイルセーフ）
    SetTutorialTimePaused(false);
    if (auto engine = GetEngine()) {
        engine->SetTimeScale(1.0f);
    }
    if (spotlight_) {
        spotlight_->ClearFocus(kDestroySpotlightFadeSec);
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
    if (railPlayerComp_) {
        railPlayerComp_->SetInputEnabled(true);
    }
    if (bossBeam_) {
        bossBeam_->ChangeState(nullptr);
    }
    if (bossComp_) {
        bossComp_->SetAIEnabled(true);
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

bool TutorialDirectorComponent::IsShiftInputPressed() const {
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    if (!input) {
        return false;
    }
    return InputHelper::IsActionPressed(input, GameAction::GravityShift) || input->IsKeyPressed(VK_SHIFT) ||
           input->IsKeyPressed(VK_LSHIFT) || input->IsKeyPressed(VK_RSHIFT) || input->IsKeyPressed(VK_SPACE) ||
           input->IsButtonPressed(XINPUT_GAMEPAD_X);
}

Irufemi::Vector3 TutorialDirectorComponent::ResolveEvadeShiftDirection() const {
    auto engine = GetEngine();
    auto input = engine ? engine->GetInputManager() : nullptr;
    Irufemi::Vector3 moveDir = {0.0f, 0.0f, 0.0f};
    if (input) {
        if (input->IsKeyDown('W') || input->IsKeyDown(VK_UP)) {
            moveDir.y += 1.0f;
        }
        if (input->IsKeyDown('S') || input->IsKeyDown(VK_DOWN)) {
            moveDir.y -= 1.0f;
        }
        if (input->IsKeyDown('A') || input->IsKeyDown(VK_LEFT)) {
            moveDir.x -= 1.0f;
        }
        if (input->IsKeyDown('D') || input->IsKeyDown(VK_RIGHT)) {
            moveDir.x += 1.0f;
        }
        float padX = input->GetLeftStickX();
        float padY = input->GetLeftStickY();
        if (std::abs(padX) > kStickDeadZone) {
            moveDir.x += padX;
        }
        if (std::abs(padY) > kStickDeadZone) {
            moveDir.y += padY;
        }
    }

    float len = std::sqrt(moveDir.x * moveDir.x + moveDir.y * moveDir.y);
    if (len > kMinEvadeDirLength) {
        return {moveDir.x / len, moveDir.y / len, 0.0f};
    }

    // 無入力時は画面中央側へ安全に逃げる横方向を選択
    if (auto player = playerObj_.lock()) {
        if (auto t = player->GetTransform()) {
            return (t->GetPosition().x >= 0.0f) ? Irufemi::Vector3{-1.0f, 0.0f, 0.0f}
                                                : Irufemi::Vector3{1.0f, 0.0f, 0.0f};
        }
    }
    return {1.0f, 0.0f, 0.0f};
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
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 04 : 重力捕捉",
                                      L"CALIBRATION OK // 左上 DEBRIS 残量インジケータ同期完了",
                                      L"CALIBRATION COMPLETE");
            tutorialHud_->TriggerStepClearFlash(L"CALIBRATION COMPLETE");
        }
        SoundHelper::Play(GameSE::FcsOnline, kTipSeVolume, kTipSePitch);

        // 左上 DEBRIS ゲージ領域を HUD_PlayerStatusRoot の実座標から動的算出して角丸ハイライト
        if (spotlight_) {
            Irufemi::Vector2 rootPos = kDefaultStatusRootPos;
            if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
                if (auto statusRoot = scene->FindGameObject("HUD_PlayerStatusRoot")) {
                    if (auto t = statusRoot->GetTransform()) {
                        const auto& p = t->GetPosition();
                        rootPos = {p.x, p.y};
                    }
                }
            }
            spotlight_->SetOverlayColor(kUiSpotlightOverlayColor);
            spotlight_->SetRingColor(kUiSpotlightRingColor);
            spotlight_->FocusRoundedRectScreen({rootPos.x + kGaugeSpotlightOffsetX, rootPos.y + kDebrisGaugeOffsetY},
                                               kDebrisGaugeSize, kDebrisGaugeCornerRadius, kGaugeSpotlightFadeSec);
        }
        break;
    }

    case TutorialStep::Step2_Single: {
        SetTutorialTimePaused(false);
        if (playerFollower_) {
            playerFollower_->SetSpeedMultiplier(kStep2SpeedMultiplier_);
        }
        if (spotlight_) {
            spotlight_->ClearFocus(kStep2SpotlightFadeSec);
        }
        if (gravityPlayer_) {
            gravityPlayer_->SetPullEnabled(true);
            gravityPlayer_->SetMarkEnabled(true);
            gravityPlayer_->SetThrowEnabled(true);
        }
        stepEnemies_.clear();
        SpawnTutorialEnemy(kStep2EnemyOffset, kStep2EnemyTargetDist);

        if (tutorialHud_) {
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 02 / 04 : 質量投擲",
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
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 02 / 04 : 質量投擲",
                                      L"TARGET DESTROYED // 残骸質量ドロップ確認 — 再回収可能", L"TARGET DESTROYED");
            tutorialHud_->TriggerStepClearFlash(L"TARGET DESTROYED");
        }
        SoundHelper::Play(GameSE::HudSnap, kTipSeVolume, kTipSePitch);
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
        EnsureDebrisAvailable(kStep3MinDebrisStock);

        // V字3機編隊を前方60mに配置（攻撃なし）
        stepEnemies_.clear();
        SpawnTutorialEnemy(kStep3LeaderOffset, kStep3LeaderTargetDist);
        SpawnTutorialEnemy(kStep3LeftWingOffset, kStep3WingTargetDist);
        SpawnTutorialEnemy(kStep3RightWingOffset, kStep3WingTargetDist);

        if (tutorialHud_) {
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 03 / 04 : マルチロック一斉掃射",
                                      L"[右クリック / RB] で複数ロック → [左クリック / RT] 一斉投擲",
                                      L"TARGET STATUS : V字編隊を撃破（残り 3 機）");
        }
        break;
    }

    case TutorialStep::Step4_BeamEvade: {
        SetTutorialTimePaused(false);
        hasFiredTutorialBeam_ = false;
        hasPausedForBeamEvade_ = false;
        hasEvadedTutorialBeam_ = false;
        postEvadeTimer_ = 0.0f;

        if (playerFollower_) {
            playerFollower_->SetSpeedMultiplier(kStep4SpeedMultiplier_);
        }
        if (spotlight_) {
            spotlight_->ClearFocus(kStepTransitionSpotlightFadeSec);
        }

        // ビーム射線ロックまで自機の移動・攻撃入力を一時ロックし、発射直前の回避体験を確実に演出
        if (railPlayerComp_) {
            railPlayerComp_->SetInputEnabled(false);
        }
        if (gravityPlayer_) {
            gravityPlayer_->SetPullEnabled(false);
            gravityPlayer_->SetMarkEnabled(false);
            gravityPlayer_->SetThrowEnabled(false);
        }

        // ボスをビーム演出専用モードで前方へ出現させる（自律弾幕・ドローン等は抑止）
        if (auto boss = bossObj_.lock()) {
            if (bossComp_) {
                bossComp_->SetAIEnabled(false);
                bossComp_->CleanupSubEntities();
            }
            if (bossBeam_) {
                bossBeam_->ChangeState(nullptr);
            }
            boss->SetActive(true);
        }

        if (tutorialHud_) {
            tutorialHud_->SetVisible(true);
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 04 / 04 : グラビティ・シフト",
                                      L"WARNING // ボス高出力ビーム照射を検知 — 発射直前を待て",
                                      L"EVASION STANDBY : 回避シークエンス待機中");
        }
        SoundHelper::Play(GameSE::FcsOnline, kStep4IntroSeVolume, kStep4IntroSePitch);
        break;
    }

    case TutorialStep::Step4_ShiftTip: {
        // ビーム演出終了：ボスを退場させ、操作権限を完全復帰したうえで左上 SHIFT ゲージをハイライト解説
        if (bossBeam_) {
            bossBeam_->ChangeState(nullptr);
        }
        if (auto boss = bossObj_.lock()) {
            boss->SetActive(false);
        }
        if (railPlayerComp_) {
            railPlayerComp_->SetInputEnabled(true);
        }
        if (gravityPlayer_) {
            gravityPlayer_->SetPullEnabled(true);
            gravityPlayer_->SetMarkEnabled(true);
            gravityPlayer_->SetThrowEnabled(true);
        }

        SetTutorialTimePaused(true);
        if (tutorialHud_) {
            tutorialHud_->SetVisible(true);
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 04 / 04 : グラビティ・シフト",
                                      L"SHIFT CALIBRATION OK // 短時間無敵＆左上ゲージ回復で再発動可能",
                                      L"EVASION COMPLETE");
            tutorialHud_->TriggerStepClearFlash(L"EVASION COMPLETE");
        }
        SoundHelper::Play(GameSE::FcsOnline, kTipSeVolume, kTipSePitch);

        // 左上 SHIFT クールダウンゲージ領域（kShiftRowY = 55.0f）を角丸ハイライト
        if (spotlight_) {
            Irufemi::Vector2 rootPos = kDefaultStatusRootPos;
            if (auto scene = gameObject_ ? gameObject_->GetScene() : nullptr) {
                if (auto statusRoot = scene->FindGameObject("HUD_PlayerStatusRoot")) {
                    if (auto t = statusRoot->GetTransform()) {
                        const auto& p = t->GetPosition();
                        rootPos = {p.x, p.y};
                    }
                }
            }
            spotlight_->SetOverlayColor(kUiSpotlightOverlayColor);
            spotlight_->SetRingColor(kUiSpotlightRingColor);
            spotlight_->FocusRoundedRectScreen({rootPos.x + kGaugeSpotlightOffsetX, rootPos.y + kShiftGaugeOffsetY},
                                               kShiftGaugeSize, kShiftGaugeCornerRadius, kGaugeSpotlightFadeSec);
        }
        break;
    }

    case TutorialStep::Completed: {
        SetTutorialTimePaused(false);
        if (spotlight_) {
            spotlight_->ClearFocus(kStepTransitionSpotlightFadeSec);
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
                                          kCompletedBannerColor, kCompletedBannerDurationSec);
        }
        SoundHelper::Play(GameSE::RankStamp, kCompletedSeVolume, 1.0f);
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
        .WithCombatDuration(kTutorialEnemyCombatDurationSec)
        .WithShootInterval(kTutorialEnemyShootIntervalSec)
        .WithBulletSpeed(kTutorialEnemyBulletSpeed)
        .WithSpeed(kTutorialEnemyMoveSpeed)
        .WithBehaviorType(EnemyBehaviorType::StandardGunner);

    if (splineComp_ && playerFollower_) {
        builder.WithRailTrackingParams(splineComp_, playerFollower_, targetDist + kTutorialEnemyApproachOffsetDist,
                                       targetDist, formationOffset);
    }

    if (Irufemi::GameObject* enemyObj = builder.Build({0.0f, 0.0f, 0.0f}, kTutorialEnemySpawnRot, 1.0f)) {
        stepEnemies_.push_back(enemyObj->shared_from_this());
    }
}

int32_t TutorialDirectorComponent::CountAliveTutorialEnemies() const {
    int32_t alive = 0;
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

void TutorialDirectorComponent::EnsureDebrisAvailable(int32_t minStockPlusField) {
    if (!debrisMgr_ || !gravityPlayer_) {
        return;
    }
    if (gravityPlayer_->GetOrbitingDebrisCount() < minStockPlusField) {
        if (auto player = playerObj_.lock()) {
            if (auto pt = player->GetTransform()) {
                PullCandidateInfo existing =
                    debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), kDebrisPullSearchRadius);
                if (!existing.isValid || !existing.isInScreen) {
                    SpawnTutorialAnomalyCluster(kDebrisEnsureSpawnDist);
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
            SoundHelper::Play(GameSE::MenuDecide, kSkipSeVolume, 1.0f);
            TransitionToInGame();
        }
    } else if (skipHoldTimer_ > 0.0f) {
        skipHoldTimer_ = (std::max)(0.0f, skipHoldTimer_ - dt * kSkipDecayRate);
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
        spotlight_->ClearFocus(kSkipSpotlightFadeSec);
    }
    if (tutorialHud_) {
        tutorialHud_->SetPromptBlink(false);
    }
    if (auto engine = GetEngine()) {
        if (auto sm = engine->GetSceneManager()) {
            sm->TransitionTo(std::string(GameScenes::InGame), Irufemi::SceneTransition::Type::Fade,
                             kInGameTransitionFadeSec);
        }
    }
}

void TutorialDirectorComponent::Update() {
    ValidateCachedReferences();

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
        int32_t currentCount = gravityPlayer_ ? gravityPlayer_->GetOrbitingDebrisCount() : 0;

        // 初回フォーカスによるインタラクティブ・ポーズ中：最小表示時間後に [E / LT] 1押しで即再開＆引き寄せ発動
        if (isTimePausedByTutorial_ && !hasClearedFirstDebrisFocus_) {
            if (pauseElapsedTimer_ >= kMinPromptDisplaySec_) {
                if (!hasShownContinuePrompt_ && tutorialHud_) {
                    tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 04 : 重力捕捉",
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
                        spotlight_->ClearFocus(kPullSpotlightFadeSec);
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
            SpawnTutorialAnomalyCluster(kStep1InitialClusterDist);
            break; // 次フレームの描画位置確定後にスポットライト停止へ移行
        }

        // 実際の引き寄せ処理と100%同一のSSOT選定関数を参照し、強調対象と吸われる瓦礫のズレを根絶
        if (debrisMgr_) {
            if (auto player = playerObj_.lock()) {
                if (auto pt = player->GetTransform()) {
                    PullCandidateInfo candidate =
                        debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), kDebrisPullSearchRadius);

                    // 通り過ぎて視界内に瓦礫が無くなった場合のみ、前方に新しい破片群を配置
                    if (!candidate.isValid || !candidate.isInScreen) {
                        debrisRefillTimer_ += realDt;
                        if (debrisRefillTimer_ >= kStep1DebrisRefillIntervalSec) {
                            debrisRefillTimer_ = 0.0f;
                            SpawnTutorialAnomalyCluster(kStep1RefillClusterDist);
                            candidate =
                                debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), kDebrisPullSearchRadius);
                        }
                    } else {
                        debrisRefillTimer_ = 0.0f;
                    }

                    // 初回1個目が視界に入った瞬間、時間を完全停止してSDFスポットライト＆HUDで注目誘導
                    if (!hasClearedFirstDebrisFocus_ && spotlight_ && candidate.isValid && candidate.isInScreen) {
                        spotlight_->SetOverlayColor(kWorldSpotlightOverlayColor);
                        spotlight_->SetRingColor(kWorldSpotlightRingColor);
                        spotlight_->FocusWorldPosition(candidate.worldPos, kWorldSpotlightRadius,
                                                       kWorldSpotlightFadeSec);
                        isSpotlightFocusedOnDebris_ = true;
                        if (tutorialHud_) {
                            tutorialHud_->SetVisible(true);
                            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 04 : 重力捕捉",
                                                      L"[E / LT] 浮遊質量（瓦礫）を 3個 回収せよ",
                                                      L"浮遊質量を捕捉して回収せよ");
                        }
                        SoundHelper::Play(GameSE::FcsOnline, kWorldFocusSeVolume, 1.0f);
                        SetTutorialTimePaused(true);
                        break;
                    }
                }
            }
        }

        // 進捗表示更新
        if (tutorialHud_) {
            int32_t clamped = (std::min)(currentCount, kStep1TargetDebrisCount);
            std::wstring bars;
            for (int32_t i = 0; i < kStep1TargetDebrisCount; ++i) {
                bars += (i < clamped) ? L"■ " : L"□ ";
            }
            tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 04 : 重力捕捉",
                                      L"[E / LT] 浮遊質量（瓦礫）を 3個 回収せよ",
                                      L"PROGRESS  [ " + bars + L"]  " + std::to_wstring(clamped) + L" / " +
                                          std::to_wstring(kStep1TargetDebrisCount));
        }

        if (currentCount >= kStep1TargetDebrisCount) {
            EnterStep(TutorialStep::Step1_GaugeTip);
        }
        break;
    }

    case TutorialStep::Step1_GaugeTip: {
        // 最小表示時間経過後、決定キーまたは [E / LT] が押されるまで表示を維持
        if (pauseElapsedTimer_ >= kMinPromptDisplaySec_) {
            if (!hasShownContinuePrompt_ && tutorialHud_) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 01 / 04 : 重力捕捉",
                                          L"CALIBRATION OK // 左上 DEBRIS 残量インジケータ同期完了",
                                          L">> PRESS [SPACE / ENTER / A] 次へ進む <<");
                tutorialHud_->SetPromptBlink(true);
                hasShownContinuePrompt_ = true;
            }
            if (IsContinueInputPressed() || IsPullInputPressed()) {
                SoundHelper::Play(GameSE::MenuDecide, kContinueSeVolume, kContinueSePitch);
                EnterStep(TutorialStep::Step2_Single);
            }
        }
        break;
    }

    case TutorialStep::Step2_Single: {
        // 弾切れで詰まないように適宜前方へ瓦礫を供給
        debrisRefillTimer_ += realDt;
        if (debrisRefillTimer_ >= kCombatDebrisRefillIntervalSec) {
            debrisRefillTimer_ = 0.0f;
            EnsureDebrisAvailable(kStep2MinDebrisStock);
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
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 02 / 04 : 質量投擲",
                                          L"TARGET DESTROYED // 残骸質量ドロップ確認 — 再回収可能",
                                          L">> PRESS [SPACE / ENTER / A] 次へ進む <<");
                tutorialHud_->SetPromptBlink(true);
                hasShownContinuePrompt_ = true;
            }
            if (IsContinueInputPressed()) {
                SoundHelper::Play(GameSE::MenuDecide, kContinueSeVolume, kContinueSePitch);
                EnterStep(TutorialStep::Step3_MultiLock);
            }
        }
        break;
    }

    case TutorialStep::Step3_MultiLock: {
        debrisRefillTimer_ += realDt;
        if (debrisRefillTimer_ >= kCombatDebrisRefillIntervalSec) {
            debrisRefillTimer_ = 0.0f;
            EnsureDebrisAvailable(kStep3MinDebrisStock);
        }

        int32_t alive = CountAliveTutorialEnemies();
        size_t lockCount = targetingComp_ ? targetingComp_->GetQueuedTargets().size() : 0;

        if (tutorialHud_) {
            if (lockCount >= static_cast<size_t>(kMultiLockMinCount)) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 03 / 04 : マルチロック一斉掃射",
                                          L"マルチロック捕捉中 — [左クリック / RT] で一斉投擲",
                                          L"LOCKED: " + std::to_wstring(lockCount) + L"  /  残り " +
                                              std::to_wstring(alive) + L" 機");
            } else {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 03 / 04 : マルチロック一斉掃射",
                                          L"[右クリック / RB] で複数ロック → [左クリック / RT] 一斉投擲",
                                          L"TARGET STATUS : V字編隊を撃破（残り " + std::to_wstring(alive) + L" 機）");
            }
        }

        if (AreAllTutorialEnemiesDefeated()) {
            EnterStep(TutorialStep::Step4_BeamEvade);
        }
        break;
    }

    case TutorialStep::Step4_BeamEvade: {
        // ボス・ビームが存在しない例外シーン用フォールバック：操作解放し、シフト1回でクリア
        if (bossObj_.expired() || !bossBeam_) {
            if (railPlayerComp_) {
                railPlayerComp_->SetInputEnabled(true);
                if (railPlayerComp_->IsGravityShifting()) {
                    EnterStep(TutorialStep::Step4_ShiftTip);
                }
            }
            break;
        }

        // 1. ボス出現直後にビームチャージ＆AOE予兆を開始
        if (!hasFiredTutorialBeam_) {
            if (stepTimer_ >= kStep4BeamDelaySec_) {
                Irufemi::Vector3 startPos = bossBeam_->GetCurrentMuzzlePosition();
                Irufemi::Vector3 targetPos = startPos + kFallbackBeamTargetOffset;
                if (auto player = playerObj_.lock()) {
                    if (auto pt = player->GetTransform()) {
                        targetPos = pt->GetWorldPosition();
                    }
                }
                bossBeam_->Fire(startPos, targetPos);
                hasFiredTutorialBeam_ = true;
            }
            break;
        }

        // 2. ダメージ判定（発射）の直前（残り 0.10秒）のギリギリ瞬間に時間停止し、グラビティ・シフト回避を案内
        const float chargeRemaining = bossBeam_->GetChargeTimeRemaining();
        if (!hasPausedForBeamEvade_ && bossBeam_->IsAimLocked() && chargeRemaining >= 0.0f &&
            chargeRemaining <= kStep4BeamPauseLeadSec_) {
            hasPausedForBeamEvade_ = true;
            SetTutorialTimePaused(true);
            if (tutorialHud_) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 04 / 04 : グラビティ・シフト",
                                          L"[移動 + Shift / Space / X] 重力スライドでビームを回避せよ！",
                                          L">> PRESS [Shift / Space / X] ビームを回避して再開 <<");
                tutorialHud_->SetPromptBlink(true);
            }
            SoundHelper::Play(GameSE::FcsOnline, kBeamEvadePromptSeVolume, kBeamEvadePromptSePitch);
            break;
        }

        // フレームスパイク等でポーズウィンドウを逃しビームが終了してしまった場合は再発射へ安全復帰（進行不能防止）
        if (!hasPausedForBeamEvade_ && !bossBeam_->IsActive()) {
            hasFiredTutorialBeam_ = false;
            stepTimer_ = 0.0f;
            break;
        }

        // 3. 時間停止中：Shift / Space / X の1押しで即座に再開＋操作解放＋グラビティ・シフト発動
        if (isTimePausedByTutorial_ && hasPausedForBeamEvade_ && !hasEvadedTutorialBeam_) {
            if (pauseElapsedTimer_ >= kStep4EvadeMinPauseSec_ && IsShiftInputPressed()) {
                const Irufemi::Vector3 evadeDir = ResolveEvadeShiftDirection();
                SetTutorialTimePaused(false);
                hasEvadedTutorialBeam_ = true;
                postEvadeTimer_ = 0.0f;

                if (tutorialHud_) {
                    tutorialHud_->SetPromptBlink(false);
                    tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 04 / 04 : グラビティ・シフト",
                                              L"EVASION ACTIVE // 重力スライド回避発動！", L"BEAM EVADED");
                }
                if (railPlayerComp_) {
                    railPlayerComp_->SetInputEnabled(true);
                    railPlayerComp_->ExecuteGravityShift(evadeDir);
                }
            }
            break;
        }

        // 4. 回避後、極太ビーム照射が完了したら SHIFT ゲージ解説ステップへ
        if (hasEvadedTutorialBeam_) {
            postEvadeTimer_ += realDt;
            if (!bossBeam_->IsActive() && postEvadeTimer_ >= kStep4PostEvadeWaitSec_) {
                EnterStep(TutorialStep::Step4_ShiftTip);
            }
        }
        break;
    }

    case TutorialStep::Step4_ShiftTip: {
        if (pauseElapsedTimer_ >= kMinPromptDisplaySec_) {
            if (!hasShownContinuePrompt_ && tutorialHud_) {
                tutorialHud_->SetStepInfo(L"// FCS CALIBRATION 04 / 04 : グラビティ・シフト",
                                          L"SHIFT CALIBRATION OK // 短時間無敵＆左上ゲージ回復で再発動可能",
                                          L">> PRESS [SPACE / ENTER / A] 次へ進む <<");
                tutorialHud_->SetPromptBlink(true);
                hasShownContinuePrompt_ = true;
            }
            if (IsContinueInputPressed() || IsShiftInputPressed()) {
                SoundHelper::Play(GameSE::MenuDecide, kContinueSeVolume, kContinueSePitch);
                EnterStep(TutorialStep::Completed);
            }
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
