#include "Scenes/Options/OptionsScene.h"
#include <cstdint>
#include "Framework/Scene/SceneSerializer.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Component/UI/ButtonComponent.h"
#include "Framework/Component/UI/SliderComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Framework/Component/Renderer/Primitive2DRendererComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Utility/CVar.h"
#include "Audio/AudioManager.h"
#include "Audio/Sound.h"
#include "Framework/GameObject/GameObject.h"
#include "Core/Utility/Log.h"
#include "Platform/Input/InputManager.h"
#include "Renderer/Font/FontManager.h"
#include "Input/GameAction.h"
#include "UI/UISound.h"
#include <algorithm>
#include <cmath>
#include <functional>

using namespace Irufemi;

namespace {
// 感度マッピング定数（250.0f 〜 1250.0f、基準 650.0f = 0.4x）
constexpr float kMinCursorSpeed = 250.0f;
constexpr float kMaxCursorSpeed = 1250.0f;
constexpr float kDefaultCursorSpeed = 650.0f;

// 画面オープン直後の入力ガード時間（秒）
constexpr float kOpenCooldownDuration = 0.15f;

// CLOSEボタンの見た目設定
const Irufemi::Vector4 kCloseButtonHoverColor = {0.15f, 0.55f, 0.75f, 1.0f};
const Irufemi::Vector4 kCloseButtonNormalColor = {0.08f, 0.25f, 0.35f, 0.9f};

// 仮想カーソルの見た目設定
constexpr float kHoveredCursorScale = 1.2f;
const Irufemi::Vector4 kCursorHoverColor = {0.2f, 1.0f, 0.95f, 1.0f};
const Irufemi::Vector4 kCursorNormalColor = {0.1f, 0.95f, 1.0f, 0.85f};

// スライダー調整・表示設定
constexpr float kSliderDirectAdjustSpeed = 0.5f;
constexpr float kPercentScale = 100.0f;
} // namespace

void OptionsScene::InitSliderBindings() {
    if (!sliderBindings_.empty()) {
        return;
    }
    sliderBindings_.reserve(3);
    sliderBindings_.push_back({"Slider_BGM", "ValueText_BGM", &sliderBGM_, &valueTextBGM_,
                               []() { return Irufemi::CVarSystem::GetFloat("a.BGMVolume"); },
                               [](float val, InputManager*) { Irufemi::CVarSystem::SetFloat("a.BGMVolume", val); }});
    sliderBindings_.push_back({"Slider_SE", "ValueText_SE", &sliderSE_, &valueTextSE_,
                               []() { return Irufemi::CVarSystem::GetFloat("a.SEVolume"); },
                               [](float val, InputManager*) { Irufemi::CVarSystem::SetFloat("a.SEVolume", val); }});
    sliderBindings_.push_back(
        {"Slider_Sensitivity", "ValueText_Sensitivity", &sliderSensitivity_, &valueTextSensitivity_,
         []() {
             float speed = Irufemi::CVarSystem::GetFloat("i.CursorSpeed");
             if (speed <= 0.0f) {
                 speed = kDefaultCursorSpeed;
             }
             return std::clamp((speed - kMinCursorSpeed) / (kMaxCursorSpeed - kMinCursorSpeed), 0.0f, 1.0f);
         },
         [](float val, InputManager* input) {
             float newSpeed = kMinCursorSpeed + val * (kMaxCursorSpeed - kMinCursorSpeed);
             Irufemi::CVarSystem::SetFloat("i.CursorSpeed", newSpeed);
             if (input) {
                 input->SetVirtualCursorBaseSpeed(newSpeed);
             }
         }});
}

