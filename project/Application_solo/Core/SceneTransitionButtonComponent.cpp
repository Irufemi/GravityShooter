#include "Core/SceneTransitionButtonComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Framework/Component/UI/ButtonComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/SceneTransition.h"

void SceneTransitionButtonComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Load Scene Name", &onClickLoadScene_);
    // 0:Fade, 1:Dissolve, 2:Slide, 3:RadialBlur
    RegisterPropertyRange("Transition Type(0-3)", reinterpret_cast<int32_t*>(&transitionType_), 0, 3);
    RegisterProperty("Transition Duration", &transitionDuration_);
    RegisterProperty("Transition Delay", &transitionDelay_);
    RegisterProperty("Click Anim Duration", &clickAnimDuration_);
}

void SceneTransitionButtonComponent::OnAwake() {
    if (gameObject_) {
        button_ = gameObject_->GetComponent<Irufemi::ButtonComponent>();
        sprite_ = gameObject_->GetComponent<Irufemi::SpriteRendererComponent>();
    }
}

void SceneTransitionButtonComponent::Initialize() {
    OnAwake();
    isTransitionPending_ = false;
    isTransitionCommitted_ = false;
    if (button_) {
        button_->SetInteractable(true);
    }
}

void SceneTransitionButtonComponent::OnEnable() {
    isTransitionPending_ = false;
    isTransitionCommitted_ = false;
    if (button_) {
        button_->SetInteractable(true);
    }
}

void SceneTransitionButtonComponent::Update() {
    if (!button_ || !gameObject_ || !sprite_) {
        return;
    }

    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }
    auto engine = scene->GetEngine();
    if (!engine) {
        return;
    }

    float dt = engine->GetDeltaTime();
    animator_.Update(dt);

    if (isTransitionCommitted_) {
        return; // シーン遷移発行済みのため以降の連打・再発火を完全遮断
    }

    if (isTransitionPending_) {
        transitionTimer_ -= dt;

        if (GetTransform()) {
            auto* spr = sprite_->GetSprite();
            float timePassed = transitionDelay_ - transitionTimer_;
            if (timePassed <= clickAnimDuration_ && clickAnimDuration_ > 0.0f) {
                // アニメーション中は少し縮小する（0.9倍）
                GetTransform()->SetScale(originalScale_ * 0.9f);

                // 高速フラッシュ演出
                if (spr) {
                    const Irufemi::Vector4 baseColor =
                        hasOriginalColor_ ? originalColor_ : Irufemi::Vector4{0.5f, 0.5f, 0.5f, 1.0f};
                    bool isVisible = animator_.GetFlashVisibility(40.0f);
                    spr->SetColor({baseColor.x, baseColor.y, baseColor.z, isVisible ? baseColor.w : 0.0f});
                }
            } else {
                // アニメーションが終わったら元のスケールと色に戻す
                GetTransform()->SetScale(originalScale_);
                if (spr && hasOriginalColor_) {
                    spr->SetColor(originalColor_);
                }
            }
        }

        // 待機時間が終了したらシーン遷移を実行
        if (transitionTimer_ <= 0.0f) {
            isTransitionPending_ = false;
            isTransitionCommitted_ = true;

            if (!onClickLoadScene_.empty()) {
                Irufemi::SceneTransition::Type type = Irufemi::SceneTransition::Type::Fade;
                switch (transitionType_) {
                case TransitionType::Fade:
                    type = Irufemi::SceneTransition::Type::Fade;
                    break;
                case TransitionType::Dissolve:
                    type = Irufemi::SceneTransition::Type::Dissolve;
                    break;
                case TransitionType::Slide:
                    type = Irufemi::SceneTransition::Type::Slide;
                    break;
                case TransitionType::RadialBlur:
                    type = Irufemi::SceneTransition::Type::RadialBlur;
                    break;
                }
                engine->GetSceneManager()->LoadScene(onClickLoadScene_, type, transitionDuration_);
            }
        }
        return;
    }

    if (button_->IsClicked() && !onClickLoadScene_.empty()) {
        isTransitionPending_ = true;
        transitionTimer_ = transitionDelay_;
        // 二重押下・連打による多重遷移を防ぐため親ボタンの入力受付を即座にロック
        button_->SetInteractable(false);
        if (GetTransform()) {
            originalScale_ = GetTransform()->GetScale();
        }
        if (auto* spr = sprite_->GetSprite()) {
            originalColor_ = spr->GetColor();
            hasOriginalColor_ = true;
        }
    }
}
