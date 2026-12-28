#include "UI/TutorialHUDComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Font/FontManager.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {
// パネル位置・レイアウト定数
constexpr float kContainerPosYRatio = 0.13f;
const Irufemi::Vector2 kFallbackResolution = {1280.0f, 720.0f};
constexpr float kMaxPanelWidthRatio = 0.88f;
constexpr float kMinInnerWidth = 120.0f;
constexpr float kPanelPadLeft = 24.0f;
constexpr float kPanelPadRight = 24.0f;
constexpr float kBottomTextGap = 28.0f;
constexpr float kInitialTextPadLeft = 22.0f;

// 装飾パーツ寸法・配置
constexpr float kTopBorderHeight = 2.5f;
constexpr float kLeftBarWidth = 4.0f;
constexpr float kSkipFillHeight = 4.0f;
constexpr float kHeaderTextPosY = -36.0f;
constexpr float kInstructionTextPosY = -6.0f;
constexpr float kProgressTextPosY = 26.0f;
constexpr float kSkipHintOffsetRight = 18.0f;
constexpr float kSkipHintPosY = 30.0f;

// フォントスケール
constexpr float kHeaderFontScale = 13.0f;
constexpr float kInstructionFontScale = 20.0f;
constexpr float kProgressFontScale = 15.0f;
constexpr float kSkipHintFontScale = 11.0f;

// 描画順 (SortingOrder)
constexpr int32_t kPlateSortingOrder = 10;
constexpr int32_t kBorderSortingOrder = 11;
constexpr int32_t kSkipFillSortingOrder = 12;
constexpr int32_t kTextSortingOrder = 15;

// カラー定数
const Irufemi::Vector4 kPlateColor = {0.02f, 0.04f, 0.08f, 0.80f};
const Irufemi::Vector4 kBorderColor = {0.25f, 0.90f, 1.00f, 0.95f};
const Irufemi::Vector4 kSkipFillColor = {1.0f, 0.85f, 0.25f, 0.95f};
const Irufemi::Vector4 kHeaderTextColor = {0.35f, 0.90f, 1.00f, 0.95f};
const Irufemi::Vector4 kInstructionTextColor = {0.96f, 0.98f, 1.00f, 1.00f};
const Irufemi::Vector4 kProgressTextColor = {0.85f, 0.94f, 1.00f, 0.95f};
const Irufemi::Vector4 kSkipHintTextColor = {0.68f, 0.78f, 0.88f, 0.80f};
const Irufemi::Vector4 kClearFlashColor = {0.30f, 1.00f, 0.65f, 1.00f};
const Irufemi::Vector4 kPromptBlinkMinColor = {0.25f, 0.88f, 1.00f, 0.65f};
const Irufemi::Vector4 kPromptBlinkMaxColor = {1.00f, 1.00f, 1.00f, 1.00f};

// アニメーション・演出パラメータ
constexpr float kPromptBlinkPulseBase = 0.55f;
constexpr float kPromptBlinkPulseAmplitude = 0.45f;
constexpr float kPromptBlinkSpeed = 6.0f;
constexpr float kClearPunchAmplitude = 0.06f;
constexpr float kPi = 3.14159265f;
} // namespace

TutorialHUDComponent* TutorialHUDComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    if (auto existing = scene->FindGameObject("HUD_TutorialContainer")) {
        if (auto comp = existing->GetComponent<TutorialHUDComponent>()) {
            return comp;
        }
    }

    auto obj = std::make_shared<Irufemi::GameObject>("HUD_TutorialContainer");
    scene->AddGameObject(obj);
    auto comp = obj->AddComponent<TutorialHUDComponent>();
    obj->Initialize();
    return comp.get();
}

void TutorialHUDComponent::Initialize() {
    PrecacheTutorialFonts();
    EnsureUIElements();
}

void TutorialHUDComponent::Start() {
    EnsureUIElements();
}