void OptionsScene::Initialize(IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);
    InitSliderBindings();

    // スライダー数値・UIテキストで使用する文字を非同期（スレッドプール）でバックグラウンド生成
    // メインスレッドの初期ロードを阻害せず、操作時の文字飛びを防止
    if (engine) {
        if (auto fm = engine->GetFontManager()) {
            fm->PrecacheText(
                "NotoSansJP-Bold",
                L"0123456789% OPTIONS BGM SE VOLUME STICK SENSITIVITY BACK CLOSE CURSOR ADJUST SELECT /-.,");
        }
        if (auto input = engine->GetInputManager()) {
            input->SetVirtualCursorPosition(engine->GetGameResolution() * 0.5f);
        }
    }

    isDraggingSlider_ = false;
    draggingSlider_ = nullptr;
    lastHoveredTarget_ = nullptr;
    openCooldownTimer_ = kOpenCooldownDuration; // 前画面からのクリック残存をガード
    uiBound_ = false;
    transition_.StartOpen();
    uiAnimator_.Clear();
}

void OptionsScene::OnEnter() {
    Irufemi::BaseScene::OnEnter();
    openCooldownTimer_ = kOpenCooldownDuration;
    transition_.StartOpen();
    uiAnimator_.Clear();
}

void OptionsScene::CacheUIElements() {
    std::vector<std::shared_ptr<Irufemi::GameObject>> excludes;
    if (virtualCursorObj_) {
        excludes.push_back(virtualCursorObj_);
    }
    uiAnimator_.CacheElements(GetGameObjects(), "OptionsUI_Root", excludes);
}

void OptionsScene::ApplyTransition(float progress) {
    if (!uiAnimator_.IsCached()) {
        CacheUIElements();
    }
    uiAnimator_.ApplyTransition(progress);
}

void OptionsScene::Update() {
    Irufemi::BaseScene::Update();

    if (!uiBound_) {
        BindUIComponents();
        uiBound_ = true;
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    auto input = engine->GetInputManager();
    if (!input) {
        return;
    }

    float dt = engine->GetRealDeltaTime();

    if (!uiAnimator_.IsCached()) {
        CacheUIElements();
        ApplyTransition(0.0f);
    }

    // --- トランジション演出更新 (Opening: Fade&Scale In / Closing: Fade&Scale Out) ---
    if (transition_.Update(
            dt, [this](float progress) { ApplyTransition(progress); },
            [engine]() {
                if (auto sm = engine->GetSceneManager()) {
                    sm->PopScene();
                }
            })) {
        return; // オープン/クローズ途中は入力をガード
    }

    if (openCooldownTimer_ > 0.0f) {
        openCooldownTimer_ -= dt;
        return; // 開いた直後のクリック・ボタン入力残存による即時クローズをガード
    }

    // =========================================================================
    // 1. 即時脱出判定 (Bボタン / ESC / BackSpace)
    // =========================================================================
    if (input->IsCancelPressed()) {
        UISound::PlayCancel();
        transition_.StartClose();
        return;
    }

    // =========================================================================
    // 2. 仮想カーソル更新 (エンジン側InputManagerに委譲)
    // =========================================================================
    UpdateVirtualCursor(dt);

    // =========================================================================
    // 3. BACK / CLOSE ボタン判定 (確実な矩形判定 ＆ 決定入力)
    // =========================================================================
    const auto& cursorPos = input->GetVirtualCursorPosition();
    bool isOverCloseButton = buttonClose_ && buttonClose_->CheckBounds(cursorPos);

    bool isDecidePressed = input->IsCursorActionPressed() || InputHelper::IsActionPressed(input, GameAction::UI_Submit);

    if (isOverCloseButton && isDecidePressed && !isDraggingSlider_) {
        UISound::PlayDecide();
        transition_.StartClose();
        return;
    }

    // =========================================================================
    // 4. スライダー操作更新 (マウスドラッグ ＆ スティック左右直感操作)
    // =========================================================================
    UpdateSliderDrag();
}

void OptionsScene::Finalize() {
    Irufemi::BaseScene::Finalize();
}

void OptionsScene::OnExit() {
    Irufemi::BaseScene::OnExit();
}

void OptionsScene::BindUIComponents() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    // スライダー群のバインド（キャッシュ済みデータ駆動テーブルループ）
    InitSliderBindings();
    for (const auto& binding : GetSliderBindings()) {
        if (auto obj = FindGameObject(binding.objectName)) {
            auto* slider = obj->GetComponent<Irufemi::SliderComponent>();
            if (binding.sliderRef) {
                *binding.sliderRef = slider;
            }
            if (slider) {
                // OptionsScene::UpdateSliderDrag 側でマウス/ゲームパッドを一元制御するため自律ドラッグを無効化
                slider->SetInteractive(false);
                slider->SetValue(binding.initialValueGetter());
            }
        }
        if (auto textObj = FindGameObject(binding.textName)) {
            if (binding.textRef) {
                *binding.textRef = textObj->GetComponent<Irufemi::TextRendererComponent>();
            }
        }
    }

    // CLOSE ボタン
    if (auto obj = FindGameObject("Button_Close")) {
        buttonClose_ = obj->GetComponent<Irufemi::ButtonComponent>();
    }

    // 仮想カーソルオブジェクト
    virtualCursorObj_ = FindGameObject("VirtualCursor");
    if (virtualCursorObj_) {
        virtualCursorRenderer_ = virtualCursorObj_->GetComponent<Irufemi::Primitive2DRendererComponent>();
        if (auto trans = virtualCursorObj_->GetTransform()) {
            if (auto input = engine->GetInputManager()) {
                const auto& pos = input->GetVirtualCursorPosition();
                trans->SetPosition({pos.x, pos.y, 0.0f});
            }
        }
    }

    // 初期テキスト更新
    UpdateValueTexts();
}

