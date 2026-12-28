#include "Core/ResultManagerComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Scenes/Result/ResultScene.h"
#include "Engine/Irufemi.h"
#include "Audio/AudioManager.h"
#include "UI/UISound.h"
#include "Audio/SoundHelper.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include <algorithm>
#include <array>
#include <cmath>

using namespace Irufemi;

namespace {

// -------------------------------------------------------------------------
// レイアウト・サイズ・Z深度定数
// -------------------------------------------------------------------------
constexpr float kBackdropDepth = 5.0f;
constexpr float kPanelBackplateDepth = 2.0f;
constexpr float kPanelDecorDepth = 1.5f;

constexpr float kReturnTextPosY = 635.0f;
constexpr float kReturnTextScale = 18.0f;
constexpr float kPanelCenterY = 375.0f;
constexpr float kPanelWidth = 620.0f;
constexpr float kPanelHeight = 370.0f;
constexpr float kBorderThickness = 2.0f;
constexpr float kDividerThickness = 1.0f;
constexpr float kDividerMarginX = 40.0f;
constexpr float kHeaderDividerY = -150.0f;
constexpr float kFooterDividerY = 65.0f;

constexpr float kBracketLength = 22.0f;
constexpr float kBracketThickness = 2.0f;
constexpr float kBracketPadding = 6.0f;

constexpr float kHeaderTextScale = 13.0f;
constexpr float kHeaderTextY = -165.0f;
constexpr float kHeaderSideMargin = 25.0f;
constexpr float kHeaderTitleOffsetX = 145.0f;

constexpr float kStatsStartLocalY = -120.0f;
constexpr float kStatsStepLocalY = 35.0f;
constexpr float kStatsSideMargin = 35.0f;
constexpr float kStatsLabelScale = 17.0f;
constexpr float kStatsValueScale = 19.0f;
constexpr float kRankStampPosY = 120.0f;
constexpr float kRankStampBaseScale = 46.0f;
constexpr float kRankStampInitialScaleMultiplier = 2.0f;

// -------------------------------------------------------------------------
// 演出タイミング・アニメーション・ポストプロセス定数
// -------------------------------------------------------------------------
constexpr float kTitleInitialScaleRatio = 1.35f;
constexpr float kTitleScaleSnapOffset = 0.35f;
constexpr float kTitleScaleSnapDuration = 0.40f;
constexpr float kTitleSnapSeThreshold = 0.98f;
constexpr float kEnterFadeDuration = 0.50f;
constexpr float kBackdropMaxAlpha = 0.78f;
constexpr float kMinRecoveryDuration = 0.001f;

constexpr float kGuidePulseSpeed = 4.5f;
constexpr float kGuidePulseMinAlpha = 0.35f;
constexpr float kGuidePulseAlphaRange = 0.65f;

constexpr float kBgmFadeOutDuration = 0.75f;
constexpr float kExitTransitionDuration = 0.8f;

constexpr float kDecorFadeDuration = 0.38f;
constexpr float kTitleSnapPhaseDuration = 0.45f;
constexpr float kStatsRollDuration = 0.90f;
constexpr float kStatsRowFadeWindow = 0.20f;
constexpr float kStatsRollPhaseDuration = 1.00f;
constexpr float kPreStampDelayDuration = 0.15f;
constexpr float kRankStampScaleDuration = 0.25f;
constexpr float kRankStampAlphaDuration = 0.08f;
constexpr float kRankStampPhaseDuration = 0.40f;
constexpr float kCubicDecayPower = 3.0f;

constexpr float kClearRadialBlurWidth = 0.040f;
constexpr int32_t kClearRadialBlurSamples = 16;
constexpr float kGameOverChromaticIntensity = 0.035f;

constexpr int32_t kMaxMultiLockDisplayThreshold = 5;
constexpr int32_t kSecondsPerMinute = 60;
constexpr float kTenthsScale = 10.0f;

// -------------------------------------------------------------------------
// カラーパレット・ランク評価テーブル
// -------------------------------------------------------------------------
constexpr Vector4 kColorBackdropRgb{0.02f, 0.03f, 0.05f, 0.0f};
constexpr Vector4 kColorTitleClear{0.4f, 1.0f, 0.7f, 1.0f};
constexpr Vector4 kColorTitleGameOver{1.0f, 0.25f, 0.25f, 1.0f};
constexpr Vector4 kColorReturnGuideRgb{0.85f, 0.9f, 1.0f, 0.0f};
constexpr Vector4 kColorExitTransition{0.01f, 0.03f, 0.06f, 1.0f};

constexpr Vector4 kColorPanelBackplateRgb{0.02f, 0.04f, 0.07f, 0.0f};
constexpr float kPanelBackplateAlpha = 0.78f;
constexpr Vector4 kColorBorderCyan{0.30f, 0.90f, 1.00f, 1.0f};
constexpr float kBorderAlpha = 0.75f;
constexpr Vector4 kColorDividerCyan{0.20f, 0.55f, 0.75f, 1.0f};
constexpr float kDividerAlpha = 0.50f;
constexpr Vector4 kColorBracketRgb{0.40f, 0.95f, 1.00f, 0.0f};
constexpr float kBracketAlpha = 0.90f;

constexpr Vector4 kColorHdrStatus{0.35f, 1.0f, 0.65f, 1.0f};
constexpr Vector4 kColorHdrTitle{0.45f, 0.82f, 0.98f, 1.0f};
constexpr Vector4 kColorHdrVersion{0.55f, 0.62f, 0.72f, 1.0f};
constexpr float kHdrAlphaNormal = 0.85f;
constexpr float kHdrAlphaMuted = 0.65f;

constexpr Vector4 kColorStatLabelRgb{0.65f, 0.72f, 0.85f, 0.0f};
constexpr Vector4 kColorStatValueRgb{0.35f, 0.92f, 1.0f, 0.0f};

/**
 * @struct RankTier
 * @brief リザルト画面のスコア評価ランク閾値・表示ラベル・テーマカラー定義
 */
struct RankTier {
    int32_t minScore;
    const wchar_t* label;
    Vector4 color;
};

constexpr std::array<RankTier, 4> kClearRankTable = {{
    {20000, L"EVALUATION: RANK S", {1.0f, 0.85f, 0.2f, 1.0f}},
    {12000, L"EVALUATION: RANK A", {0.3f, 0.95f, 1.0f, 1.0f}},
    {6000, L"EVALUATION: RANK B", {0.4f, 1.0f, 0.6f, 1.0f}},
    {0, L"EVALUATION: RANK C", {0.8f, 0.85f, 0.9f, 1.0f}},
}};

constexpr Vector4 kColorRankFailed{1.0f, 0.3f, 0.3f, 1.0f};

} // namespace

