#include "Core/GameApplication.h"
#include "Scenes/Pause/PauseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Audio/AudioManager.h"
#include "Input/GameAction.h"
#include "Audio/Sound.h"
#include "Renderer/Font/FontManager.h"
#include "Framework/Utility/CVar.h"
#include "UI/UISound.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include <algorithm>
#include <cmath>

namespace {
// メニュー項目のY座標
constexpr float kMenuStartY = 260.0f;
constexpr float kMenuItemSpacing = 68.0f;

// カラー定数
const Irufemi::Vector4 kColorSelected = {0.2f, 1.0f, 1.0f, 1.0f};     // 発光シアン
const Irufemi::Vector4 kColorUnselected = {0.7f, 0.75f, 0.8f, 0.8f};  // 淡いブルーグレー
const Irufemi::Vector4 kColorTitle = {0.1f, 0.95f, 1.0f, 1.0f};       // ネオンシアン
const Irufemi::Vector4 kColorDarkMask = {0.02f, 0.03f, 0.05f, 0.75f}; // 半透明ダークマスク
} // namespace

PauseScene::PauseScene() = default;

PauseScene::~PauseScene() {
    // ポストプロセスの確実な解除 (RAII保護)
    RemovePausePostProcess();

    // 確実に元のBGM音量を復元
    Irufemi::CVarSystem::SetFloat("a.BGMVolume", originalBGMVolume_);
}

void PauseScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);

    // テキストキャッシュを事前生成
    if (engine) {
        if (auto fm = engine->GetFontManager()) {
            fm->PrecacheText("toro_glitch", L"- PAUSE -");
            fm->PrecacheText("NotoSansJP-Bold", L"RESUME RETRY OPTIONS TITLE QUIT");
        }
    }

    // 現在のBGM音量を退避し、ポーズ中は50%にダッキング
    originalBGMVolume_ = Irufemi::CVarSystem::GetFloat("a.BGMVolume");
    Irufemi::CVarSystem::SetFloat("a.BGMVolume", originalBGMVolume_ * 0.45f);

    CreateUIElements();

    openCooldownTimer_ = 0.2f;
}

void PauseScene::OnEnter() {
    Irufemi::BaseScene::OnEnter();
    openCooldownTimer_ = 0.2f;
    transition_.StartOpen();

    ApplyPausePostProcess();
    ApplyTransition(0.0f); // 初回フレームは非表示・スケール収束から開始

    if (engine_) {
        engine_->SetCursorLocked(false);
    }
}

void PauseScene::OnExit() {
    Irufemi::BaseScene::OnExit();

    RemovePausePostProcess();

    // BGM音量を復元
    Irufemi::CVarSystem::SetFloat("a.BGMVolume", originalBGMVolume_);
}

void PauseScene::OnSuspend() {
    Irufemi::BaseScene::OnSuspend();
    isSuspended_ = true;
    RemovePausePostProcess(); // Options画面とのポストプロセス競合防止
    SetUIVisible(false);      // ポーズUIを非表示にしてOptionsSceneとの文字被りを完全防止
}

void PauseScene::OnResume() {
    Irufemi::BaseScene::OnResume();
    isSuspended_ = false;
    SetUIVisible(true);
    openCooldownTimer_ = 0.2f; // OptionsSceneを閉じた直後の誤入力防止

    transition_.state = ModalTransition::State::Open;
    ApplyPausePostProcess(); // ポーズ画面復帰時にPreUIブラーを再適用
    ApplyTransition(1.0f);

    // オプション画面で変更された可能性のある最新のBGM音量を取得し、ダッキングを再適用
    originalBGMVolume_ = Irufemi::CVarSystem::GetFloat("a.BGMVolume");
    Irufemi::CVarSystem::SetFloat("a.BGMVolume", originalBGMVolume_ * 0.45f);

    if (engine_) {
        engine_->SetCursorLocked(false);
    }
}

