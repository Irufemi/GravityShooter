#include "UI/DebrisPullHintUIComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/Primitive2DRendererComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Environment/DebrisManagerComponent.h"
#include "Environment/DebrisComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "UI/SpotlightFocusUIComponent.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/Font/FontManager.h"
#include "Core/Math/MathFunction.h"
#include <algorithm>
#include <cmath>

DebrisPullHintUIComponent* DebrisPullHintUIComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    if (auto existing = scene->FindGameObject("HUD_DebrisPullHint")) {
        if (auto comp = existing->GetComponent<DebrisPullHintUIComponent>()) {
            return comp;
        }
    }

    auto obj = std::make_shared<Irufemi::GameObject>("HUD_DebrisPullHint");
    scene->AddGameObject(obj);
    auto comp = obj->AddComponent<DebrisPullHintUIComponent>();
    obj->Initialize();
    return comp.get();
}

void DebrisPullHintUIComponent::Initialize() {
    EnsureUIElements();
}

void DebrisPullHintUIComponent::Start() {
    EnsureUIElements();
    CacheSceneRefs();
}

void DebrisPullHintUIComponent::EnsureUIElements() {
    if (isElementsCreated_) {
        return;
    }
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    containerObj_ = gameObject_->shared_from_this();

    if (auto engine = GetEngine()) {
        if (auto fm = engine->GetFontManager()) {
            fm->PrecacheTextSync("NotoSansJP-Bold", L"[E] STEAL [E]");
        }
    }

    // 1. 極細ひし形FCS質量スキャン枠 (Subdivision = 4 の Ring で45度傾いたダイヤ形状を描画)
    diamondObj_ = std::make_shared<Irufemi::GameObject>("PullHint_Diamond");
    scene->AddGameObject(diamondObj_);
    containerObj_->AddChild(diamondObj_);
    if (auto t = diamondObj_->GetTransform()) {
        t->SetPosition({0.0f, 0.0f, 0.0f});
    }
    diamondRenderer_ = diamondObj_->AddComponent<Irufemi::Primitive2DRendererComponent>().get();
    diamondRenderer_->SetShape(Irufemi::Primitive2DType::Ring);
    diamondRenderer_->SetSubdivision(4);
    diamondRenderer_->SetSize({44.0f, 44.0f});
    diamondRenderer_->SetThickness(1.6f);
    diamondRenderer_->SetColor({0.55f, 0.92f, 1.00f, 0.50f});
    diamondRenderer_->SetLayer(Irufemi::UILayer::GameHUD);
    diamondRenderer_->SetSortingOrder(8);
    diamondObj_->Initialize();

    // 2. 極小 [E] センサーラベル（控えめなアイスシアン）
    keyLabelObj_ = std::make_shared<Irufemi::GameObject>("PullHint_KeyLabel");
    scene->AddGameObject(keyLabelObj_);
    containerObj_->AddChild(keyLabelObj_);
    if (auto t = keyLabelObj_->GetTransform()) {
        t->SetPosition({0.0f, 30.0f, 0.0f});
    }
    keyLabelText_ = keyLabelObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    keyLabelText_->SetFontId("NotoSansJP-Bold");
    keyLabelText_->SetText(L"[E]");
    keyLabelText_->SetBaseScale(10.0f);
    keyLabelText_->SetAlignment(Irufemi::TextAlignment::Center);
    keyLabelText_->SetColor({0.68f, 0.94f, 1.00f, 0.72f});
    keyLabelText_->SetLayer(Irufemi::UILayer::GameHUD);
    keyLabelText_->SetSortingOrder(9);
    keyLabelObj_->Initialize();

    isElementsCreated_ = true;
    SetVisualActive(false);
}

void DebrisPullHintUIComponent::CacheSceneRefs() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    if (playerObj_.expired()) {
        if (auto player = scene->FindGameObject("Player")) {
            playerObj_ = player;
            gravityPlayer_ = player->GetComponent<GravityPlayerComponent>();
            targetingComp_ = player->GetComponent<PlayerTargetingComponent>();
            railPlayer_ = player->GetComponent<RailShooterPlayerComponent>();
            healthComp_ = player->GetComponent<PlayerHealthComponent>();
        }
    }
    if (!debrisMgr_) {
        if (auto dm = scene->FindGameObject("DebrisManager")) {
            debrisMgr_ = dm->GetComponent<DebrisManagerComponent>();
        }
    }
    if (!spotlight_) {
        if (auto sp = scene->FindGameObject("UI_SpotlightFocusOverlay")) {
            spotlight_ = sp->GetComponent<SpotlightFocusUIComponent>();
        }
    }
}

void DebrisPullHintUIComponent::SetVisualActive(bool active) {
    if (isVisualActive_ == active && isElementsCreated_) {
        if (diamondObj_ && diamondObj_->GetIsActive() == active && keyLabelObj_ &&
            keyLabelObj_->GetIsActive() == active) {
            return;
        }
    }
    isVisualActive_ = active;
    if (diamondObj_) {
        diamondObj_->SetActive(active);
    }
    if (keyLabelObj_) {
        keyLabelObj_->SetActive(active);
    }
}