ResultManagerComponent::~ResultManagerComponent() {
    RemoveEntryPostProcess(); // ポストプロセスの確実な解除

    if (auto engine = GetEngine()) {
        engine->SetTimeScale(1.0f); // シーン破棄時に確実にタイムスケールを等倍に戻す
    }
}

void ResultManagerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Result Delay Time", &resultDelayTime_);
    RegisterProperty("Time Scale Reset Delay", &timeScaleResetDelayTime_);
    RegisterProperty("Time Scale Recovery Duration", &timeScaleRecoveryDuration_);
    RegisterProperty("Base Title Scale", &baseTitleScale_);
    RegisterProperty("Next Scene Name", &nextSceneName_);
    RegisterProperty("Font ID", &fontId_);
}

void ResultManagerComponent::Initialize() {
    timer_ = 0.0f;
    canReturnToTitle_ = false;
    isExiting_ = false;
    hasResetTimeScale_ = false;
    hasPlayedSnapSE_ = false;
    isRecoveringTimeScale_ = false;
    timeScaleRecoveryTimer_ = 0.0f;
    startTimeScale_ = 0.0f;
    isPostProcessActive_ = false;

    // 1. 退廃世界の空気感を引き締めるダーク暗幕オーバーレイの配置
    if (gameObject_ && gameObject_->GetScene()) {
        auto engine = GetEngine();
        if (engine) {
            auto bgObj = std::make_shared<Irufemi::GameObject>("Result_DarkBackdrop");
            gameObject_->GetScene()->AddGameObject(bgObj);
            Irufemi::Vector2 gameRes = engine->GetGameResolution();
            if (auto t = bgObj->GetTransform()) {
                t->SetPosition({gameRes.x * 0.5f, gameRes.y * 0.5f, kBackdropDepth});
            }
            auto sprite = bgObj->AddComponent<Irufemi::SpriteRendererComponent>();
            if (sprite) {
                sprite->SetBaseSize(gameRes);
                sprite->SetAnchor({0.5f, 0.5f});
                sprite->SetColor(kColorBackdropRgb); // 初期アルファ0
            }
            bgObj->Initialize();
            darkBackdropObj_ = bgObj;
        }
    }

    // 2. 自分自身のGameObjectに TextRendererComponent を追加（または既存のものを取得）
    if (gameObject_) {
        auto text = gameObject_->GetComponent<Irufemi::TextRendererComponent>();
        if (!text) {
            auto addedText = gameObject_->AddComponent<Irufemi::TextRendererComponent>();
            text = addedText.get();
        }

        if (text) {
            // ResultScene に渡された静的フラグを使って表示文字を決定
            text->SetFontId(fontId_);
            text->SetText(ResultScene::IsClear() ? L"STAGE CLEAR" : L"GAME OVER");
            text->SetBaseScale(baseTitleScale_ * kTitleInitialScaleRatio); // 出現時は拡大から開始
            text->SetAlignment(TextAlignment::Center);
            // クリア時はネオンシアン・グリーン、失敗時は重力警告レッド
            text->SetColor(ResultScene::IsClear() ? kColorTitleClear : kColorTitleGameOver);
        }
    }

    // 3. "Press SPACE to Return" 用のテキストオブジェクトを事前に生成し非アクティブ化
    if (gameObject_ && gameObject_->GetScene()) {
        if (auto engine = GetEngine()) {
            auto uiObj = std::make_shared<Irufemi::GameObject>("ReturnText");
            gameObject_->GetScene()->AddGameObject(uiObj);
            if (auto t = uiObj->GetTransform()) {
                const float centerX = engine->GetGameResolution().x * 0.5f;
                t->SetPosition({centerX, kReturnTextPosY, 0.0f});
            }

            if (auto returnText = uiObj->AddComponent<Irufemi::TextRendererComponent>()) {
                returnText->SetFontId(fontId_);
                returnText->SetText(L"Press SPACE / A to Return");
                returnText->SetBaseScale(kReturnTextScale);
                returnText->SetAlignment(TextAlignment::Center);
                returnText->SetColor(kColorReturnGuideRgb);
            }

            uiObj->Initialize();
            uiObj->SetActive(false); // 初期状態は非表示
            pressSpaceObj_ = uiObj;
        }
    }

    // 4. セッション統計＆ランク判定UIの構築
    SetupStatsUI();

    // 5. リザルト突入時の演出ポストプロセス（勝利の光芒 or 敗北の重力歪曲）を発火
    ApplyEntryPostProcess();
}

