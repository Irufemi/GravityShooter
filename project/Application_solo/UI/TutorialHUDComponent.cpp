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

    // チュートリアル中に切り替わる全文字列を事前キャッシュし、初回文字生成ヒッチを根絶
    fm->PrecacheTextSync(fontId_, L"// FCS CALIBRATION 01 / 03 : 重力捕捉");
    fm->PrecacheTextSync(fontId_, L"// FCS CALIBRATION 02 / 03 : 質量投擲");
    fm->PrecacheTextSync(fontId_, L"// FCS CALIBRATION 03 / 03 : マルチロック一斉掃射");
    fm->PrecacheTextSync(fontId_, L"// FCS CALIBRATION COMPLETE");
    fm->PrecacheTextSync(fontId_, L"[E / LT] 浮遊質量（瓦礫）を 3個 回収せよ");
    fm->PrecacheTextSync(fontId_, L"[左クリック / RT] 標的を狙い 瓦礫を投擲せよ");
    fm->PrecacheTextSync(fontId_, L"[右クリック / RB] で複数ロック → [左クリック / RT] 一斉投擲");
    fm->PrecacheTextSync(fontId_, L"マルチロック捕捉中 — [左クリック / RT] で一斉投擲");
    fm->PrecacheTextSync(fontId_, L"火器管制システム較正完了 — STAGE 1 へ出撃");
    fm->PrecacheTextSync(fontId_, L"CALIBRATION OK // 左上 DEBRIS 残量インジケータ同期完了");
    fm->PrecacheTextSync(fontId_, L"TARGET DESTROYED // 残骸質量ドロップ確認 — 再回収可能");
    fm->PrecacheTextSync(fontId_, L"EXCELLENT MULTI-LOCK // STAGE 1 へ出撃");
    fm->PrecacheTextSync(fontId_, L"PROGRESS [ ■ □ ] 0123 / 3 TARGET STATUS : 標的を撃破 V字編隊 残り機体 LOCKED");
    fm->PrecacheTextSync(fontId_, L"浮遊質量を捕捉して回収せよ CALIBRATION COMPLETE TARGET DESTROYED");
    fm->PrecacheTextSync(fontId_, L">> PRESS [E / LT] 浮遊質量を捕捉して再開 <<");
    fm->PrecacheTextSync(fontId_, L">> PRESS [SPACE / ENTER / A] 次へ進む <<");
    fm->PrecacheTextSync(fontId_, L">> PRESS [SPACE / ENTER / A] STAGE 1 へ出撃 <<");
    fm->PrecacheTextSync(fontId_, L"// FCS TACTICAL ALERT : SHIELDED TARGET");
    fm->PrecacheTextSync(fontId_, L"シールド展開中は本体防御 — 瓦礫投擲で破壊、または [E / LT] で強奪せよ");
    fm->PrecacheTextSync(fontId_, L"SHIELD DETECTED // 強奪すれば自機の弾として即座に撃ち返せる");
    fm->PrecacheTextSync(fontId_, L">> PRESS [E / LT] / [SPACE] 戦闘再開 <<");
    fm->PrecacheTextSync(fontId_, L"[TAB / BACK 長押し] スキップ");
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

    containerObj_ = gameObject_->shared_from_this();
    const Irufemi::Vector2 res = engine->GetGameResolution();
    if (auto t = containerObj_->GetTransform()) {
        t->SetPosition({res.x * 0.5f, res.y * 0.13f, 0.0f});
    }

    const float halfW = currentPanelWidth_ * 0.5f;
    const float halfH = kPanelHeight_ * 0.5f;

    // 1. 半透明ダークネイビー・バックプレート (TopMost sortingOrder = 10)
    plateObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_Backplate");
    scene->AddGameObject(plateObj_);
    containerObj_->AddChild(plateObj_);
    if (auto t = plateObj_->GetTransform()) {
        t->SetPosition({0.0f, 0.0f, 0.0f});
    }
    plateSprite_ = plateObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    plateSprite_->SetBaseSize({currentPanelWidth_, kPanelHeight_});
    plateSprite_->SetAnchor({0.5f, 0.5f});
    plateSprite_->SetColor({0.02f, 0.04f, 0.08f, 0.80f});
    plateSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    plateSprite_->SetSortingOrder(10);
    plateObj_->Initialize();

    // 2. 上部ボーダーライン (TopMost sortingOrder = 11)
    topBorderObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_TopBorder");
    scene->AddGameObject(topBorderObj_);
    containerObj_->AddChild(topBorderObj_);
    if (auto t = topBorderObj_->GetTransform()) {
        t->SetPosition({0.0f, -halfH, 0.0f});
    }
    topBorderSprite_ = topBorderObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    topBorderSprite_->SetBaseSize({currentPanelWidth_, 2.5f});
    topBorderSprite_->SetAnchor({0.5f, 0.5f});
    topBorderSprite_->SetColor({0.25f, 0.90f, 1.00f, 0.95f});
    topBorderSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    topBorderSprite_->SetSortingOrder(11);
    topBorderObj_->Initialize();

    // 3. 左端アクセントバー (TopMost sortingOrder = 11)
    leftBarObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_LeftBar");
    scene->AddGameObject(leftBarObj_);
    containerObj_->AddChild(leftBarObj_);
    if (auto t = leftBarObj_->GetTransform()) {
        t->SetPosition({-halfW, 0.0f, 0.0f});
    }
    leftBarSprite_ = leftBarObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    leftBarSprite_->SetBaseSize({4.0f, kPanelHeight_});
    leftBarSprite_->SetAnchor({0.5f, 0.5f});
    leftBarSprite_->SetColor({0.25f, 0.90f, 1.00f, 0.95f});
    leftBarSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    leftBarSprite_->SetSortingOrder(11);
    leftBarObj_->Initialize();

    // 4. スキップ長押し進捗バー（下部）
    skipFillObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_SkipFill");
    scene->AddGameObject(skipFillObj_);
    containerObj_->AddChild(skipFillObj_);
    if (auto t = skipFillObj_->GetTransform()) {
        t->SetPosition({-halfW, halfH - 2.0f, 0.0f});
    }
    skipFillSprite_ = skipFillObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    skipFillSprite_->SetBaseSize({0.0f, 4.0f});
    skipFillSprite_->SetAnchor({0.0f, 0.5f});
    skipFillSprite_->SetColor({1.0f, 0.85f, 0.25f, 0.95f});
    skipFillSprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    skipFillSprite_->SetSortingOrder(12);
    skipFillObj_->Initialize();

    // 5. ヘッダーテキスト（ステップ名）
    headerTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_HeaderText");
    scene->AddGameObject(headerTextObj_);
    containerObj_->AddChild(headerTextObj_);
    if (auto t = headerTextObj_->GetTransform()) {
        t->SetPosition({-halfW + 22.0f, -36.0f, 0.0f});
    }
    headerText_ = headerTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    headerText_->SetFontId(fontId_);
    headerText_->SetText(L"// TUTORIAL");
    headerText_->SetBaseScale(13.0f);
    headerText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    headerText_->SetSortingOrder(15);
    headerText_->SetAlignment(Irufemi::TextAlignment::Left);
    headerText_->SetColor({0.35f, 0.90f, 1.00f, 0.95f});
    headerTextObj_->Initialize();

    // 6. メイン操作指示テキスト
    instructionTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_InstructionText");
    scene->AddGameObject(instructionTextObj_);
    containerObj_->AddChild(instructionTextObj_);
    if (auto t = instructionTextObj_->GetTransform()) {
        t->SetPosition({-halfW + 22.0f, -6.0f, 0.0f});
    }
    instructionText_ = instructionTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    instructionText_->SetFontId(fontId_);
    instructionText_->SetText(L"");
    instructionText_->SetBaseScale(20.0f);
    instructionText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    instructionText_->SetSortingOrder(15);
    instructionText_->SetAlignment(Irufemi::TextAlignment::Left);
    instructionText_->SetColor({0.96f, 0.98f, 1.00f, 1.00f});
    instructionTextObj_->Initialize();

    // 7. 進捗インジケータテキスト
    progressTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_ProgressText");
    scene->AddGameObject(progressTextObj_);
    containerObj_->AddChild(progressTextObj_);
    if (auto t = progressTextObj_->GetTransform()) {
        t->SetPosition({-halfW + 22.0f, 26.0f, 0.0f});
    }
    progressText_ = progressTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    progressText_->SetFontId(fontId_);
    progressText_->SetText(L"");
    progressText_->SetBaseScale(15.0f);
    progressText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    progressText_->SetSortingOrder(15);
    progressText_->SetAlignment(Irufemi::TextAlignment::Left);
    progressText_->SetColor({0.85f, 0.94f, 1.00f, 0.95f});
    progressTextObj_->Initialize();

    // 8. スキップ案内（パネル右下）
    skipHintTextObj_ = std::make_shared<Irufemi::GameObject>("Tutorial_SkipHintText");
    scene->AddGameObject(skipHintTextObj_);
    containerObj_->AddChild(skipHintTextObj_);
    if (auto t = skipHintTextObj_->GetTransform()) {
        t->SetPosition({halfW - 18.0f, 30.0f, 0.0f});
    }
    skipHintText_ = skipHintTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    skipHintText_->SetFontId(fontId_);
    skipHintText_->SetText(L"[TAB / BACK 長押し] スキップ");
    skipHintText_->SetBaseScale(11.0f);
    skipHintText_->SetLayer(Irufemi::UILayer::SystemOverlay);
    skipHintText_->SetSortingOrder(15);
    skipHintText_->SetAlignment(Irufemi::TextAlignment::Right);
    skipHintText_->SetColor({0.68f, 0.78f, 0.88f, 0.80f});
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
        progressText_->SetColor({0.85f, 0.94f, 1.00f, 0.95f});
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
        progressText_->SetColor({0.30f, 1.00f, 0.65f, 1.00f});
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
        progressText_->SetColor({0.85f, 0.94f, 1.00f, 0.95f});
    }
}