void TutorialHUDComponent::PrecacheTutorialFonts() {
    auto engine = GetEngine();
    auto fm = engine ? engine->GetFontManager() : nullptr;
    if (!fm) {
        return;
    }

    // チュートリアル中に切り替わる全文字列を非同期スレッドプールで並列事前キャッシュ
    // （Engine::IsAssetLoading() -> FontManager::IsAllLoaded() によりローディング画面描画と並行して完了待機）
    fm->PrecacheText(fontId_, L"// FCS CALIBRATION 01 / 04 : 重力捕捉");
    fm->PrecacheText(fontId_, L"// FCS CALIBRATION 02 / 04 : 質量投擲");
    fm->PrecacheText(fontId_, L"// FCS CALIBRATION 03 / 04 : マルチロック一斉掃射");
    fm->PrecacheText(fontId_, L"// FCS CALIBRATION 04 / 04 : グラビティ・シフト");
    fm->PrecacheText(fontId_, L"// FCS CALIBRATION COMPLETE");
    fm->PrecacheText(fontId_, L"[E / LT] 浮遊質量（瓦礫）を 3個 回収せよ");
    fm->PrecacheText(fontId_, L"[左クリック / RT] 標的を狙い 瓦礫を投擲せよ");
    fm->PrecacheText(fontId_, L"[右クリック / RB] で複数ロック → [左クリック / RT] 一斉投擲");
    fm->PrecacheText(fontId_, L"マルチロック捕捉中 — [左クリック / RT] で一斉投擲");
    fm->PrecacheText(fontId_, L"WARNING // ボス高出力ビーム照射を検知 — 発射直前を待て");
    fm->PrecacheText(fontId_, L"EVASION STANDBY : 回避シークエンス待機中");
    fm->PrecacheText(fontId_, L"[移動 + Shift / Space / X] 重力スライドでビームを回避せよ！");
    fm->PrecacheText(fontId_, L">> PRESS [Shift / Space / X] ビームを回避して再開 <<");
    fm->PrecacheText(fontId_, L"EVASION ACTIVE // 重力スライド回避発動！");
    fm->PrecacheText(fontId_, L"BEAM EVADED");
    fm->PrecacheText(fontId_, L"SHIFT CALIBRATION OK // 短時間無敵＆左上ゲージ回復で再発動可能");
    fm->PrecacheText(fontId_, L"EVASION COMPLETE");
    fm->PrecacheText(fontId_, L"火器管制システム較正完了 — STAGE 1 へ出撃");
    fm->PrecacheText(fontId_, L"CALIBRATION OK // 左上 DEBRIS 残量インジケータ同期完了");
    fm->PrecacheText(fontId_, L"TARGET DESTROYED // 残骸質量ドロップ確認 — 再回収可能");
    fm->PrecacheText(fontId_, L"EXCELLENT MULTI-LOCK // STAGE 1 へ出撃");
    fm->PrecacheText(fontId_, L"CALIBRATION OK // STAGE 1 へ出撃");
    fm->PrecacheText(
        fontId_, L"PROGRESS [ ■ □ ] 0123 / 3 TARGET STATUS : 標的を撃破（0 / 1） V字編隊を撃破（残り 3 機） LOCKED:");
    fm->PrecacheText(fontId_, L"浮遊質量を捕捉して回収せよ CALIBRATION COMPLETE TARGET DESTROYED");
    fm->PrecacheText(fontId_, L">> PRESS [E / LT] 浮遊質量を捕捉して再開 <<");
    fm->PrecacheText(fontId_, L">> PRESS [SPACE / ENTER / A] 次へ進む <<");
    fm->PrecacheText(fontId_, L">> PRESS [SPACE / ENTER / A] STAGE 1 へ出撃 <<");
    fm->PrecacheText(fontId_, L"// FCS TACTICAL ALERT : SHIELDED TARGET");
    fm->PrecacheText(fontId_, L"シールド展開中は本体防御 — 瓦礫投擲で破壊、または [E / LT] で強奪せよ");
    fm->PrecacheText(fontId_, L"SHIELD DETECTED // 強奪すれば自機の弾として即座に撃ち返せる");
    fm->PrecacheText(fontId_, L">> PRESS [E / LT] / [SPACE] 戦闘再開 <<");
    fm->PrecacheText(fontId_, L"[TAB / BACK 長押し] スキップ");
}