void ResultManagerComponent::Update() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    // スローモーションの影響を受けないよう、RealDeltaTimeを使用する
    float dt = engine->GetRealDeltaTime();
    timer_ += dt;

    // 画面遷移中（タイトル帰還中、またはデモ自動遷移中）は、システム側の暗転やRadialBlurを破壊しないよう突入ポストプロセス更新を停止
    bool isTransitioning = isExiting_ || (engine->GetSceneManager() && engine->GetSceneManager()->IsTransitioning());
    float enterProgress = std::clamp(timer_ / kEnterFadeDuration, 0.0f, 1.0f);
    if (!isTransitioning) {
        UpdateEntryPostProcess(enterProgress);
    }

    if (auto bgObj = darkBackdropObj_.lock()) {
        if (auto sprite = bgObj->GetComponent<Irufemi::SpriteRendererComponent>()) {
            float bgAlpha = kBackdropMaxAlpha * (enterProgress * enterProgress);
            sprite->SetColor({kColorBackdropRgb.x, kColorBackdropRgb.y, kColorBackdropRgb.z, bgAlpha});
        }
    }

    // タイトル文字のスケールスナップ演出 (1.35 -> 1.0)
    if (auto text = gameObject_ ? gameObject_->GetComponent<Irufemi::TextRendererComponent>() : nullptr) {
        float scaleProgress = std::clamp(timer_ / kTitleScaleSnapDuration, 0.0f, 1.0f);
        float scaleOffset = kTitleScaleSnapOffset * std::pow(1.0f - scaleProgress, kCubicDecayPower);
        text->SetBaseScale(baseTitleScale_ * (1.0f + scaleOffset));

        // スナップ完了時に se_hud_snap.mp3 を再生
        if (!hasPlayedSnapSE_ && scaleProgress >= kTitleSnapSeThreshold) {
            hasPlayedSnapSE_ = true;
            SoundHelper::Play(GameSE::HudSnap);
        }
    }

    // 一定時間経過後、スローモーションを解除して等倍速に戻す（イージング開始）
    if (!hasResetTimeScale_ && !isRecoveringTimeScale_ && timer_ >= timeScaleResetDelayTime_) {
        isRecoveringTimeScale_ = true;
        startTimeScale_ = engine->GetTimeScale();
        timeScaleRecoveryTimer_ = 0.0f;
    }

    // イージング中の処理
    if (isRecoveringTimeScale_) {
        timeScaleRecoveryTimer_ += dt;
        float duration = (std::max)(timeScaleRecoveryDuration_, kMinRecoveryDuration);
        float t = std::clamp(timeScaleRecoveryTimer_ / duration, 0.0f, 1.0f);

        // 滑らかに補間する (Smoothstep: 3t^2 - 2t^3)
        float easeT = t * t * (3.0f - 2.0f * t);

        float newScale = startTimeScale_ + (1.0f - startTimeScale_) * easeT;
        engine->SetTimeScale(newScale);

        if (t >= 1.0f) {
            isRecoveringTimeScale_ = false;
            hasResetTimeScale_ = true;
            engine->SetTimeScale(1.0f); // 確実に1.0に戻す
        }
    }

    // 統計・ランク演出の更新
    UpdateStatsRoll(dt);

    // ガイドテキストの呼吸点滅 (Pulse)
    if (canReturnToTitle_ && !isExiting_) {
        if (auto uiObj = pressSpaceObj_.lock()) {
            if (auto returnText = uiObj->GetComponent<Irufemi::TextRendererComponent>()) {
                float pulse = 0.5f + 0.5f * std::sin((timer_ - resultDelayTime_) * kGuidePulseSpeed);
                returnText->SetColor({kColorReturnGuideRgb.x, kColorReturnGuideRgb.y, kColorReturnGuideRgb.z,
                                      kGuidePulseMinAlpha + kGuidePulseAlphaRange * pulse});
            }
        }
    }

    // ユーザー入力（スキップ または タイトル帰還）
    auto input = engine->GetInputManager();
    bool userTrigger = input && (input->IsKeyPressed(VK_SPACE) || input->IsButtonPressed(XINPUT_GAMEPAD_A) ||
                                 input->IsButtonPressed(XINPUT_GAMEPAD_START));

    if (userTrigger) {
        if (phase_ != ResultPhase::Ready) {
            // 演出中の場合は即座にフル開示（スキップ）
            SkipToReady();
        } else if (!isExiting_) {
            // 演出完了後の場合はタイトルへ帰還
            isExiting_ = true;
            UISound::PlayDecide(1.0f);
            engine->SetTimeScale(1.0f);

            // BGMの滑らかなフェードアウト（CVarのユーザー設定音量を変更せずボイス単位で減衰停止）
            if (auto am = engine->GetAudioManager()) {
                am->StopCategory(AudioCategory::BGM, kBgmFadeOutDuration);
            }

            // 重力歪曲（RadialBlur）でタイトルへ帰還 (世界観に合致した重力シアンブラック指定)
            if (auto sm = engine->GetSceneManager()) {
                sm->TransitionTo(nextSceneName_, Irufemi::SceneTransition::Type::RadialBlur, kExitTransitionDuration,
                                 EaseType::EaseInCubic, kColorExitTransition);
            }
        }
    }
}

