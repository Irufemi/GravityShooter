#include "Scenes/InGame/GameScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Irufemi.h"

// ECSコンポーネントのインクルード
#include "Framework/GameObject/GameObject.h"
#include "Combat/ScoreManagerComponent.h"
#include "Combat/EnemyBulletManagerComponent.h"
#include "UI/ScoreHUDComponent.h"
#include "UI/ControlGuideHUDComponent.h"
#include "UI/DebrisPullHintUIComponent.h"
#include "UI/BossStatusHUDComponent.h"
#include "Renderer/Font/FontManager.h"
#include "Core/System/IrufemiEngine.h"

GameScene::~GameScene() = default;

// 初期化
void GameScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);

    // スコア管理、敵弾プール管理、およびHUDコンポーネントを確実にプロビジョニング
    ScoreManagerComponent::GetOrCreate(this);
    EnemyBulletManagerComponent::GetOrCreate(this);
    ScoreHUDComponent::GetOrCreate(this);
    ControlGuideHUDComponent::GetOrCreate(this);
    DebrisPullHintUIComponent::GetOrCreate(this);
    BossStatusHUDComponent::GetOrCreate(this);

    // インゲーム・HUD・リザルトで使われる全フォントグリフをロード画面中に同期先行ウォームアップ
    // （初出現文字によるMSDF生成＆GPUアトラス転送のヒッチを完全根絶）
    if (engine) {
        if (auto fm = engine->GetFontManager()) {
            const std::string hudFontId = "NotoSansJP-Bold";
            const std::string resultFontId = "toro_glitch";

            // 1. 操作ガイドHUD（日本語・記号）- NotoSansJP（非同期並列プリキャッシュ）
            fm->PrecacheText(hudFontId, L"// FCS CONTROLS: 操作システム");
            fm->PrecacheText(hudFontId,
                             L"[E / LT] ガレキ引寄    [右クリック / RB] ロックオン    [左クリック / RT] 一斉射撃");
            fm->PrecacheText(hudFontId,
                             L"[R / B]  ロック解除    [WASD / Lスティック] 機体移動    [ESC / START] ポーズ");

            // 2. スコアHUD & ポップアップ & プレイヤーHUD & ボス戦センターバナー - NotoSansJP
            fm->PrecacheText(hudFontId, L"// DATA: SCORE 0123456789 KILLS: +pts CHAIN x HIT!!");
            fm->PrecacheText(hudFontId, L"// HULL INTEGRITY DEBRIS % (0123456789/10)");
            fm->PrecacheText(hudFontId, L"// SINGULARITY CORE : SHIELD ACTIVE CORE EXPOSED VULNERABLE HP [STRIP TO]");
            fm->PrecacheText(hudFontId,
                             L"WARNING // BOSS APPROACHING GRAVITY SINGULARITY DETECTED — STRIP ITS SHIELD!");
            fm->PrecacheText(hudFontId, L"SHIELD BREAK! CORE EXPOSED - ATTACK NOW! TARGET ESCAPING 30 SECONDS LEFT");
            fm->PrecacheText(hudFontId, L"CRITICAL // FINAL 10 SECONDS! ESCAPE BOUNDARY! MISSION FAILED LOST...");

            // 3. リザルト画面 & ゲームオーバー - toro_glitch
            fm->PrecacheText(resultFontId,
                             L"STAGE CLEAR GAME OVER Press SPACE to Return MISSION RESULT FINAL EVALUATION");
            fm->PrecacheText(resultFontId, L"RANK: S A B C D [SYS: ONLINE]");
            fm->PrecacheText(
                resultFontId,
                L"[01] TOTAL SCORE [02] ENEMIES DESTROYED [03] DEBRIS SHATTERED [04] MAX COMBO [05] CLEAR TIME");
            fm->PrecacheText(resultFontId, L"0123456789:.,/%+-");
        }
    }

    // JSONからのロードは SceneManager が自動で行うため、ここでは手動で呼ばない
}

// 更新
void GameScene::Update() {
    Irufemi::BaseScene::Update(); // これにより GameObject 群の Update が呼ばれる
}