void OptionsScene::UpdateVirtualCursor(float deltaTime) {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    auto input = engine->GetInputManager();
    if (!input) {
        return;
    }

    const auto& cursorPos = input->GetVirtualCursorPosition();

    // 1. ホバー判定（データ駆動判定）
    Irufemi::Component* currentHovered = nullptr;
    for (const auto& binding : GetSliderBindings()) {
        auto* slider = binding.sliderRef ? *binding.sliderRef : nullptr;
        if (slider && slider->CheckBounds(cursorPos)) {
            currentHovered = slider;
            break;
        }
    }
    bool isOverClose = buttonClose_ && buttonClose_->CheckBounds(cursorPos);
    if (!currentHovered && isOverClose) {
        currentHovered = buttonClose_;
    }

    // ホバー対象が変わった瞬間にカーソルSE再生
    if (currentHovered != lastHoveredTarget_) {
        if (currentHovered != nullptr) {
            UISound::PlayCursor();
        }
        lastHoveredTarget_ = currentHovered;
    }

    // CLOSEボタンのハイライト更新
    if (buttonClose_) {
        if (auto obj = buttonClose_->GetGameObject()) {
            if (auto sprite = obj->GetComponent<Irufemi::SpriteRendererComponent>()) {
                sprite->SetColor(isOverClose ? kCloseButtonHoverColor : kCloseButtonNormalColor);
            }
        }
    }

    // 2. エンジンのInputManagerに仮想カーソル更新を委譲（ホバー摩擦を適用）
    float speedMultiplier = (currentHovered != nullptr) ? kStickyFriction : 1.0f;
    input->UpdateVirtualCursor(deltaTime, speedMultiplier);

    // 3. 仮想カーソルGameObjectのTransform位置および見た目を同期
    const auto& newCursorPos = input->GetVirtualCursorPosition();
    if (virtualCursorObj_) {
        if (auto trans = virtualCursorObj_->GetTransform()) {
            trans->SetPosition({newCursorPos.x, newCursorPos.y, 0.0f});

            float targetScale = (currentHovered != nullptr) ? kHoveredCursorScale : 1.0f;
            trans->SetScale({targetScale, targetScale, 1.0f});
        }

        if (virtualCursorRenderer_) {
            // ゲームパッド操作中のみリングカーソルを表示し、物理マウス操作時はマウスカーソルに委ねる（非表示）
            if (input->IsUsingGamepadCursor()) {
                virtualCursorRenderer_->SetColor((currentHovered != nullptr) ? kCursorHoverColor : kCursorNormalColor);
            } else {
                virtualCursorRenderer_->SetColor({0.0f, 0.0f, 0.0f, 0.0f});
            }
        }
    }
}

