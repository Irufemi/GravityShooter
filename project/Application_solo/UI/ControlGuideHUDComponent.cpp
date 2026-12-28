#include "UI/ControlGuideHUDComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include <cstdint>

namespace {
// コンテナ配置座標・パネルサイズ
constexpr float kContainerPosX = 315.0f;
constexpr float kContainerBottomMarginY = 55.0f;
constexpr float kFallbackContainerPosY = 665.0f;
constexpr float kPanelWidth = 600.0f;
constexpr float kPanelHeight = 76.0f;

// 深度 (Z)・ボーダー/バー寸法
constexpr float kPlateDepthZ = 2.0f;
constexpr float kAccentDepthZ = 1.5f;
constexpr float kTopBorderThickness = 1.5f;
constexpr float kLeftBarWidth = 3.0f;

// テキスト配置・スケール・描画順
constexpr float kTextLeftPadding = 18.0f;
constexpr float kHeaderTextPosY = -24.0f;
constexpr float kRow1TextPosY = -4.0f;
constexpr float kRow2TextPosY = 18.0f;
constexpr float kHeaderTextScale = 10.0f;
constexpr float kRowTextScale = 11.0f;
constexpr int32_t kTextSortingOrder = 5;

// カラー (RGBA)
const Irufemi::Vector4 kPlateColor = {0.02f, 0.04f, 0.07f, 0.65f};
const Irufemi::Vector4 kTopBorderColor = {0.30f, 0.85f, 1.00f, 0.60f};
const Irufemi::Vector4 kLeftBarColor = {0.30f, 0.85f, 1.00f, 0.80f};
const Irufemi::Vector4 kHeaderTextColor = {0.40f, 0.85f, 1.00f, 0.75f};
const Irufemi::Vector4 kRow1TextColor = {0.90f, 0.95f, 1.00f, 0.95f};
const Irufemi::Vector4 kRow2TextColor = {0.75f, 0.82f, 0.92f, 0.85f};
} // namespace

ControlGuideHUDComponent::ControlGuideHUDComponent() = default;
ControlGuideHUDComponent::~ControlGuideHUDComponent() = default;

void ControlGuideHUDComponent::Initialize() {
    EnsureUIElements();
}

void ControlGuideHUDComponent::Start() {
    EnsureUIElements();
}

ControlGuideHUDComponent* ControlGuideHUDComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    if (auto obj = scene->FindGameObject("HUD_ControlGuideContainer")) {
        if (auto comp = obj->GetComponent<ControlGuideHUDComponent>()) {
            return comp;
        }
    }
    auto hudObj = std::make_shared<Irufemi::GameObject>("HUD_ControlGuideContainer");
    scene->AddGameObject(hudObj);
    auto comp = hudObj->AddComponent<ControlGuideHUDComponent>();
    hudObj->Initialize();
    return comp.get();
}