void GameScene::Draw() {
    Irufemi::BaseScene::Draw(); // これにより GameObject 群の Draw が呼ばれる
}

bool GameScene::IsHUDCurrentlyActive() {
    if (auto hudCanvas = FindGameObject("HUDCanvas")) {
        return hudCanvas->GetIsActive();
    }
    if (auto hud = FindGameObject("HUD")) {
        return hud->GetIsActive();
    }
    if (auto reticle = FindGameObject("Reticle")) {
        if (reticle->GetIsActive()) {
            return true;
        }
    }
    if (auto scoreText = FindGameObject("HUD_ScoreText")) {
        if (scoreText->GetIsActive()) {
            return true;
        }
    }
    return false;
}

void GameScene::OnSuspend() {
    Irufemi::BaseScene::OnSuspend();
    wasHudActiveBeforeSuspend_ = IsHUDCurrentlyActive();
    SetHUDActive(false); // ポーズ中・オーバーレイ表示中は自機レティクル等のHUDを確実に非表示化

    // SystemOverlay 最前面のチュートリアルHUD・スポットライト暗転がポーズ画面に被らないよう退避・非表示化
    if (auto tutHud = FindGameObject("HUD_TutorialContainer")) {
        wasTutorialHudActiveBeforeSuspend_ = tutHud->GetIsActive();
        tutHud->SetActive(false);
    } else {
        wasTutorialHudActiveBeforeSuspend_ = false;
    }
    if (auto spotlight = FindGameObject("UI_SpotlightFocusOverlay")) {
        wasSpotlightActiveBeforeSuspend_ = spotlight->GetIsActive();
        spotlight->SetActive(false);
    } else {
        wasSpotlightActiveBeforeSuspend_ = false;
    }
}

void GameScene::OnResume() {
    Irufemi::BaseScene::OnResume();
    if (wasHudActiveBeforeSuspend_) {
        SetHUDActive(true); // サスペンド前に表示中だった場合のみHUDを再表示（イントロ中・演出中の誤表示防止）
    }

    if (wasTutorialHudActiveBeforeSuspend_) {
        if (auto tutHud = FindGameObject("HUD_TutorialContainer")) {
            tutHud->SetActive(true);
        }
    }
    if (wasSpotlightActiveBeforeSuspend_) {
        if (auto spotlight = FindGameObject("UI_SpotlightFocusOverlay")) {
            spotlight->SetActive(true);
        }
    }
}

void GameScene::SetHUDActive(bool active) {
    SetHUDActiveForScene(this, active);
}

void GameScene::SetHUDActiveForScene(Irufemi::BaseScene* scene, bool active) {
    if (!scene) {
        return;
    }

    // 親キャンバスが存在する場合は一括で切り替え（開放閉鎖原則 OCP）
    if (auto hudCanvas = scene->FindGameObject("HUDCanvas")) {
        hudCanvas->SetActive(active);
        return;
    }
    if (auto hud = scene->FindGameObject("HUD")) {
        hud->SetActive(active);
        return;
    }

    // フォールバック: 個別HUDオブジェクトの制御
    if (auto reticle = scene->FindGameObject("Reticle")) {
        reticle->SetActive(active);
    }
    if (auto lockon = scene->FindGameObject("LockonMarkerUI")) {
        lockon->SetActive(active);
    }
    const char* kHudObjects[] = {"HUD_ScoreHeader",      "HUD_ScoreText",        "HUD_KillsText",
                                 "HUD_HitPopText",       "HUD_HitPopScore",      "HUD_ControlGuideContainer",
                                 "HUD_DebrisPullHint",   "HUD_PlayerStatusRoot", "HUD_CenterBanner",
                                 "HUD_CenterSubBanner"};
    for (const char* name : kHudObjects) {
        if (auto obj = scene->FindGameObject(name)) {
            obj->SetActive(active);
        }
    }
    if (!active) {
        if (auto bossHud = scene->FindGameObject("HUD_BossStatusRoot")) {
            bossHud->SetActive(false);
        }
    }
}