void PauseScene::SetUIVisible(bool visible) {
    if (auto obj = darkOverlayObj_.lock()) {
        obj->SetActive(visible);
    }
    if (auto obj = titleObj_.lock()) {
        obj->SetActive(visible);
    }
    for (auto& item : menuItems_) {
        if (auto obj = item.gameObject.lock()) {
            obj->SetActive(visible);
        }
    }
}

void PauseScene::CreateUIElements() {
    // 1. 半透明暗幕オーバーレイ (画面全域)
    auto darkOverlayObj = std::make_shared<Irufemi::GameObject>("Pause_DarkOverlay");
    AddGameObject(darkOverlayObj);
    darkOverlayObj_ = darkOverlayObj;
    Irufemi::Vector2 gameRes = engine_ ? engine_->GetGameResolution() : Irufemi::Vector2{1280.0f, 720.0f};
    if (auto t = darkOverlayObj->GetTransform()) {
        t->SetPosition({gameRes.x * 0.5f, gameRes.y * 0.5f, 5.0f});
    }
    auto sprite = darkOverlayObj->AddComponent<Irufemi::SpriteRendererComponent>();
    if (sprite) {
        sprite->SetTexture("resources/whiteTexture.png");
        sprite->SetBaseSize(gameRes);
        sprite->SetAnchor({0.5f, 0.5f});
        sprite->SetColor(kColorDarkMask);
        sprite->SetLayer(Irufemi::UILayer::Menu);
        sprite->SetSortingOrder(100);
        darkOverlaySprite_ = sprite;
    }
    darkOverlayObj->Initialize();

    // 2. ヘッダータイトル "- PAUSE -"
    auto titleObj = std::make_shared<Irufemi::GameObject>("Pause_HeaderTitle");
    AddGameObject(titleObj);
    titleObj_ = titleObj;
    if (auto t = titleObj->GetTransform()) {
        t->SetPosition({gameRes.x * 0.5f, 150.0f, 0.0f});
    }
    auto titleText = titleObj->AddComponent<Irufemi::TextRendererComponent>();
    if (titleText) {
        titleText->SetFontId("toro_glitch");
        titleText->SetText(L"- PAUSE -");
        titleText->SetBaseScale(56.0f);
        titleText->SetAlignment(Irufemi::TextAlignment::Center);
        titleText->SetColor(kColorTitle);
        titleText->SetLayer(Irufemi::UILayer::Menu);
        titleText->SetSortingOrder(110);
        titleTextComp_ = titleText;
    }
    titleObj->Initialize();

    // 3. メニュー項目リスト（データドリブン設計: 表示テキスト・種別・実行アクションを一元定義）
    struct MenuEntry {
        std::wstring text;
        MenuItem type;
        std::function<void()> action;
    };

    const std::vector<MenuEntry> entries = {
        {L"RESUME", MenuItem::Resume,
         [this]() {
             UISound::PlayCancel();
             transition_.StartClose();
         }},
        {L"RETRY", MenuItem::Retry,
         [this]() {
             UISound::PlayDecide();
             if (engine_) {
                 engine_->SetTimeScale(1.0f);
             }
             if (auto sm = engine_ ? engine_->GetSceneManager() : nullptr) {
                 std::string retryTarget = sm->GetPreviousSceneName();
                 if (retryTarget.empty()) {
                     retryTarget = std::string(GameScenes::InGame);
                 }
                 sm->LoadScene(retryTarget, Irufemi::SceneTransition::Type::RadialBlur, 0.45f,
                               Irufemi::EaseType::EaseInOutQuad, Irufemi::Vector4{0.01f, 0.03f, 0.06f, 1.0f});
             }
         }},
        {L"OPTIONS", MenuItem::Options,
         [this]() {
             UISound::PlayDecide();
             if (auto sm = engine_ ? engine_->GetSceneManager() : nullptr) {
                 sm->PushScene(GameScenes::Options);
             }
         }},
        {L"TITLE", MenuItem::Title,
         [this]() {
             UISound::PlayDecide();
             if (engine_) {
                 engine_->SetTimeScale(1.0f);
             }
             if (auto sm = engine_ ? engine_->GetSceneManager() : nullptr) {
                 sm->TransitionTo(GameScenes::Title, Irufemi::SceneTransition::Type::RadialBlur, 0.6f,
                                  Irufemi::EaseType::EaseInCubic, Irufemi::Vector4{0.01f, 0.03f, 0.06f, 1.0f});
             }
         }},
        {L"QUIT", MenuItem::Quit, [this]() {
             UISound::PlayDecide();
             if (engine_) {
                 engine_->RequestQuit();
             } else {
                 PostQuitMessage(0);
             }
         }}};

    menuItems_.clear();
    const float centerX = (engine_ ? engine_->GetGameResolution().x : 1280.0f) * 0.5f;
    for (size_t i = 0; i < entries.size(); ++i) {
        float y = kMenuStartY + static_cast<float>(i) * kMenuItemSpacing;

        auto itemObj = std::make_shared<Irufemi::GameObject>("Pause_Item_" + std::to_string(i));
        AddGameObject(itemObj);
        if (auto t = itemObj->GetTransform()) {
            t->SetPosition({centerX, y, 0.0f});
        }

        auto textComp = itemObj->AddComponent<Irufemi::TextRendererComponent>();
        if (textComp) {
            textComp->SetFontId("NotoSansJP-Bold");
            textComp->SetText(entries[i].text);
            textComp->SetBaseScale(34.0f);
            textComp->SetAlignment(Irufemi::TextAlignment::Center);
            textComp->SetColor(kColorUnselected);
            textComp->SetLayer(Irufemi::UILayer::Menu);
            textComp->SetSortingOrder(120);
        }
        itemObj->Initialize();

        ItemData data;
        data.text = entries[i].text;
        data.itemType = entries[i].type;
        data.action = entries[i].action;
        data.yPos = y;
        data.gameObject = itemObj;
        data.textComp = textComp;
        data.currentScale = 1.0f;
        menuItems_.push_back(std::move(data));
    }

    selectedIndex_ = 0;
    lastHoveredIndex_ = -1;
    nav_.SetItemCount(static_cast<int>(menuItems_.size()));
    nav_.SetSelectedIndex(0, false);
    nav_.SetOnSelectionChanged([](int) { UISound::PlayCursor(); });
}