void TutorialHUDComponent::EnsureUIElements() {
    if (isElementsCreated_) {
        return;
    }
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    auto engine = GetEngine();
    if (!scene || !engine) {
        return;
    }

    auto container = gameObject_->shared_from_this();
    containerObj_ = container;
    const Irufemi::Vector2 res = engine->GetGameResolution();
    if (auto t = container->GetTransform()) {
        t->SetPosition({res.x * 0.5f, res.y * kContainerPosYRatio, 0.0f});
    }

    const float halfW = currentPanelWidth_ * 0.5f;
    const float halfH = kPanelHeight_ * 0.5f;

    // 1. 半透明ダークネイビー・バックプレート (TopMost sortingOrder = 10)
    plateObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_Backplate");
    scene->AddGameObject(plateObj_);
    container->AddChild(plateObj_);
    if (auto t = plateObj_->GetTransform()) {
        t->SetPosition({0.0f, 0.0f, 0.0f});
    }
    plateSprite_ = plateObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    plateSprite_->SetBaseSize({currentPanelWidth_, kPanelHeight_});
    plateSprite_->SetAnchor({0.5f, 0.5f});
    plateSprite_->SetColor(kPlateColor);
    plateSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    plateSprite_->SetSortingOrder(kPlateSortingOrder);
    plateObj_->Initialize();

    // 2. 上部ボーダーライン (TopMost sortingOrder = 11)
    topBorderObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_TopBorder");
    scene->AddGameObject(topBorderObj_);
    container->AddChild(topBorderObj_);
    if (auto t = topBorderObj_->GetTransform()) {
        t->SetPosition({0.0f, -halfH, 0.0f});
    }
    topBorderSprite_ = topBorderObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    topBorderSprite_->SetBaseSize({currentPanelWidth_, kTopBorderHeight});
    topBorderSprite_->SetAnchor({0.5f, 0.5f});
    topBorderSprite_->SetColor(kBorderColor);
    topBorderSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    topBorderSprite_->SetSortingOrder(kBorderSortingOrder);
    topBorderObj_->Initialize();

    // 3. 左端アクセントバー (TopMost sortingOrder = 11)
    leftBarObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_LeftBar");
    scene->AddGameObject(leftBarObj_);
    container->AddChild(leftBarObj_);
    if (auto t = leftBarObj_->GetTransform()) {
        t->SetPosition({-halfW, 0.0f, 0.0f});
    }
    leftBarSprite_ = leftBarObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    leftBarSprite_->SetBaseSize({kLeftBarWidth, kPanelHeight_});
    leftBarSprite_->SetAnchor({0.5f, 0.5f});
    leftBarSprite_->SetColor(kBorderColor);
    leftBarSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    leftBarSprite_->SetSortingOrder(kBorderSortingOrder);
    leftBarObj_->Initialize();

    // 4. スキップ長押し進捗バー（下部）
    skipFillObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_SkipFill");
    scene->AddGameObject(skipFillObj_);
    container->AddChild(skipFillObj_);
    if (auto t = skipFillObj_->GetTransform()) {
        t->SetPosition({-halfW, halfH - kSkipFillHeight * 0.5f, 0.0f});
    }
    skipFillSprite_ = skipFillObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    skipFillSprite_->SetBaseSize({0.0f, kSkipFillHeight});
    skipFillSprite_->SetAnchor({0.0f, 0.5f});
    skipFillSprite_->SetColor(kSkipFillColor);
    skipFillSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    skipFillSprite_->SetSortingOrder(kSkipFillSortingOrder);
    skipFillObj_->Initialize();

    // 5. ヘッダーテキスト（ステップ名）
    headerTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_HeaderText");
    scene->AddGameObject(headerTextObj_);
    container->AddChild(headerTextObj_);
    if (auto t = headerTextObj_->GetTransform()) {
        t->SetPosition({-halfW + kInitialTextPadLeft, kHeaderTextPosY, 0.0f});
    }
    headerText_ = headerTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    headerText_->SetFontId(fontId_);
    headerText_->SetText(L"// TUTORIAL");
    headerText_->SetBaseScale(kHeaderFontScale);
    headerText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    headerText_->SetSortingOrder(kTextSortingOrder);
    headerText_->SetAlignment(Irufemi::TextAlignment::Left);
    headerText_->SetColor(kHeaderTextColor);
    headerTextObj_->Initialize();

    // 6. メイン操作指示テキスト
    instructionTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_InstructionText");
    scene->AddGameObject(instructionTextObj_);
    container->AddChild(instructionTextObj_);
    if (auto t = instructionTextObj_->GetTransform()) {
        t->SetPosition({-halfW + kInitialTextPadLeft, kInstructionTextPosY, 0.0f});
    }
    instructionText_ = instructionTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    instructionText_->SetFontId(fontId_);
    instructionText_->SetText(L"");
    instructionText_->SetBaseScale(kInstructionFontScale);
    instructionText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    instructionText_->SetSortingOrder(kTextSortingOrder);
    instructionText_->SetAlignment(Irufemi::TextAlignment::Left);
    instructionText_->SetColor(kInstructionTextColor);
    instructionTextObj_->Initialize();

    // 7. 進捗インジケータテキスト
    progressTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_ProgressText");
    scene->AddGameObject(progressTextObj_);
    container->AddChild(progressTextObj_);
    if (auto t = progressTextObj_->GetTransform()) {
        t->SetPosition({-halfW + kInitialTextPadLeft, kProgressTextPosY, 0.0f});
    }
    progressText_ = progressTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    progressText_->SetFontId(fontId_);
    progressText_->SetText(L"");
    progressText_->SetBaseScale(kProgressFontScale);
    progressText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    progressText_->SetSortingOrder(kTextSortingOrder);
    progressText_->SetAlignment(Irufemi::TextAlignment::Left);
    progressText_->SetColor(kProgressTextColor);
    progressTextObj_->Initialize();

    // 8. スキップ案内（パネル右下）
    skipHintTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_SkipHintText");
    scene->AddGameObject(skipHintTextObj_);
    container->AddChild(skipHintTextObj_);
    if (auto t = skipHintTextObj_->GetTransform()) {
        t->SetPosition({halfW - kSkipHintOffsetRight, kSkipHintPosY, 0.0f});
    }
    skipHintText_ = skipHintTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    skipHintText_->SetFontId(fontId_);
    skipHintText_->SetText(L"[TAB / BACK 長押し] スキップ");
    skipHintText_->SetBaseScale(kSkipHintFontScale);
    skipHintText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    skipHintText_->SetSortingOrder(kTextSortingOrder);
    skipHintText_->SetAlignment(Irufemi::TextAlignment::Right);
    skipHintText_->SetColor(kSkipHintTextColor);
    skipHintTextObj_->Initialize();

    isElementsCreated_ = true;
    SetVisible(isVisible_);
}