void OptionsScene::UpdateSliderDrag() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    auto input = engine->GetInputManager();
    if (!input) {
        return;
    }

    float dt = engine->GetRealDeltaTime();
    const auto& cursorPos = input->GetVirtualCursorPosition();

    const auto& bindings = GetSliderBindings();

    // =========================================================================
    // A. 十字キー左右による微調整 (カーソル通過時の誤動作を防ぐためスティック増減は撤廃)
    // =========================================================================
    float directAdjust = 0.0f;
    if (input->DPadRight() || input->IsKeyDown(VK_RIGHT) || input->IsKeyDown('D')) {
        directAdjust = kSliderDirectAdjustSpeed * dt;
    } else if (input->DPadLeft() || input->IsKeyDown(VK_LEFT) || input->IsKeyDown('A')) {
        directAdjust = -kSliderDirectAdjustSpeed * dt;
    }

    if (directAdjust != 0.0f) {
        for (const auto& binding : bindings) {
            auto* slider = binding.sliderRef ? *binding.sliderRef : nullptr;
            if (slider && slider->CheckBounds(cursorPos)) {
                float val = std::clamp(slider->GetValue() + directAdjust, 0.0f, 1.0f);
                slider->SetValue(val);
                binding.applyValue(val, input);
                UpdateValueTexts();
                break;
            }
        }
    }

    // =========================================================================
    // B. マウス左クリック / Aボタンによるドラッグ操作 (InputManager統合API)
    // =========================================================================
    bool isActionDown = input->IsCursorActionDown();
    bool isActionReleased = input->IsCursorActionReleased();

    if (isActionDown && !isDraggingSlider_) {
        for (const auto& binding : bindings) {
            auto* slider = binding.sliderRef ? *binding.sliderRef : nullptr;
            if (slider && slider->CheckBounds(cursorPos)) {
                isDraggingSlider_ = true;
                draggingSlider_ = slider;
                break;
            }
        }
    }

    // ドラッグ中処理（データ駆動による座標計算・値適用）
    if (isActionDown && isDraggingSlider_ && draggingSlider_) {
        for (const auto& binding : bindings) {
            auto* slider = binding.sliderRef ? *binding.sliderRef : nullptr;
            if (slider == draggingSlider_) {
                float newValue = draggingSlider_->CalculateValueFromPosition(cursorPos.x);
                draggingSlider_->SetValue(newValue);
                binding.applyValue(newValue, input);
                UpdateValueTexts();
                break;
            }
        }
    }

    // ドラッグ終了（フォーカス喪失等でリリースイベントを取りこぼした場合も !isActionDown で確実に解除）
    if ((isActionReleased || !isActionDown) && isDraggingSlider_) {
        if (draggingSlider_ == sliderSE_) {
            UISound::PlayCursor();
        }
        isDraggingSlider_ = false;
        draggingSlider_ = nullptr;
    }
}

void OptionsScene::UpdateValueTexts() {
    for (const auto& binding : GetSliderBindings()) {
        auto* slider = binding.sliderRef ? *binding.sliderRef : nullptr;
        auto* text = binding.textRef ? *binding.textRef : nullptr;
        if (text && slider) {
            int32_t percent = static_cast<int32_t>(std::round(slider->GetValue() * kPercentScale));
            text->SetText(std::to_wstring(percent) + L"%");
        }
    }
}