void PauseScene::Update() {
    if (isSuspended_) {
        return; // オプション画面表示中は更新しない
    }

    Irufemi::BaseScene::Update();

    if (!engine_) {
        return;
    }

    float dt = engine_->GetRealDeltaTime();

    // --- トランジション演出更新 (Opening: Fade&Scale In / Closing: Fade&Scale Out) ---
    if (transition_.Update(
            dt, [this](float progress) { ApplyTransition(progress); },
            [this]() {
                if (auto sm = engine_->GetSceneManager()) {
                    sm->PopScene();
                }
            })) {
        return; // オープン/クローズ途中は操作入力をガード
    }

    if (openCooldownTimer_ > 0.0f) {
        openCooldownTimer_ -= dt;
        return; // 開いた直後のボタン入力残存ガード
    }

    UpdateInput(dt);
    UpdateSelectionVisuals(dt);
}

void PauseScene::Draw() {
    if (isSuspended_) {
        return; // オプション画面表示中は描画しない（文字被りを完全防止）
    }

    Irufemi::BaseScene::Draw();
}

void PauseScene::UpdateInput(float deltaTime) {
    auto input = engine_->GetInputManager();
    if (!input) {
        return;
    }

    // 1. 即時ポーズ解除判定（ESCキー / Bボタン / STARTボタン）
    if (input->IsCancelPressed() || input->StartPressed()) {
        UISound::PlayCancel();
        transition_.StartClose();
        return;
    }

    // 仮想カーソルの更新
    input->UpdateVirtualCursor(deltaTime);

    // 2. ナビゲーションコントローラーによるキーボード/パッド入力更新（長押しリピート・即時トリガー対応）
    bool navMoved = nav_.Update(input, deltaTime);
    if (navMoved) {
        selectedIndex_ = nav_.GetSelectedIndex();
        // 仮想カーソルを選択項目位置へスナップ同期
        if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(menuItems_.size())) {
            if (auto obj = menuItems_[selectedIndex_].gameObject.lock()) {
                if (auto t = obj->GetTransform()) {
                    input->SetVirtualCursorPosition({t->GetPosition().x, t->GetPosition().y});
                }
            }
        }
    }

    // 3. マウス/仮想カーソルによるホバー判定（navMoved直後は上書きせず、複数ヒット時はY距離最小を採用）
    const auto& cursorPos = input->GetVirtualCursorPosition();
    int mouseHoveredIndex = -1;
    float bestDistY = 1e9f;
    for (size_t i = 0; i < menuItems_.size(); ++i) {
        if (IsCursorOverItem(static_cast<int>(i), cursorPos)) {
            float distY = std::abs(cursorPos.y - menuItems_[i].yPos);
            if (distY < bestDistY) {
                bestDistY = distY;
                mouseHoveredIndex = static_cast<int>(i);
            }
        }
    }

    if (!navMoved && mouseHoveredIndex >= 0) {
        if (nav_.TrySetHoveredIndex(mouseHoveredIndex, input)) {
            selectedIndex_ = nav_.GetSelectedIndex();
        }
    }

    // 4. 決定判定（キーボード/パッドのフォーカス決定を最優先し、カーソル位置での誤上書きを防止）
    bool isMouseClick = input->IsMouseButtonPressed(Irufemi::Mouse::Button::Left) || input->IsKeyPressed(VK_LBUTTON);
    bool isDecide = false;
    if (!isMouseClick) {
        isDecide = InputHelper::IsActionPressed(input, GameAction::UI_Submit);
    }
    if (isDecide) {
        if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(menuItems_.size())) {
            ExecuteAction(selectedIndex_);
        }
        return;
    }

    // カーソル押下開始の追跡
    if (input->IsCursorActionPressed()) {
        pressedItemIndex_ = -1;
        if (mouseHoveredIndex >= 0) {
            pressedItemIndex_ = mouseHoveredIndex;
            nav_.SetSelectedIndex(mouseHoveredIndex);
            selectedIndex_ = mouseHoveredIndex;
            isDecide = true; // 即時レスポンス
        }
    }

    // 解放瞬間の確定（Drag-outキャンセル対応）
    if (input->IsCursorActionReleased()) {
        if (pressedItemIndex_ >= 0 && IsCursorOverItem(pressedItemIndex_, cursorPos)) {
            nav_.SetSelectedIndex(pressedItemIndex_);
            selectedIndex_ = pressedItemIndex_;
            isDecide = true;
        }
        pressedItemIndex_ = -1;
    }

    if (isDecide) {
        if (selectedIndex_ >= 0 && selectedIndex_ < static_cast<int>(menuItems_.size())) {
            ExecuteAction(selectedIndex_);
        }
    }
}