void TutorialHUDComponent::SetStepInfo(const std::wstring& header, const std::wstring& instruction,
                                       const std::wstring& progress) {
    EnsureUIElements();
    if (headerText_) {
        headerText_->SetText(header);
        headerText_->SyncRenderState();
    }
    if (instructionText_) {
        instructionText_->SetText(instruction);
        instructionText_->SyncRenderState();
    }
    if (progressText_) {
        progressText_->SetText(progress);
        progressText_->SetColor(kProgressTextColor);
        progressText_->SyncRenderState();
    }
    UpdateDynamicLayout();
}

void TutorialHUDComponent::TriggerStepClearFlash(const std::wstring& clearMessage) {
    EnsureUIElements();
    clearFlashTimer_ = kClearFlashDuration_;
    isPromptBlinking_ = false;
    if (progressText_) {
        progressText_->SetText(clearMessage);
        progressText_->SetColor(kClearFlashColor);
        progressText_->SyncRenderState();
    }
    UpdateDynamicLayout();
}

void TutorialHUDComponent::SetPromptBlink(bool enabled) {
    if (isPromptBlinking_ == enabled) {
        return;
    }
    isPromptBlinking_ = enabled;
    promptBlinkTimer_ = 0.0f;
    if (!enabled && progressText_ && clearFlashTimer_ <= 0.0f) {
        progressText_->SetColor(kProgressTextColor);
    }
}