void DebrisPullHintUIComponent::Update() {
    if (!isElementsCreated_) {
        EnsureUIElements();
        if (!isElementsCreated_) {
            return;
        }
    }

    CacheSceneRefs();

    auto engine = GetEngine();
    auto player = playerObj_.lock();
    if (!engine || !player || !debrisMgr_ || !gravityPlayer_) {
        SetVisualActive(false);
        return;
    }

    // イントロ中・死亡中・保持満タン・スポットライト点灯中は邪魔にならないよう非表示
    if ((railPlayer_ && !railPlayer_->IsInputEnabled()) || (healthComp_ && healthComp_->IsDead()) ||
        (gravityPlayer_->GetOrbitingDebrisCount() >= gravityPlayer_->GetMaxOrbitCount()) ||
        (spotlight_ && spotlight_->IsFocusing())) {
        hasSmoothedPos_ = false;
        SetVisualActive(false);
        return;
    }

    auto pt = player->GetTransform();
    if (!pt) {
        SetVisualActive(false);
        return;
    }

    // 1. 最優先：敵・ボスのシールド（DebrisState::BossOrbiting）にホバー中の場合、強奪ヒントを表示
    Irufemi::Vector2 targetUiPos{};
    bool hasTarget = false;
    bool isStealMode = false;

    if (targetingComp_) {
        if (auto hover = targetingComp_->GetHoverTarget()) {
            if (auto dc = hover->GetComponent<DebrisComponent>()) {
                if (dc->GetState() == DebrisState::BossOrbiting) {
                    if (auto ht = hover->GetTransform()) {
                        auto camMgr = engine->GetCameraManager();
                        auto cam = camMgr ? camMgr->GetActiveCamera() : nullptr;
                        if (cam) {
                            Irufemi::Vector3 clip =
                                Irufemi::Math::Transform(ht->GetWorldPosition(), cam->GetViewProjectionMatrix3D());
                            if (clip.z > 0.0f && clip.z < 1.0f) {
                                float sx = (clip.x + 1.0f) * 0.5f * cam->GetViewportWidth();
                                float sy = (1.0f - clip.y) * 0.5f * cam->GetViewportHeight();
                                targetUiPos = cam->ScreenToUIPosition({sx, sy});
                                hasTarget = true;
                                isStealMode = true;
                            }
                        }
                    }
                }
            }
        }
    }

    // 2. 通常時：実際の引き寄せ処理と100%同一のSSOT選定結果を参照
    if (!hasTarget) {
        PullCandidateInfo candidate = debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), 100.0f);
        if (candidate.isValid && candidate.isInScreen) {
            targetUiPos = candidate.uiPos;
            hasTarget = true;
        }
    }

    if (!hasTarget) {
        hasSmoothedPos_ = false;
        SetVisualActive(false);
        return;
    }

    if (isShowingStealHint_ != isStealMode) {
        isShowingStealHint_ = isStealMode;
        if (keyLabelText_) {
            keyLabelText_->SetText(isStealMode ? L"STEAL [E]" : L"[E]");
            keyLabelText_->SetColor(isStealMode ? Irufemi::Vector4{0.25f, 1.00f, 0.95f, 0.95f}
                                                : Irufemi::Vector4{0.68f, 0.94f, 1.00f, 0.72f});
        }
    }

    SetVisualActive(true);

    float dt = engine->GetDeltaTime();
    pulseTime_ += dt;

    // ターゲット切替時にガタつかない滑らかな追従補間
    if (!hasSmoothedPos_) {
        smoothedUiPos_ = targetUiPos;
        hasSmoothedPos_ = true;
    } else {
        float lerpFactor = 1.0f - std::exp(-22.0f * dt);
        smoothedUiPos_.x = std::lerp(smoothedUiPos_.x, targetUiPos.x, lerpFactor);
        smoothedUiPos_.y = std::lerp(smoothedUiPos_.y, targetUiPos.y, lerpFactor);
    }

    if (auto t = containerObj_->GetTransform()) {
        t->SetPosition({smoothedUiPos_.x, smoothedUiPos_.y, 0.0f});
    }

    // 控えめなFCS呼吸パルス（シールド強奪ホバー時のみやや鮮明に強調）
    float pulse = 1.0f + (isStealMode ? 0.11f : 0.07f) * std::sin(pulseTime_ * (isStealMode ? 6.5f : 4.2f));
    float alpha = (isStealMode ? 0.78f : 0.44f) + 0.14f * std::sin(pulseTime_ * 4.2f);
    if (diamondObj_) {
        if (auto t = diamondObj_->GetTransform()) {
            t->SetScale({pulse, pulse, 1.0f});
        }
    }
    if (diamondRenderer_) {
        diamondRenderer_->SetColor(isStealMode ? Irufemi::Vector4{0.20f, 1.00f, 0.92f, alpha}
                                               : Irufemi::Vector4{0.55f, 0.92f, 1.00f, alpha});
    }
}