void ResultManagerComponent::SetupStatsUI() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
        stats_ = scoreMgr->GetStats();
    }

    // ランク判定（クリア時：テーブル駆動でスコア基準判定、ゲームオーバー時：D）
    if (ResultScene::IsClear()) {
        for (const auto& tier : kClearRankTable) {
            if (stats_.totalScore >= tier.minScore) {
                rankText_ = tier.label;
                rankColor_ = tier.color;
                break;
            }
        }
    } else {
        rankText_ = L"MISSION FAILED (RANK D)";
        rankColor_ = kColorRankFailed;
    }

    // =========================================================================
    // 親パネルコンテナの生成
    // =========================================================================
    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    auto panelContainer = std::make_shared<Irufemi::GameObject>("Result_PanelContainer");
    scene->AddGameObject(panelContainer);
    if (auto t = panelContainer->GetTransform()) {
        const float centerX = engine->GetGameResolution().x * 0.5f;
        t->SetPosition({centerX, kPanelCenterY, 0.0f});
    }
    panelContainer->Initialize();
    panelContainerObj_ = panelContainer;

    panelDecorSprites_.clear();
    panelDecorTexts_.clear();

    const float halfW = kPanelWidth * 0.5f;
    const float halfH = kPanelHeight * 0.5f;

    // 1. 半透明ダークネイビー・バックプレート
    {
        auto plateObj = std::make_shared<Irufemi::GameObject>("Panel_Backplate");
        scene->AddGameObject(plateObj);
        panelContainer->AddChild(plateObj);
        if (auto t = plateObj->GetTransform()) {
            t->SetPosition({0.0f, 0.0f, kPanelBackplateDepth});
        }
        auto sprite = plateObj->AddComponent<Irufemi::SpriteRendererComponent>();
        sprite->SetBaseSize({kPanelWidth, kPanelHeight});
        sprite->SetAnchor({0.5f, 0.5f});
        sprite->SetColor(kColorPanelBackplateRgb); // 初期非表示
        plateObj->Initialize();
        panelDecorSprites_.push_back({sprite, kPanelBackplateAlpha});
    }

    // 2. 上下ネオンシアン・アクセントボーダー
    auto createLine = [&](const std::string& name, float localY, float width, float height,
                          const Irufemi::Vector4& color, float baseAlpha) {
        auto lineObj = std::make_shared<Irufemi::GameObject>(name);
        scene->AddGameObject(lineObj);
        panelContainer->AddChild(lineObj);
        if (auto t = lineObj->GetTransform()) {
            t->SetPosition({0.0f, localY, kPanelDecorDepth});
        }
        auto sprite = lineObj->AddComponent<Irufemi::SpriteRendererComponent>();
        sprite->SetBaseSize({width, height});
        sprite->SetAnchor({0.5f, 0.5f});
        sprite->SetColor({color.x, color.y, color.z, 0.0f});
        lineObj->Initialize();
        panelDecorSprites_.push_back({sprite, baseAlpha});
    };

    createLine("Panel_TopBorder", -halfH, kPanelWidth, kBorderThickness, kColorBorderCyan, kBorderAlpha);
    createLine("Panel_BottomBorder", halfH, kPanelWidth, kBorderThickness, kColorBorderCyan, kBorderAlpha);
    createLine("Panel_HeaderDivider", kHeaderDividerY, kPanelWidth - kDividerMarginX, kDividerThickness,
               kColorDividerCyan, kDividerAlpha);
    createLine("Panel_FooterDivider", kFooterDividerY, kPanelWidth - kDividerMarginX, kDividerThickness,
               kColorDividerCyan, kDividerAlpha);

    // 3. 四隅のL字コーナーブラケット
    auto createBracket = [&](const std::string& name, float posX, float posY, float w, float h) {
        auto bObj = std::make_shared<Irufemi::GameObject>(name);
        scene->AddGameObject(bObj);
        panelContainer->AddChild(bObj);
        if (auto t = bObj->GetTransform()) {
            t->SetPosition({posX, posY, kPanelDecorDepth});
        }
        auto sprite = bObj->AddComponent<Irufemi::SpriteRendererComponent>();
        sprite->SetBaseSize({w, h});
        sprite->SetAnchor({0.5f, 0.5f});
        sprite->SetColor(kColorBracketRgb);
        bObj->Initialize();
        panelDecorSprites_.push_back({sprite, kBracketAlpha});
    };

    // Top-Left
    createBracket("Bracket_TL_H", -halfW - kBracketPadding + kBracketLength * 0.5f, -halfH - kBracketPadding,
                  kBracketLength, kBracketThickness);
    createBracket("Bracket_TL_V", -halfW - kBracketPadding, -halfH - kBracketPadding + kBracketLength * 0.5f,
                  kBracketThickness, kBracketLength);
    // Top-Right
    createBracket("Bracket_TR_H", halfW + kBracketPadding - kBracketLength * 0.5f, -halfH - kBracketPadding,
                  kBracketLength, kBracketThickness);
    createBracket("Bracket_TR_V", halfW + kBracketPadding, -halfH - kBracketPadding + kBracketLength * 0.5f,
                  kBracketThickness, kBracketLength);
    // Bottom-Left
    createBracket("Bracket_BL_H", -halfW - kBracketPadding + kBracketLength * 0.5f, halfH + kBracketPadding,
                  kBracketLength, kBracketThickness);
    createBracket("Bracket_BL_V", -halfW - kBracketPadding, halfH + kBracketPadding - kBracketLength * 0.5f,
                  kBracketThickness, kBracketLength);
    // Bottom-Right
    createBracket("Bracket_BR_H", halfW + kBracketPadding - kBracketLength * 0.5f, halfH + kBracketPadding,
                  kBracketLength, kBracketThickness);
    createBracket("Bracket_BR_V", halfW + kBracketPadding, halfH + kBracketPadding - kBracketLength * 0.5f,
                  kBracketThickness, kBracketLength);

    // 4. ヘッダー装飾テキスト (SF端末記号論)
    auto createHeaderTxt = [&](const std::string& name, const std::wstring& str, float posX, float posY,
                               TextAlignment align, const Irufemi::Vector4& col, float baseAlpha) {
        auto obj = std::make_shared<Irufemi::GameObject>(name);
        scene->AddGameObject(obj);
        panelContainer->AddChild(obj);
        if (auto t = obj->GetTransform()) {
            t->SetPosition({posX, posY, 0.0f});
        }
        auto text = obj->AddComponent<Irufemi::TextRendererComponent>();
        text->SetFontId(fontId_);
        text->SetText(str);
        text->SetBaseScale(kHeaderTextScale);
        text->SetAlignment(align);
        text->SetColor({col.x, col.y, col.z, 0.0f});
        obj->Initialize();
        panelDecorTexts_.push_back({text, baseAlpha});
    };

    createHeaderTxt("Hdr_Status", L"[SYS: ONLINE]", -halfW + kHeaderSideMargin, kHeaderTextY, TextAlignment::Left,
                    kColorHdrStatus, kHdrAlphaNormal);
    createHeaderTxt("Hdr_Title", L"// MISSION PERFORMANCE ARCHIVE", -halfW + kHeaderTitleOffsetX, kHeaderTextY,
                    TextAlignment::Left, kColorHdrTitle, kHdrAlphaNormal);
    createHeaderTxt("Hdr_Version", L"[VER 2.0.4]", halfW - kHeaderSideMargin, kHeaderTextY, TextAlignment::Right,
                    kColorHdrVersion, kHdrAlphaMuted);

    // 5. 統計データ5行の構築（インデックス [01] 付き）
    struct RowData {
        std::wstring label;
        std::wstring value;
    };
    std::vector<RowData> rows;

    wchar_t scoreBuf[32];
    swprintf_s(scoreBuf, L"%08d pts", stats_.totalScore);
    rows.push_back({L"[01] TOTAL SCORE", scoreBuf});

    std::wstring multiStr = stats_.maxMultiKill >= kMaxMultiLockDisplayThreshold
                                ? L"x5 (MAX)"
                                : (L"x" + std::to_wstring((std::max)(1, stats_.maxMultiKill)));
    rows.push_back({L"[02] MAX MULTI-LOCK", multiStr});

    rows.push_back({L"[03] PURGED ENEMIES", std::to_wstring(stats_.enemiesKilled) + L" UNITS"});
    rows.push_back({L"[04] BULLETS BLOCKED", std::to_wstring(stats_.bulletsBlocked) + L" SHOTS"});

    int32_t mins = static_cast<int32_t>(stats_.clearTimeSeconds) / kSecondsPerMinute;
    int32_t secs = static_cast<int32_t>(stats_.clearTimeSeconds) % kSecondsPerMinute;
    int32_t millis =
        static_cast<int32_t>((stats_.clearTimeSeconds - static_cast<int32_t>(stats_.clearTimeSeconds)) * kTenthsScale);
    wchar_t timeBuf[32];
    swprintf_s(timeBuf, L"%02d:%02d.%1d", mins, secs, millis);
    rows.push_back({L"[05] CLEAR TIME", timeBuf});

    statRows_.clear();

    for (size_t i = 0; i < rows.size(); ++i) {
        float y = kStatsStartLocalY + static_cast<float>(i) * kStatsStepLocalY;

        // ラベル列 (左揃え)
        auto labelObj = std::make_shared<Irufemi::GameObject>("StatLabel_" + std::to_string(i));
        scene->AddGameObject(labelObj);
        panelContainer->AddChild(labelObj);
        if (auto t = labelObj->GetTransform()) {
            t->SetPosition({-halfW + kStatsSideMargin, y, 0.0f});
        }
        auto labelText = labelObj->AddComponent<Irufemi::TextRendererComponent>();
        labelText->SetFontId(fontId_);
        labelText->SetText(rows[i].label);
        labelText->SetBaseScale(kStatsLabelScale);
        labelText->SetAlignment(TextAlignment::Left);
        labelText->SetColor(kColorStatLabelRgb); // 初期非表示
        labelObj->Initialize();

        // 値列 (右揃え)
        auto valObj = std::make_shared<Irufemi::GameObject>("StatVal_" + std::to_string(i));
        scene->AddGameObject(valObj);
        panelContainer->AddChild(valObj);
        if (auto t = valObj->GetTransform()) {
            t->SetPosition({halfW - kStatsSideMargin, y, 0.0f});
        }
        auto valText = valObj->AddComponent<Irufemi::TextRendererComponent>();
        valText->SetFontId(fontId_);
        valText->SetText(rows[i].value);
        valText->SetBaseScale(kStatsValueScale);
        valText->SetAlignment(TextAlignment::Right);
        valText->SetColor(kColorStatValueRgb); // 初期非表示
        valObj->Initialize();

        statRows_.push_back({labelObj, valObj, rows[i].value});
    }

    // 6. ランクスタンプUI
    auto rankObj = std::make_shared<Irufemi::GameObject>("RankStampText");
    scene->AddGameObject(rankObj);
    panelContainer->AddChild(rankObj);
    if (auto t = rankObj->GetTransform()) {
        t->SetPosition({0.0f, kRankStampPosY, 0.0f});
    }
    auto rankText = rankObj->AddComponent<Irufemi::TextRendererComponent>();
    rankText->SetFontId(fontId_);
    rankText->SetText(rankText_);
    rankText->SetBaseScale(kRankStampBaseScale);
    rankText->SetAlignment(TextAlignment::Center);
    rankText->SetColor({rankColor_.x, rankColor_.y, rankColor_.z, 0.0f}); // 初期非表示
    rankObj->Initialize();
    rankValueObj_ = rankObj;
}