void TutorialHUDComponent::SetSkipProgress(float progress) {
    skipProgress_ = std::clamp(progress, 0.0f, 1.0f);
    if (skipFillSprite_) {
        skipFillSprite_->SetBaseSize({currentPanelWidth_ * skipProgress_, kSkipFillHeight});
    }
}

void TutorialHUDComponent::SetVisible(bool visible) {
    isVisible_ = visible;
    if (auto container = containerObj_.lock()) {
        container->SetActive(visible);
    }
}

void TutorialHUDComponent::SetSkipHintVisible(bool visible) {
    isSkipHintVisible_ = visible;
    if (skipHintTextObj_) {
        skipHintTextObj_->SetActive(visible);
    }
    if (skipFillObj_) {
        skipFillObj_->SetActive(visible);
    }
    UpdateDynamicLayout();
}

void TutorialHUDComponent::UpdateDynamicLayout() {
    if (!isElementsCreated_) {
        return;
    }
    auto engine = GetEngine();
    const Irufemi::Vector2 res = engine ? engine->GetGameResolution() : kFallbackResolution;

    // 各テキストのローカル描画幅を計測し、必要なパネル横幅を算出
    auto measureWidth = [](const Irufemi::TextRendererComponent* text) -> float {
        if (!text) {
            return 0.0f;
        }
        const auto& minB = text->GetLocalBoundsMin();
        const auto& maxB = text->GetLocalBoundsMax();
        return (std::max)(0.0f, maxB.x - minB.x);
    };

    const float headerW = measureWidth(headerText_);
    const float instructionW = measureWidth(instructionText_);
    const float progressW = measureWidth(progressText_);
    const float skipW = isSkipHintVisible_ ? measureWidth(skipHintText_) : 0.0f;
    const float bottomW = isSkipHintVisible_ ? (progressW + skipW + kBottomTextGap) : progressW;

    const float requiredInnerW = (std::max)({headerW, instructionW, bottomW});
    const float maxPanelW = (std::max)(kMinPanelWidth_, res.x * kMaxPanelWidthRatio);
    currentPanelWidth_ = std::clamp(requiredInnerW + kPanelPadLeft + kPanelPadRight, kMinPanelWidth_, maxPanelW);

    const float halfW = currentPanelWidth_ * 0.5f;
    const float halfH = kPanelHeight_ * 0.5f;
    const float maxInnerW = (std::max)(kMinInnerWidth, currentPanelWidth_ - (kPanelPadLeft + kPanelPadRight));

    // パネル背景・ボーダー・進捗バーの座標とサイズを動的幅へ追従させる
    if (plateSprite_) {
        plateSprite_->SetBaseSize({currentPanelWidth_, kPanelHeight_});
    }
    if (topBorderSprite_) {
        topBorderSprite_->SetBaseSize({currentPanelWidth_, kTopBorderHeight});
    }
    if (leftBarObj_) {
        if (auto t = leftBarObj_->GetTransform()) {
            t->SetPosition({-halfW, 0.0f, 0.0f});
        }
    }
    if (skipFillObj_) {
        if (auto t = skipFillObj_->GetTransform()) {
            t->SetPosition({-halfW, halfH - kSkipFillHeight * 0.5f, 0.0f});
        }
    }
    if (skipFillSprite_) {
        skipFillSprite_->SetBaseSize({currentPanelWidth_ * skipProgress_, kSkipFillHeight});
    }

    // テキストがパネル内幅を超える場合は等比縮小して左寄せ配置する
    auto fitAndPlaceLeft = [&](const std::shared_ptr<Irufemi::GameObject>& obj, float textW, float yPos, float availW) {
        if (!obj) {
            return;
        }
        if (auto t = obj->GetTransform()) {
            t->SetPosition({-halfW + kPanelPadLeft, yPos, 0.0f});
            float s = (textW > availW && textW > 1.0f) ? (availW / textW) : 1.0f;
            t->SetScale({s, s, 1.0f});
        }
    };

    fitAndPlaceLeft(headerTextObj_, headerW, kHeaderTextPosY, maxInnerW);
    fitAndPlaceLeft(instructionTextObj_, instructionW, kInstructionTextPosY, maxInnerW);

    const float maxProgressW =
        isSkipHintVisible_ ? (std::max)(kMinInnerWidth, maxInnerW - skipW - kBottomTextGap) : maxInnerW;
    fitAndPlaceLeft(progressTextObj_, progressW, kProgressTextPosY, maxProgressW);

    if (skipHintTextObj_) {
        if (auto t = skipHintTextObj_->GetTransform()) {
            t->SetPosition({halfW - kSkipHintOffsetRight, kSkipHintPosY, 0.0f});
        }
    }
}

