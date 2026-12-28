#include "UI/ScoreHUDComponent.h"
#include <cstdint>
#include "Combat/ScoreManagerComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include <cmath>
#include <iomanip>
#include <sstream>
#include <algorithm>

namespace {
// --- 1. 画面右上固定HUD ---
constexpr float kHudRightMarginX = 40.0f;
constexpr float kScoreHeaderPosY = 22.0f;
constexpr float kScoreTextPosY = 44.0f;
constexpr float kKillsTextPosY = 68.0f;
constexpr float kFallbackHudRightPosX = 1240.0f;
constexpr int32_t kHudTextSortingOrder = 10;
constexpr float kScoreHeaderFontScale = 12.0f;
constexpr float kScoreFontScale = 22.0f;
constexpr float kKillsFontScale = 14.0f;
const Irufemi::Vector4 kScoreHeaderColor = {0.35f, 0.75f, 1.0f, 0.5f};
const Irufemi::Vector4 kScoreTextColor = {1.0f, 1.0f, 1.0f, 0.95f};
const Irufemi::Vector4 kKillsTextColor = {0.4f, 0.85f, 1.0f, 0.75f};
constexpr float kScoreRollSpeed = 12.0f;
constexpr int32_t kScoreDigitWidth = 8;
constexpr int32_t kKillsDigitWidth = 2;

// --- 2. 照準周辺ポップアップ ---
constexpr int32_t kPopupSortingOrder = 30;
constexpr float kPopupDefaultFontScale = 20.0f;
constexpr float kPopupScoreInitialFontScale = 16.0f;
const Irufemi::Vector4 kPopupInitialColor = {1.0f, 0.9f, 0.3f, 1.0f};
const Irufemi::Vector4 kWhiteColor = {1.0f, 1.0f, 1.0f, 1.0f};

const Irufemi::Vector2 kFallbackScreenCenter = {640.0f, 360.0f};
constexpr float kPopupFadeDuration = 0.85f;
constexpr float kPopupAlphaMultiplier = 1.5f;
constexpr float kPopupFloatDistanceY = 16.0f;
constexpr float kPopupOffsetX = 36.0f;
constexpr float kPopupOffsetY = 10.0f;
constexpr float kPopupScoreOffsetY = 22.0f;

constexpr float kPopupDamageFontScale = 21.0f;
constexpr float kPopupNoDebrisFontScale = 19.0f;
constexpr float kPopupMultiKillMaxFontScale = 24.0f;
constexpr float kPopupMultiKillMidFontScale = 22.0f;
constexpr float kPopupSingleKillFontScale = 17.0f;
constexpr float kPopupScoreDefaultFontScale = 15.0f;
constexpr float kPopupHintFontScale = 14.0f;
constexpr float kPopupMultiKillScoreFontScale = 17.0f;

constexpr int32_t kMultiKillMaxCount = 5;
constexpr int32_t kMultiKillMidCount = 3;
constexpr int32_t kDoubleKillCount = 2;

const Irufemi::Vector3 kGuardTextRgb = {0.3f, 0.9f, 1.0f};
const Irufemi::Vector3 kGuardScoreRgb = {0.8f, 1.0f, 1.0f};
const Irufemi::Vector3 kDamageTextRgb = {1.0f, 0.25f, 0.25f};
const Irufemi::Vector3 kDamageScoreRgb = {1.0f, 0.4f, 0.4f};
const Irufemi::Vector3 kNoDebrisTextRgb = {1.0f, 0.35f, 0.2f};
const Irufemi::Vector3 kNoDebrisHintRgb = {1.0f, 0.9f, 0.5f};
const Irufemi::Vector3 kMaxStockTextRgb = {0.3f, 1.0f, 0.7f};
const Irufemi::Vector3 kMultiKillMaxRgb = {1.0f, 0.25f, 0.55f};
const Irufemi::Vector3 kMultiKillMidRgb = {1.0f, 0.85f, 0.2f};
const Irufemi::Vector3 kDoubleKillRgb = {0.3f, 1.0f, 0.6f};
const Irufemi::Vector3 kSingleKillRgb = {0.3f, 0.85f, 1.0f};

// --- 3. 画面中央バナー通知 ---
constexpr int32_t kCenterBannerSortingOrder = 50;
constexpr float kCenterBannerInitialFontScale = 36.0f;
constexpr float kCenterSubBannerInitialFontScale = 18.0f;
const Irufemi::Vector4 kCenterBannerInitialColor = {1.0f, 0.85f, 0.2f, 1.0f};
constexpr float kCenterBannerDefaultDuration = 1.2f;
constexpr float kCenterBannerAlphaMultiplier = 2.0f;
constexpr float kCenterBannerSnapDuration = 0.20f;
constexpr float kCenterBannerSnapScaleBoost = 0.30f;
constexpr float kCenterBannerPosY = 260.0f;
constexpr float kCenterSubBannerOffsetY = 44.0f;
constexpr float kCenterBannerFontScale = 34.0f;
constexpr float kCenterSubBannerFontScale = 17.0f;
} // namespace