void ResultManagerComponent::UpdateStatsRoll(float dt) {
    // パネルフレーム＆装飾のフェードイン同期
    if (phase_ == ResultPhase::TitleSnap) {
        phaseTimer_ += dt;
        float decorProgress = std::clamp(phaseTimer_ / kDecorFadeDuration, 0.0f, 1.0f);

        // スプライト装飾のアルファ更新
        for (auto& item : panelDecorSprites_) {
            if (auto sp = item.sprite.lock()) {
                auto c = sp->GetColor();
                c.w = item.baseAlpha * decorProgress;
                sp->SetColor(c);
            }
        }
        // テキスト装飾のアルファ更新
        for (auto& item : panelDecorTexts_) {
            if (auto txt = item.text.lock()) {
                auto c = txt->GetColor();
                c.w = item.baseAlpha * decorProgress;
                txt->SetColor(c);
            }
        }

        if (phaseTimer_ >= kTitleSnapPhaseDuration) {
            phase_ = ResultPhase::RollStats;
            phaseTimer_ = 0.0f;
            if (!hasPlayedDataSyncSE_) {
                hasPlayedDataSyncSE_ = true;
                SoundHelper::Play(GameSE::DataSync);
            }
        }
    } else if (phase_ == ResultPhase::RollStats) {
        phaseTimer_ += dt;
        float progress = std::clamp(phaseTimer_ / kStatsRollDuration, 0.0f, 1.0f);

        for (size_t i = 0; i < statRows_.size(); ++i) {
            float rowThreshold = static_cast<float>(i) / static_cast<float>(statRows_.size());
            float rowAlpha = std::clamp((progress - rowThreshold) / kStatsRowFadeWindow, 0.0f, 1.0f);

            if (auto label = statRows_[i].labelObj.lock()) {
                if (auto text = label->GetComponent<Irufemi::TextRendererComponent>()) {
                    text->SetColor({kColorStatLabelRgb.x, kColorStatLabelRgb.y, kColorStatLabelRgb.z, rowAlpha});
                }
            }
            if (auto val = statRows_[i].valueObj.lock()) {
                if (auto text = val->GetComponent<Irufemi::TextRendererComponent>()) {
                    text->SetColor({kColorStatValueRgb.x, kColorStatValueRgb.y, kColorStatValueRgb.z, rowAlpha});
                }
            }
        }

        if (phaseTimer_ >= kStatsRollPhaseDuration) {
            phase_ = ResultPhase::PreStamp;
            phaseTimer_ = 0.0f;
        }
    } else if (phase_ == ResultPhase::PreStamp) {
        phaseTimer_ += dt;
        if (phaseTimer_ >= kPreStampDelayDuration) {
            phase_ = ResultPhase::StampRank;
            phaseTimer_ = 0.0f;
            TriggerRankStamp();
        }
    } else if (phase_ == ResultPhase::StampRank) {
        phaseTimer_ += dt;
        float stampProgress = std::clamp(phaseTimer_ / kRankStampScaleDuration, 0.0f, 1.0f);
        float scaleOffset = std::pow(1.0f - stampProgress, kCubicDecayPower); // 2.0 -> 1.0
        float alpha = std::clamp(phaseTimer_ / kRankStampAlphaDuration, 0.0f, 1.0f);

        if (auto rankObj = rankValueObj_.lock()) {
            if (auto text = rankObj->GetComponent<Irufemi::TextRendererComponent>()) {
                text->SetBaseScale(kRankStampBaseScale * (1.0f + scaleOffset));
                text->SetColor({rankColor_.x, rankColor_.y, rankColor_.z, alpha});
            }
        }

        if (phaseTimer_ >= kRankStampPhaseDuration) {
            phase_ = ResultPhase::Ready;
            canReturnToTitle_ = true;
            if (auto uiObj = pressSpaceObj_.lock()) {
                uiObj->SetActive(true);
            }
        }
    }
}