void PauseScene::UpdateSelectionVisuals(float deltaTime) {
    for (size_t i = 0; i < menuItems_.size(); ++i) {
        auto& item = menuItems_[i];
        auto textComp = item.textComp.lock();
        if (!textComp) {
            continue;
        }

        bool isSelected = (static_cast<int>(i) == selectedIndex_);
        float targetScale = isSelected ? 1.15f : 1.0f;
        // スムーズなイージング補間
        item.currentScale += (targetScale - item.currentScale) * std::clamp(deltaTime * 15.0f, 0.0f, 1.0f);

        textComp->SetBaseScale(34.0f * item.currentScale);
        textComp->SetColor(isSelected ? kColorSelected : kColorUnselected);
    }
}

void PauseScene::ExecuteAction(int index) {
    if (index >= 0 && index < static_cast<int>(menuItems_.size())) {
        if (menuItems_[index].action) {
            menuItems_[index].action();
        }
    }
}

void PauseScene::ExecuteAction(MenuItem item) {
    for (const auto& menuItem : menuItems_) {
        if (menuItem.itemType == item) {
            if (menuItem.action) {
                menuItem.action();
            }
            break;
        }
    }
}

bool PauseScene::IsCursorOverItem(int index, const Irufemi::Vector2& cursorPos) const {
    if (index < 0 || index >= static_cast<int>(menuItems_.size())) {
        return false;
    }

    const auto& item = menuItems_[index];
    auto gameObj = item.gameObject.lock();
    auto textComp = item.textComp.lock();
    if (!gameObj || !textComp) {
        return false;
    }

    auto transform = gameObj->GetTransform();
    if (!transform) {
        return false;
    }

    const auto& pos = transform->GetPosition();
    const auto& scale = transform->GetScale();
    const auto& minB = textComp->GetLocalBoundsMin();
    const auto& maxB = textComp->GetLocalBoundsMax();

    // テキスト幾何バウンディングボックスが有効な場合
    if (minB.x != maxB.x && minB.y != maxB.y) {
        const float kPadX = 22.0f;
        const float kPadY = 12.0f;

        float left = pos.x + (minB.x - kPadX) * scale.x;
        float right = pos.x + (maxB.x + kPadX) * scale.x;
        float top = pos.y + (minB.y - kPadY) * scale.y;
        float bottom = pos.y + (maxB.y + kPadY) * scale.y;

        return (cursorPos.x >= left && cursorPos.x <= right && cursorPos.y >= top && cursorPos.y <= bottom);
    }

    // フォールバック
    float halfW = 140.0f * scale.x;
    float halfH = 26.0f * scale.y;
    return (std::abs(cursorPos.x - pos.x) <= halfW && std::abs(cursorPos.y - pos.y) <= halfH);
}