void TutorialHUDComponent::SetSkipProgress(float progress) {
    skipProgress_ = std::clamp(progress, 0.0f, 1.0f);
    if (skipFillSprite_) {
        skipFillSprite_->SetBaseSize({currentPanelWidth_ * skipProgress_, 4.0f});
    }
}

void TutorialHUDComponent::SetVisible(bool visible) {
    isVisible_ = visible;
    if (containerObj_) {
        containerObj_->SetActive(visible);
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
    const Irufemi::Vector2 res = engine ? engine->GetGameResolution() : Irufemi::Vector2{1280.0f, 720.0f};

    auto measureWidth = [](const Irufemi::TextRendererComponent* text) -> float {
        if (!text) {
            return 0.0f;
        }
        const auto& minB = text->GetLocalBoundsMin();
        const auto& maxB = text->GetLocalBoundsMax();
        return (std::max)(0.0f, maxB.x - minB.x);
    };

    constexpr float kPadLeft = 24.0f;
    constexpr float kPadRight = 24.0f;
    constexpr float kBottomGap = 28.0f;

    const float headerW = measureWidth(headerText_);
    const float instructionW = measureWidth(instructionText_);
    const float progressW = measureWidth(progressText_);
    const float skipW = isSkipHintVisible_ ? measureWidth(skipHintText_) : 0.0f;
    const float bottomW = isSkipHintVisible_ ? (progressW + skipW + kBottomGap) : progressW;

    const float requiredInnerW = (std::max)({headerW, instructionW, bottomW});
    const float maxPanelW = (std::max)(kMinPanelWidth_, res.x * 0.88f);
    currentPanelWidth_ = std::clamp(requiredInnerW + kPadLeft + kPadRight, kMinPanelWidth_, maxPanelW);

    const float halfW = currentPanelWidth_ * 0.5f;
    const float halfH = kPanelHeight_ * 0.5f;
    const float maxInnerW = (std::max)(120.0f, currentPanelWidth_ - (kPadLeft + kPadRight));

    if (plateSprite_) {
        plateSprite_->SetBaseSize({currentPanelWidth_, kPanelHeight_});
    }
    if (topBorderSprite_) {
        topBorderSprite_->SetBaseSize({currentPanelWidth_, 2.5f});
    }
    if (leftBarObj_) {
        if (auto t = leftBarObj_->GetTransform()) {
            t->SetPosition({-halfW, 0.0f, 0.0f});
        }
    }
    if (skipFillObj_) {
        if (auto t = skipFillObj_->GetTransform()) {
            t->SetPosition({-halfW, halfH - 2.0f, 0.0f});
        }
    }
    if (skipFillSprite_) {
        skipFillSprite_->SetBaseSize({currentPanelWidth_ * skipProgress_, 4.0f});
    }

    auto fitAndPlaceLeft = [&](const std::shared_ptr<Irufemi::GameObject>& obj, float textW, float yPos,
                               float availW) {
        if (!obj) {
            return;
        }
        if (auto t = obj->GetTransform()) {
            t->SetPosition({-halfW + kPadLeft, yPos, 0.0f});
            float s = (textW > availW && textW > 1.0f) ? (availW / textW) : 1.0f;
            t->SetScale({s, s, 1.0f});
        }
    };

    fitAndPlaceLeft(headerTextObj_, headerW, -36.0f, maxInnerW);
    fitAndPlaceLeft(instructionTextObj_, instructionW, -6.0f, maxInnerW);

    const float maxProgressW = isSkipHintVisible_ ? (std::max)(120.0f, maxInnerW - skipW - kBottomGap) : maxInnerW;
    fitAndPlaceLeft(progressTextObj_, progressW, 26.0f, maxProgressW);

    if (skipHintTextObj_) {
        if (auto t = skipHintTextObj_->GetTransform()) {
            t->SetPosition({halfW - 18.0f, 30.0f, 0.0f});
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
    if (containerObj_) {
        if (auto t = containerObj_->GetTransform()) {
            t->SetPosition({res.x * 0.5f, res.y * 0.13f, 0.0f});
        }
    }
    if (isVisible_) {
        UpdateDynamicLayout();
    }

    // ステップ達成時のネオングリーン閃光＋微小スケールパンチ演出（実時間ベース）
    float dt = engine->GetRealDeltaTime();
    if (isPromptBlinking_ && clearFlashTimer_ <= 0.0f && progressText_) {
        promptBlinkTimer_ += dt;
        float pulse = 0.55f + 0.45f * std::sin(promptBlinkTimer_ * 6.0f);
        progressText_->SetColor({
            std::lerp(0.25f, 1.00f, pulse),
            std::lerp(0.88f, 1.00f, pulse),
            1.00f,
            std::lerp(0.65f, 1.00f, pulse),
        });
    }
    if (clearFlashTimer_ > 0.0f) {
        clearFlashTimer_ = (std::max)(0.0f, clearFlashTimer_ - dt);
        float rate = clearFlashTimer_ / kClearFlashDuration_;
        Irufemi::Vector4 borderCol = {
            std::lerp(0.25f, 0.30f, rate),
            std::lerp(0.90f, 1.00f, rate),
            std::lerp(1.00f, 0.65f, rate),
            0.95f,
        };
        if (topBorderSprite_) {
            topBorderSprite_->SetColor(borderCol);
        }
        if (leftBarSprite_) {
            leftBarSprite_->SetColor(borderCol);
        }
        if (containerObj_) {
            float punch = 1.0f + 0.06f * std::sin(rate * 3.14159265f);
            if (auto t = containerObj_->GetTransform()) {
                t->SetScale({punch, punch, 1.0f});
            }
        }
    } else if (containerObj_) {
        if (auto t = containerObj_->GetTransform()) {
            t->SetScale({1.0f, 1.0f, 1.0f});
        }
    }
}