void ResultManagerComponent::TriggerRankStamp() {
    if (!hasPlayedRankSE_) {
        hasPlayedRankSE_ = true;
        SoundHelper::Play(GameSE::RankStamp);
    }
    if (auto rankObj = rankValueObj_.lock()) {
        if (auto text = rankObj->GetComponent<Irufemi::TextRendererComponent>()) {
            text->SetBaseScale(kRankStampBaseScale * kRankStampInitialScaleMultiplier);
            text->SetColor({rankColor_.x, rankColor_.y, rankColor_.z, 1.0f});
        }
    }
}

void ResultManagerComponent::SkipToReady() {
    phase_ = ResultPhase::Ready;
    canReturnToTitle_ = true;

    // パネル装飾のアルファを即座に最大化
    for (auto& item : panelDecorSprites_) {
        if (auto sp = item.sprite.lock()) {
            auto c = sp->GetColor();
            c.w = item.baseAlpha;
            sp->SetColor(c);
        }
    }
    for (auto& item : panelDecorTexts_) {
        if (auto txt = item.text.lock()) {
            auto c = txt->GetColor();
            c.w = item.baseAlpha;
            txt->SetColor(c);
        }
    }

    // 全行をアルファ1.0で表示
    for (size_t i = 0; i < statRows_.size(); ++i) {
        if (auto label = statRows_[i].labelObj.lock()) {
            if (auto text = label->GetComponent<Irufemi::TextRendererComponent>()) {
                text->SetColor({kColorStatLabelRgb.x, kColorStatLabelRgb.y, kColorStatLabelRgb.z, 1.0f});
            }
        }
        if (auto val = statRows_[i].valueObj.lock()) {
            if (auto text = val->GetComponent<Irufemi::TextRendererComponent>()) {
                text->SetColor({kColorStatValueRgb.x, kColorStatValueRgb.y, kColorStatValueRgb.z, 1.0f});
            }
        }
    }

    // ランクスタンプ表示
    if (!hasPlayedRankSE_) {
        hasPlayedRankSE_ = true;
        SoundHelper::Play(GameSE::RankStamp);
    }
    if (auto rankObj = rankValueObj_.lock()) {
        if (auto text = rankObj->GetComponent<Irufemi::TextRendererComponent>()) {
            text->SetBaseScale(kRankStampBaseScale);
            text->SetColor({rankColor_.x, rankColor_.y, rankColor_.z, 1.0f});
        }
    }

    if (auto uiObj = pressSpaceObj_.lock()) {
        uiObj->SetActive(true);
    }
}