void PauseScene::ApplyPausePostProcess() {
    if (isPostProcessActive_) {
        return;
    }
    if (!engine_) {
        return;
    }
    auto ppm = engine_->GetPostProcessManager();
    if (!ppm) {
        return;
    }

    // 1. カワセブラー (PreUIレイヤー: UIの背後の3Dワールドのみを美しくボカす)
    ppm->AddActiveMode(Irufemi::PostProcessMode::DualKawaseBlur, Irufemi::PostProcessManager::Layer::PreUI);
    auto& kawase = ppm->GetDualKawaseBlurParams();
    kawase.blurRadius = 1.35f;
    kawase.intensity = 1.0f;
    kawase.iterationCount = 3;

    // 2. ビネット (PreUIレイヤー: 下位シーンの既存ビネット状態を退避し、非破壊にオーバーライド)
    prevVignetteActive_ =
        ppm->HasActiveMode(Irufemi::PostProcessMode::Vignette, Irufemi::PostProcessManager::Layer::PreUI);
    {
        const auto& currentVig = ppm->GetVignetteParams();
        prevVignetteColor_ = currentVig.color;
        prevVignetteRadius_ = currentVig.radius;
        prevVignetteSoftness_ = currentVig.softness;
    }
    if (!prevVignetteActive_) {
        ppm->AddActiveMode(Irufemi::PostProcessMode::Vignette, Irufemi::PostProcessManager::Layer::PreUI);
    }
    auto& vig = ppm->GetVignetteParams();
    vig.radius = 0.85f;
    vig.softness = 0.45f;
    vig.color = {0.0f, 0.0f, 0.0f, 0.65f};

    isPostProcessActive_ = true;
}