void TutorialHUDComponent::Update() {
    if (!isElementsCreated_) {
        EnsureUIElements();
        if (!isElementsCreated_) {
            return;
        }
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    // 画面解像度への動的追従 ＆ テキスト実測幅によるパネル自動フィット
    const Irufemi::Vector2 res = engine->GetGameResolution();
    auto container = containerObj_.lock();
    if (container) {
        if (auto t = container->GetTransform()) {
            t->SetPosition({res.x * 0.5f, res.y * kContainerPosYRatio, 0.0f});
        }
    }
    if (isVisible_) {
        UpdateDynamicLayout();
    }

    // ステップ達成時のネオングリーン閃光＋微小スケールパンチ演出（実時間ベース）
    float dt = engine->GetRealDeltaTime();
    if (isPromptBlinking_ && clearFlashTimer_ <= 0.0f && progressText_) {
        promptBlinkTimer_ += dt;
        float pulse =
            kPromptBlinkPulseBase + kPromptBlinkPulseAmplitude * std::sin(promptBlinkTimer_ * kPromptBlinkSpeed);
        progressText_->SetColor({
            std::lerp(kPromptBlinkMinColor.x, kPromptBlinkMaxColor.x, pulse),
            std::lerp(kPromptBlinkMinColor.y, kPromptBlinkMaxColor.y, pulse),
            kPromptBlinkMaxColor.z,
            std::lerp(kPromptBlinkMinColor.w, kPromptBlinkMaxColor.w, pulse),
        });
    }
    if (clearFlashTimer_ > 0.0f) {
        clearFlashTimer_ = (std::max)(0.0f, clearFlashTimer_ - dt);
        float rate = clearFlashTimer_ / kClearFlashDuration_;
        Irufemi::Vector4 borderCol = {
            std::lerp(kBorderColor.x, kClearFlashColor.x, rate),
            std::lerp(kBorderColor.y, kClearFlashColor.y, rate),
            std::lerp(kBorderColor.z, kClearFlashColor.z, rate),
            kBorderColor.w,
        };
        if (topBorderSprite_) {
            topBorderSprite_->SetColor(borderCol);
        }
        if (leftBarSprite_) {
            leftBarSprite_->SetColor(borderCol);
        }
        if (container) {
            float punch = 1.0f + kClearPunchAmplitude * std::sin(rate * kPi);
            if (auto t = container->GetTransform()) {
                t->SetScale({punch, punch, 1.0f});
            }
        }
    } else if (container) {
        if (auto t = container->GetTransform()) {
            t->SetScale({1.0f, 1.0f, 1.0f});
        }
    }
}