void ControlGuideHUDComponent::EnsureUIElements() {
    if (isElementsCreated_) {
        return;
    }
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    auto container = gameObject_->shared_from_this();
    containerObj_ = container;

    const float halfW = kPanelWidth * 0.5f;
    const float halfH = kPanelHeight * 0.5f;

    // 1. 半透明ダークネイビー・バックプレート (Z: 2.0f)
    plateObj_ = std::make_shared<Irufemi::GameObject>("Guide_Backplate");
    scene->AddGameObject(plateObj_);
    container->AddChild(plateObj_);
    if (auto t = plateObj_->GetTransform()) {
        t->SetPosition({0.0f, 0.0f, kPlateDepthZ});
    }
    plateSprite_ = plateObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    plateSprite_->SetBaseSize({kPanelWidth, kPanelHeight});
    plateSprite_->SetAnchor({0.5f, 0.5f});
    plateSprite_->SetColor(kPlateColor);
    plateObj_->Initialize();

    // 2. 上部ボーダーライン (厚さ 1.5px, Z: 1.5f)
    topBorderObj_ = std::make_shared<Irufemi::GameObject>("Guide_TopBorder");
    scene->AddGameObject(topBorderObj_);
    container->AddChild(topBorderObj_);
    if (auto t = topBorderObj_->GetTransform()) {
        t->SetPosition({0.0f, -halfH, kAccentDepthZ});
    }
    topBorderSprite_ = topBorderObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    topBorderSprite_->SetBaseSize({kPanelWidth, kTopBorderThickness});
    topBorderSprite_->SetAnchor({0.5f, 0.5f});
    topBorderSprite_->SetColor(kTopBorderColor);
    topBorderObj_->Initialize();

    // 3. 左端アクセントバー (厚さ 3.0px, Z: 1.5f)
    leftBarObj_ = std::make_shared<Irufemi::GameObject>("Guide_LeftBar");
    scene->AddGameObject(leftBarObj_);
    container->AddChild(leftBarObj_);
    if (auto t = leftBarObj_->GetTransform()) {
        t->SetPosition({-halfW, 0.0f, kAccentDepthZ});
    }
    leftBarSprite_ = leftBarObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    leftBarSprite_->SetBaseSize({kLeftBarWidth, kPanelHeight});
    leftBarSprite_->SetAnchor({0.5f, 0.5f});
    leftBarSprite_->SetColor(kLeftBarColor);
    leftBarObj_->Initialize();

    // 4. ヘッダーテキスト (日本語＋英語)
    headerTextObj_ = std::make_shared<Irufemi::GameObject>("Guide_HeaderText");
    scene->AddGameObject(headerTextObj_);
    container->AddChild(headerTextObj_);
    if (auto t = headerTextObj_->GetTransform()) {
        t->SetPosition({-halfW + kTextLeftPadding, kHeaderTextPosY, 0.0f});
    }
    headerText_ = headerTextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    headerText_->SetFontId(fontId_);
    headerText_->SetText(L"// FCS CONTROLS: 操作システム");
    headerText_->SetBaseScale(kHeaderTextScale);
    headerText_->SetLayer(Irufemi::UILayer::GameHUD);
    headerText_->SetSortingOrder(kTextSortingOrder);
    headerText_->SetAlignment(Irufemi::TextAlignment::Left);
    headerText_->SetColor(kHeaderTextColor);
    headerTextObj_->Initialize();

    // 5. 操作行 1: ガレキ引き寄せ ＆ ロックオン ＆ 一斉射撃
    row1TextObj_ = std::make_shared<Irufemi::GameObject>("Guide_Row1Text");
    scene->AddGameObject(row1TextObj_);
    container->AddChild(row1TextObj_);
    if (auto t = row1TextObj_->GetTransform()) {
        t->SetPosition({-halfW + kTextLeftPadding, kRow1TextPosY, 0.0f});
    }
    row1Text_ = row1TextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    row1Text_->SetFontId(fontId_);
    row1Text_->SetText(L"[E / LT] ガレキ引寄    [右クリック / RB] ロックオン    [左クリック / RT] 一斉射撃");
    row1Text_->SetBaseScale(kRowTextScale);
    row1Text_->SetLayer(Irufemi::UILayer::GameHUD);
    row1Text_->SetSortingOrder(kTextSortingOrder);
    row1Text_->SetAlignment(Irufemi::TextAlignment::Left);
    row1Text_->SetColor(kRow1TextColor);
    row1TextObj_->Initialize();

    // 6. 操作行 2: ロック解除 ＆ 飛行移動 ＆ ポーズ
    row2TextObj_ = std::make_shared<Irufemi::GameObject>("Guide_Row2Text");
    scene->AddGameObject(row2TextObj_);
    container->AddChild(row2TextObj_);
    if (auto t = row2TextObj_->GetTransform()) {
        t->SetPosition({-halfW + kTextLeftPadding, kRow2TextPosY, 0.0f});
    }
    row2Text_ = row2TextObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    row2Text_->SetFontId(fontId_);
    row2Text_->SetText(L"[Shift / Space / X] 重力シフト   [R / B] ロック解除   [WASD / L] 移動   [ESC] ポーズ");
    row2Text_->SetBaseScale(kRowTextScale);
    row2Text_->SetLayer(Irufemi::UILayer::GameHUD);
    row2Text_->SetSortingOrder(kTextSortingOrder);
    row2Text_->SetAlignment(Irufemi::TextAlignment::Left);
    row2Text_->SetColor(kRow2TextColor);
    row2TextObj_->Initialize();

    isElementsCreated_ = true;
    UpdateLayout();
}

void ControlGuideHUDComponent::UpdateLayout() {
    auto container = containerObj_.lock();
    if (!container) {
        return;
    }
    auto engine = GetEngine();
    const float posY = engine ? (engine->GetGameResolution().y - kContainerBottomMarginY) : kFallbackContainerPosY;
    if (auto t = container->GetTransform()) {
        t->SetPosition({kContainerPosX, posY, 0.0f});
    }
}

void ControlGuideHUDComponent::Update() {
    UpdateLayout();
}

void ControlGuideHUDComponent::SetVisible(bool visible) {
    isVisible_ = visible;
    if (auto container = containerObj_.lock()) {
        container->SetActive(visible);
    }
}