void ResultManagerComponent::ApplyEntryPostProcess() {
    if (isPostProcessActive_) {
        return;
    }
    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    auto ppm = engine->GetPostProcessManager();
    if (!ppm) {
        return;
    }

    if (ResultScene::IsClear()) {
        // ステージクリア: 勝利の超光速ブレイク・放射ブラー (PreUIレイヤー)
        ppm->AddActiveMode(PostProcessMode::RadialBlur, PostProcessManager::Layer::PreUI);
        auto& rb = ppm->EditRadialBlurParams();
        rb.center = {0.5f, 0.5f};
        rb.blurWidth = kClearRadialBlurWidth;
        rb.numSamples = kClearRadialBlurSamples;

        // KOインパクト・ホワイトフラッシュ（PreUIレイヤーで背景を眩く包む）
        ppm->AddActiveMode(PostProcessMode::Fade, PostProcessManager::Layer::PreUI);
        ppm->EditFadeParams().color = Irufemi::Vector4{1.0f, 1.0f, 1.0f, 1.0f};
        ppm->EditFadeParams().intensity = 1.0f;
        hasWhiteFlash_ = true;
    } else {
        // ゲームオーバー: 重力異常グリッチ・色収差 (PreUIレイヤー)
        ppm->AddActiveMode(PostProcessMode::ChromaticAberration, PostProcessManager::Layer::PreUI);
        auto& ca = ppm->EditChromaticAberrationParams();
        ca.intensity = kGameOverChromaticIntensity;

        // スーパーノヴァ爆発の全画面白光を引き継ぎ、暗幕へと滑らかに収束させる
        ppm->AddActiveMode(PostProcessMode::Fade, PostProcessManager::Layer::PreUI);
        ppm->EditFadeParams().color = Irufemi::Vector4{1.0f, 1.0f, 1.0f, 1.0f};
        ppm->EditFadeParams().intensity = 1.0f;
        hasWhiteFlash_ = true;
    }

    isPostProcessActive_ = true;
}