void PauseScene::RemovePausePostProcess() {
    if (!isPostProcessActive_) {
        return;
    }
    if (engine_) {
        if (auto ppm = engine_->GetPostProcessManager()) {
            ppm->RemoveActiveMode(Irufemi::PostProcessMode::DualKawaseBlur);
            auto& vig = ppm->GetVignetteParams();
            vig.color = prevVignetteColor_;
            vig.radius = prevVignetteRadius_;
            vig.softness = prevVignetteSoftness_;
            if (!prevVignetteActive_) {
                ppm->RemoveActiveMode(Irufemi::PostProcessMode::Vignette);
            }
        }
    }
    prevVignetteActive_ = false;
    isPostProcessActive_ = false;
}

void PauseScene::ApplyTransition(float progress) {
    // 1. 暗幕オーバーレイのアルファ補間
    if (auto sprite = darkOverlaySprite_.lock()) {
        sprite->SetColor({kColorDarkMask.x, kColorDarkMask.y, kColorDarkMask.z, kColorDarkMask.w * progress});
    }

    // 2. カワセブラー & ビネットの動的強度補間 (PreUIレイヤー)
    if (engine_) {
        if (auto ppm = engine_->GetPostProcessManager()) {
            if (isPostProcessActive_) {
                auto& kawase = ppm->GetDualKawaseBlurParams();
                kawase.intensity = progress;
                kawase.blurRadius = 1.35f * progress;

                auto& vig = ppm->GetVignetteParams();
                if (prevVignetteActive_) {
                    constexpr Irufemi::Vector4 kPauseVigColor = {0.0f, 0.0f, 0.0f, 0.65f};
                    vig.color = {std::lerp(prevVignetteColor_.x, kPauseVigColor.x, progress),
                                 std::lerp(prevVignetteColor_.y, kPauseVigColor.y, progress),
                                 std::lerp(prevVignetteColor_.z, kPauseVigColor.z, progress),
                                 std::lerp(prevVignetteColor_.w, kPauseVigColor.w, progress)};
                    vig.radius = std::lerp(prevVignetteRadius_, 0.85f, progress);
                    vig.softness = std::lerp(prevVignetteSoftness_, 0.45f, progress);
                } else {
                    vig.color = {0.0f, 0.0f, 0.0f, 0.65f * progress};
                }
            }
        }
    }

    // 3. UIテキスト群を中心から弾性スケールイン/アウト (0.92 -> 1.0)
    Irufemi::Vector2 gameRes = engine_ ? engine_->GetGameResolution() : Irufemi::Vector2{1280.0f, 720.0f};
    const Irufemi::Vector3 center{gameRes.x * 0.5f, gameRes.y * 0.5f, 0.0f};
    float scaleMul = std::lerp(0.92f, 1.0f, progress);

    auto titleObj = titleObj_.lock();
    auto titleTextComp = titleTextComp_.lock();
    if (titleObj && titleTextComp) {
        if (auto t = titleObj->GetTransform()) {
            Irufemi::Vector3 basePos{center.x, 150.0f, 0.0f};
            Irufemi::Vector3 offset = basePos - center;
            t->SetPosition(center + offset * scaleMul);
        }
        titleTextComp->SetColor({kColorTitle.x, kColorTitle.y, kColorTitle.z, kColorTitle.w * progress});
        titleTextComp->SetBaseScale(56.0f * scaleMul);
    }

    for (size_t i = 0; i < menuItems_.size(); ++i) {
        auto& item = menuItems_[i];
        auto gameObj = item.gameObject.lock();
        auto textComp = item.textComp.lock();
        if (!gameObj || !textComp) {
            continue;
        }
        if (auto t = gameObj->GetTransform()) {
            Irufemi::Vector3 basePos{center.x, item.yPos, 0.0f};
            Irufemi::Vector3 offset = basePos - center;
            t->SetPosition(center + offset * scaleMul);
        }

        bool isSelected = (static_cast<int>(i) == selectedIndex_);
        const auto& baseColor = isSelected ? kColorSelected : kColorUnselected;
        textComp->SetColor({baseColor.x, baseColor.y, baseColor.z, baseColor.w * progress});
        textComp->SetBaseScale(34.0f * item.currentScale * scaleMul);
    }
}