ScoreHUDComponent::ScoreHUDComponent() = default;
ScoreHUDComponent::~ScoreHUDComponent() = default;

void ScoreHUDComponent::Initialize() {
    displayedScore_ = 0.0f;
    popAnimT_ = 0.0f;
    isElementsCreated_ = false;
}

void ScoreHUDComponent::Start() {
    EnsureUIElements();
}

ScoreHUDComponent* ScoreHUDComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }

    // 既存のScoreHUDがあれば再利用し、未生成なら非シリアライズなランタイムHUDとして生成
    if (auto obj = scene->FindGameObject("ScoreHUD")) {
        if (auto comp = obj->GetComponent<ScoreHUDComponent>()) {
            return comp;
        }
    }

    auto hudObj = std::make_shared<Irufemi::GameObject>("ScoreHUD");
    hudObj->SetIsSerializable(false);
    auto comp = hudObj->AddComponent<ScoreHUDComponent>();
    scene->AddGameObject(hudObj);
    comp->Initialize();
    return comp.get();
}

void ScoreHUDComponent::EnsureUIElements() {
    if (isElementsCreated_ || !gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    auto engine = GetEngine();
    const float hudRightX = engine ? (engine->GetGameResolution().x - kHudRightMarginX) : kFallbackHudRightPosX;

    // --- 1. 画面右上固定：トータルスコア ＆ 撃破総数 ---
    scoreHeaderObj_ = std::make_shared<Irufemi::GameObject>("HUD_ScoreHeader");
    scoreHeaderObj_->SetIsSerializable(false);
    scene->AddGameObject(scoreHeaderObj_);
    if (auto t = scoreHeaderObj_->GetTransform()) {
        t->SetPosition({hudRightX, kScoreHeaderPosY, 0.0f});
    }
    scoreHeaderText_ = scoreHeaderObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    scoreHeaderText_->SetFontId("NotoSansJP-Bold");
    scoreHeaderText_->SetAlignment(Irufemi::TextAlignment::Right);
    scoreHeaderText_->SetBaseScale(kScoreHeaderFontScale);
    scoreHeaderText_->SetLayer(Irufemi::UILayer::GameHUD);
    scoreHeaderText_->SetSortingOrder(kHudTextSortingOrder);
    scoreHeaderText_->SetColor(kScoreHeaderColor);
    scoreHeaderText_->SetText(L"// DATA: SCORE");
    scoreHeaderObj_->Initialize();

    scoreObj_ = std::make_shared<Irufemi::GameObject>("HUD_ScoreText");
    scoreObj_->SetIsSerializable(false);
    scene->AddGameObject(scoreObj_);
    if (auto t = scoreObj_->GetTransform()) {
        t->SetPosition({hudRightX, kScoreTextPosY, 0.0f});
    }
    scoreText_ = scoreObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    scoreText_->SetFontId("NotoSansJP-Bold");
    scoreText_->SetAlignment(Irufemi::TextAlignment::Right);
    scoreText_->SetBaseScale(kScoreFontScale);
    scoreText_->SetLayer(Irufemi::UILayer::GameHUD);
    scoreText_->SetSortingOrder(kHudTextSortingOrder);
    scoreText_->SetColor(kScoreTextColor);
    scoreText_->SetText(L"00000000");
    scoreObj_->Initialize();

    killsObj_ = std::make_shared<Irufemi::GameObject>("HUD_KillsText");
    killsObj_->SetIsSerializable(false);
    scene->AddGameObject(killsObj_);
    if (auto t = killsObj_->GetTransform()) {
        t->SetPosition({hudRightX, kKillsTextPosY, 0.0f});
    }
    killsText_ = killsObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    killsText_->SetFontId("NotoSansJP-Bold");
    killsText_->SetAlignment(Irufemi::TextAlignment::Right);
    killsText_->SetBaseScale(kKillsFontScale);
    killsText_->SetLayer(Irufemi::UILayer::GameHUD);
    killsText_->SetSortingOrder(kHudTextSortingOrder);
    killsText_->SetColor(kKillsTextColor);
    killsText_->SetText(L"KILLS: 00");
    killsObj_->Initialize();

    // --- 2. 照準周辺ポップアップ（通常時は非表示） ---
    popObj_ = std::make_shared<Irufemi::GameObject>("HUD_HitPopText");
    popObj_->SetIsSerializable(false);
    scene->AddGameObject(popObj_);
    popText_ = popObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    popText_->SetFontId("NotoSansJP-Bold");
    popText_->SetAlignment(Irufemi::TextAlignment::Left);
    popText_->SetBaseScale(kPopupDefaultFontScale);
    popText_->SetLayer(Irufemi::UILayer::GameHUD);
    popText_->SetSortingOrder(kPopupSortingOrder);
    popText_->SetColor(kPopupInitialColor);
    popText_->SetText(L"");
    popObj_->Initialize();

    popScoreObj_ = std::make_shared<Irufemi::GameObject>("HUD_HitPopScore");
    popScoreObj_->SetIsSerializable(false);
    scene->AddGameObject(popScoreObj_);
    popScoreText_ = popScoreObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    popScoreText_->SetFontId("NotoSansJP-Bold");
    popScoreText_->SetAlignment(Irufemi::TextAlignment::Left);
    popScoreText_->SetBaseScale(kPopupScoreInitialFontScale);
    popScoreText_->SetLayer(Irufemi::UILayer::GameHUD);
    popScoreText_->SetSortingOrder(kPopupSortingOrder);
    popScoreText_->SetColor(kWhiteColor);
    popScoreText_->SetText(L"");
    popScoreObj_->Initialize();

    // 画面中央：特大バナー通知（SHIELD BREAK! 等）
    centerBannerObj_ = std::make_shared<Irufemi::GameObject>("HUD_CenterBanner");
    centerBannerObj_->SetIsSerializable(false);
    scene->AddGameObject(centerBannerObj_);
    centerBannerText_ = centerBannerObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    centerBannerText_->SetFontId("NotoSansJP-Bold");
    centerBannerText_->SetAlignment(Irufemi::TextAlignment::Center);
    centerBannerText_->SetBaseScale(kCenterBannerInitialFontScale);
    centerBannerText_->SetLayer(Irufemi::UILayer::GameHUD);
    centerBannerText_->SetSortingOrder(kCenterBannerSortingOrder);
    centerBannerText_->SetColor(kCenterBannerInitialColor);
    centerBannerText_->SetText(L"");
    centerBannerObj_->Initialize();

    centerSubBannerObj_ = std::make_shared<Irufemi::GameObject>("HUD_CenterSubBanner");
    centerSubBannerObj_->SetIsSerializable(false);
    scene->AddGameObject(centerSubBannerObj_);
    centerSubBannerText_ = centerSubBannerObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    centerSubBannerText_->SetFontId("NotoSansJP-Bold");
    centerSubBannerText_->SetAlignment(Irufemi::TextAlignment::Center);
    centerSubBannerText_->SetBaseScale(kCenterSubBannerInitialFontScale);
    centerSubBannerText_->SetLayer(Irufemi::UILayer::GameHUD);
    centerSubBannerText_->SetSortingOrder(kCenterBannerSortingOrder);
    centerSubBannerText_->SetColor(kWhiteColor);
    centerSubBannerText_->SetText(L"");
    centerSubBannerObj_->Initialize();

    isElementsCreated_ = true;
}

void ScoreHUDComponent::Update() {
    EnsureUIElements();

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    // ポーズ画面（PauseScene）など別シーンが前面にある場合はHUDを非表示化
    bool isCurrentSceneActive = true;
    if (auto sm = engine->GetSceneManager()) {
        if (gameObject_ && gameObject_->GetScene()) {
            isCurrentSceneActive = (sm->GetCurrentScene() == gameObject_->GetScene());
        }
    }

    auto setAllActive = [this](bool active) {
        if (scoreHeaderObj_) {
            scoreHeaderObj_->SetIsActive(active);
        }
        if (scoreObj_) {
            scoreObj_->SetIsActive(active);
        }
        if (killsObj_) {
            killsObj_->SetIsActive(active);
        }
        if (popObj_) {
            popObj_->SetIsActive(active);
        }
        if (popScoreObj_) {
            popScoreObj_->SetIsActive(active);
        }
        if (centerBannerObj_) {
            centerBannerObj_->SetIsActive(active);
        }
        if (centerSubBannerObj_) {
            centerSubBannerObj_->SetIsActive(active);
        }
    };

    if (!isCurrentSceneActive) {
        setAllActive(false);
        return;
    } else {
        setAllActive(true);
    }

    // 画面解像度・リサイズに追従して右上HUDを右端基準で配置
    const float hudRightX = engine->GetGameResolution().x - kHudRightMarginX;
    if (scoreHeaderObj_ && scoreHeaderObj_->GetTransform()) {
        scoreHeaderObj_->GetTransform()->SetPosition({hudRightX, kScoreHeaderPosY, 0.0f});
    }
    if (scoreObj_ && scoreObj_->GetTransform()) {
        scoreObj_->GetTransform()->SetPosition({hudRightX, kScoreTextPosY, 0.0f});
    }
    if (killsObj_ && killsObj_->GetTransform()) {
        killsObj_->GetTransform()->SetPosition({hudRightX, kKillsTextPosY, 0.0f});
    }

    float dt = engine->GetGameDeltaTime();
    if (dt <= 0.0f) {
        return;
    }

    auto scoreMgr = ScoreManagerComponent::GetInstance();
    if (!scoreMgr) {
        return;
    }

    // --- A. 右上スコアの更新 (Rolling Digits: パラパラ回転補間) ---
    float targetScore = static_cast<float>(scoreMgr->GetCurrentScore());
    displayedScore_ = std::lerp(displayedScore_, targetScore, std::clamp(dt * kScoreRollSpeed, 0.0f, 1.0f));
    int32_t scoreToShow = static_cast<int32_t>(std::round(displayedScore_));

    std::ostringstream ss;
    ss << std::setw(kScoreDigitWidth) << std::setfill('0') << scoreToShow;
    std::string scoreStr = ss.str();
    std::wstring wScoreStr(scoreStr.begin(), scoreStr.end());
    if (scoreText_) {
        scoreText_->SetText(wScoreStr);
    }

    // 撃破総数をゼロ埋め2桁でフォーマットして更新
    if (killsText_) {
        int32_t kills = scoreMgr->GetTotalKills();
        std::ostringstream kss;
        kss << "KILLS: " << std::setw(kKillsDigitWidth) << std::setfill('0') << kills;
        std::string kStr = kss.str();
        std::wstring wkStr(kStr.begin(), kStr.end());
        killsText_->SetText(wkStr);
    }

    // --- B. 戦闘ポップアップ演出（レティクル位置の取得と動的ポップ） ---
    const auto& popup = scoreMgr->GetPopupData();

    if (popup.remainingDisplayTime > 0.0f && popup.type != CombatPopupType::None) {
        // 仮想カーソル（照準）の現在座標を取得
        Irufemi::Vector2 cursorPos = engine ? engine->GetGameResolution() * 0.5f : kFallbackScreenCenter;
        if (auto inputManager = engine ? engine->GetInputManager() : nullptr) {
            cursorPos = inputManager->GetVirtualCursorPosition();
        }

        // 残時間に応じたフェードと微小上昇アニメーション
        float ratio = std::clamp(popup.remainingDisplayTime / kPopupFadeDuration, 0.0f, 1.0f);
        float alpha = std::clamp(ratio * kPopupAlphaMultiplier, 0.0f, 1.0f);
        float yFloat = (1.0f - ratio) * kPopupFloatDistanceY; // 上へフワッと16px上昇

        Irufemi::Vector3 basePos = {cursorPos.x + kPopupOffsetX, cursorPos.y + kPopupOffsetY - yFloat, 0.0f};
        if (popObj_ && popObj_->GetTransform()) {
            popObj_->GetTransform()->SetPosition(basePos);
        }
        if (popScoreObj_ && popScoreObj_->GetTransform()) {
            popScoreObj_->GetTransform()->SetPosition({basePos.x, basePos.y + kPopupScoreOffsetY, 0.0f});
        }

        int32_t count = popup.killCount;
        int32_t pts = popup.scoreGained;

        // ポップアップ種別（ガード・被弾・弾切れ・満タン・マルチキル）に応じて文言と色を切り替え
        switch (popup.type) {
        case CombatPopupType::Guard:
            if (popText_) {
                popText_->SetText(L"GUARD!");
                popText_->SetBaseScale(kPopupDefaultFontScale);
                popText_->SetColor({kGuardTextRgb.x, kGuardTextRgb.y, kGuardTextRgb.z, alpha}); // シールドシアン
            }
            if (popScoreText_) {
                popScoreText_->SetText(L"+50 pts");
                popScoreText_->SetBaseScale(kPopupScoreDefaultFontScale);
                popScoreText_->SetColor({kGuardScoreRgb.x, kGuardScoreRgb.y, kGuardScoreRgb.z, alpha});
            }
            break;

        case CombatPopupType::DamagePenalty:
            if (popText_) {
                popText_->SetText(L"DAMAGE!");
                popText_->SetBaseScale(kPopupDamageFontScale);
                popText_->SetColor({kDamageTextRgb.x, kDamageTextRgb.y, kDamageTextRgb.z, alpha}); // 警告レッド
            }
            if (popScoreText_) {
                popScoreText_->SetText(L"-500 pts");
                popScoreText_->SetBaseScale(kPopupScoreDefaultFontScale);
                popScoreText_->SetColor({kDamageScoreRgb.x, kDamageScoreRgb.y, kDamageScoreRgb.z, alpha});
            }
            break;

        case CombatPopupType::NoDebris:
            if (popText_) {
                popText_->SetText(L"NO DEBRIS!");
                popText_->SetBaseScale(kPopupNoDebrisFontScale);
                popText_->SetColor(
                    {kNoDebrisTextRgb.x, kNoDebrisTextRgb.y, kNoDebrisTextRgb.z, alpha}); // オレンジレッド
            }
            if (popScoreText_) {
                popScoreText_->SetText(L"PULL [E / LT]");
                popScoreText_->SetBaseScale(kPopupHintFontScale);
                popScoreText_->SetColor({kNoDebrisHintRgb.x, kNoDebrisHintRgb.y, kNoDebrisHintRgb.z, alpha});
            }
            break;

        case CombatPopupType::MaxStock:
            if (popText_) {
                popText_->SetText(L"MAX STOCK!");
                popText_->SetBaseScale(kPopupDefaultFontScale);
                popText_->SetColor(
                    {kMaxStockTextRgb.x, kMaxStockTextRgb.y, kMaxStockTextRgb.z, alpha}); // ネオングリーン
            }
            if (popScoreText_) {
                popScoreText_->SetText(L"READY TO FIRE");
                popScoreText_->SetBaseScale(kPopupHintFontScale);
                popScoreText_->SetColor({kWhiteColor.x, kWhiteColor.y, kWhiteColor.z, alpha});
            }
            break;

        case CombatPopupType::Kill:
        default:
            if (popText_) {
                if (count >= kMultiKillMaxCount) {
                    popText_->SetText(L"MULTI KILL x5!! (MAX)");
                    popText_->SetBaseScale(kPopupMultiKillMaxFontScale);
                    popText_->SetColor(
                        {kMultiKillMaxRgb.x, kMultiKillMaxRgb.y, kMultiKillMaxRgb.z, alpha}); // ネオンピンク
                } else if (count >= kMultiKillMidCount) {
                    popText_->SetText(L"MULTI KILL x" + std::to_wstring(count) + L"!");
                    popText_->SetBaseScale(kPopupMultiKillMidFontScale);
                    popText_->SetColor({kMultiKillMidRgb.x, kMultiKillMidRgb.y, kMultiKillMidRgb.z, alpha}); // ゴールド
                } else if (count == kDoubleKillCount) {
                    popText_->SetText(L"MULTI KILL x2!");
                    popText_->SetBaseScale(kPopupDefaultFontScale);
                    popText_->SetColor({kDoubleKillRgb.x, kDoubleKillRgb.y, kDoubleKillRgb.z, alpha}); // ネオングリーン
                } else {
                    popText_->SetText(L"HIT!");
                    popText_->SetBaseScale(kPopupSingleKillFontScale);
                    popText_->SetColor({kSingleKillRgb.x, kSingleKillRgb.y, kSingleKillRgb.z, alpha}); // シアン
                }
            }
            if (popScoreText_) {
                std::wstring scorePts = L"+" + std::to_wstring(pts) + L" pts";
                popScoreText_->SetText(scorePts);
                popScoreText_->SetBaseScale((count >= kMultiKillMidCount) ? kPopupMultiKillScoreFontScale
                                                                          : kPopupScoreDefaultFontScale);
                popScoreText_->SetColor({kWhiteColor.x, kWhiteColor.y, kWhiteColor.z, alpha});
            }
            break;
        }
    } else {
        // 表示時間終了時は照準まわりを完全非表示（普段は100%クリアな視界）
        if (popText_) {
            popText_->SetText(L"");
        }
        if (popScoreText_) {
            popScoreText_->SetText(L"");
        }
    }

    // --- C. 画面中央バナー演出（SHIELD BREAK! 等） ---
    const auto& banner = scoreMgr->GetCenterBanner();
    if (banner.remainingDisplayTime > 0.0f && !banner.title.empty()) {
        float maxTime = (banner.maxDisplayTime > 0.0f) ? banner.maxDisplayTime : kCenterBannerDefaultDuration;
        float progress = std::clamp(banner.remainingDisplayTime / maxTime, 0.0f, 1.0f);
        float alpha = std::clamp(progress * kCenterBannerAlphaMultiplier, 0.0f, 1.0f);

        // 出現初期にスケールスナップ (1.30 -> 1.00)
        float snapT =
            1.0f - std::clamp((maxTime - banner.remainingDisplayTime) / kCenterBannerSnapDuration, 0.0f, 1.0f);
        float scaleMultiplier = 1.0f + snapT * kCenterBannerSnapScaleBoost;

        float centerX = engine ? (engine->GetGameResolution().x * 0.5f) : kFallbackScreenCenter.x;
        Irufemi::Vector2 screenCenter = {centerX, kCenterBannerPosY};
        if (centerBannerObj_ && centerBannerObj_->GetTransform()) {
            centerBannerObj_->GetTransform()->SetPosition({screenCenter.x, screenCenter.y, 0.0f});
        }
        if (centerSubBannerObj_ && centerSubBannerObj_->GetTransform()) {
            centerSubBannerObj_->GetTransform()->SetPosition(
                {screenCenter.x, screenCenter.y + kCenterSubBannerOffsetY, 0.0f});
        }

        if (centerBannerText_) {
            centerBannerText_->SetText(banner.title);
            centerBannerText_->SetBaseScale(kCenterBannerFontScale * scaleMultiplier);
            centerBannerText_->SetColor({banner.color.x, banner.color.y, banner.color.z, alpha});
        }

        if (centerSubBannerText_) {
            centerSubBannerText_->SetText(banner.subTitle);
            centerSubBannerText_->SetBaseScale(kCenterSubBannerFontScale);
            centerSubBannerText_->SetColor({kWhiteColor.x, kWhiteColor.y, kWhiteColor.z, alpha});
        }
    } else {
        // 表示時間終了時は中央バナーを空文字にして非表示化
        if (centerBannerText_) {
            centerBannerText_->SetText(L"");
        }
        if (centerSubBannerText_) {
            centerSubBannerText_->SetText(L"");
        }
    }
}