void ResultManagerComponent::UpdateEntryPostProcess(float progress) {
    if (!isPostProcessActive_) {
        return;
    }
    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    auto ppm = engine->GetPostProcessManager();
    if (!ppm) {
        return;
    }

    float factor = (1.0f - progress) * (1.0f - progress); // 2次減衰

    if (ResultScene::IsClear()) {
        auto& rb = ppm->EditRadialBlurParams();
        rb.blurWidth = kClearRadialBlurWidth * factor;
    } else {
        auto& ca = ppm->EditChromaticAberrationParams();
        ca.intensity = kGameOverChromaticIntensity * factor;
    }

    // クリア・ゲームオーバー問わず、前シーンからの白光を3次減衰カーブでスッと収束
    if (hasWhiteFlash_) {
        ppm->EditFadeParams().intensity = std::pow(1.0f - progress, kCubicDecayPower);
    }

    if (progress >= 1.0f) {
        RemoveEntryPostProcess();
    }
}

void ResultManagerComponent::RemoveEntryPostProcess() {
    if (!isPostProcessActive_) {
        return;
    }
    if (auto engine = GetEngine()) {
        if (auto ppm = engine->GetPostProcessManager()) {
            ppm->RemoveActiveMode(PostProcessMode::RadialBlur, PostProcessManager::Layer::PreUI);
            if (hasWhiteFlash_) {
                ppm->RemoveActiveMode(PostProcessMode::Fade, PostProcessManager::Layer::PreUI);
                hasWhiteFlash_ = false;
            }
            ppm->RemoveActiveMode(PostProcessMode::ChromaticAberration, PostProcessManager::Layer::PreUI);
        }
    }
    isPostProcessActive_ = false;
}
