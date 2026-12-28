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
#include <cstdint>

namespace {
// ひし形FCS質量スキャン枠の設定
constexpr int32_t kDiamondSubdivision = 4;
const Irufemi::Vector2 kDiamondSize{44.0f, 44.0f};
constexpr float kDiamondThickness = 1.6f;
constexpr int32_t kDiamondSortingOrder = 8;

constexpr float kDiamondNormalR = 0.55f;
constexpr float kDiamondNormalG = 0.92f;
constexpr float kDiamondNormalB = 1.00f;
constexpr float kDiamondInitialAlpha = 0.50f;

constexpr float kDiamondStealR = 0.20f;
constexpr float kDiamondStealG = 1.00f;
constexpr float kDiamondStealB = 0.92f;

// センサーラベルの設定
constexpr float kKeyLabelOffsetY = 30.0f;
constexpr float kKeyLabelBaseScale = 10.0f;
const Irufemi::Vector4 kKeyLabelNormalColor{0.68f, 0.94f, 1.00f, 0.72f};
const Irufemi::Vector4 kKeyLabelStealColor{0.25f, 1.00f, 0.95f, 0.95f};
constexpr int32_t kKeyLabelSortingOrder = 9;

// 引き寄せ候補探索・追従補間・呼吸パルス設定
constexpr float kMaxPullRadius = 100.0f;
constexpr float kFollowSmoothSpeed = 22.0f;
constexpr float kStealPulseAmplitude = 0.11f;
constexpr float kNormalPulseAmplitude = 0.07f;
constexpr float kStealPulseSpeed = 6.5f;
constexpr float kNormalPulseSpeed = 4.2f;
constexpr float kStealAlphaBase = 0.78f;
constexpr float kNormalAlphaBase = 0.44f;
constexpr float kAlphaPulseAmplitude = 0.14f;
constexpr float kAlphaPulseSpeed = 4.2f;
} // namespace

DebrisPullHintUIComponent* DebrisPullHintUIComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    // 既存のヒントUIがあれば再利用し、未生成なら新規作成して初期化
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

    auto container = gameObject_->shared_from_this();
    containerObj_ = container;

    // 描画時のフォント生成ヒッチを防ぐため、使用文字を事前キャッシュ
    if (auto engine = GetEngine()) {
        if (auto fm = engine->GetFontManager()) {
            fm->PrecacheText("NotoSansJP-Bold", L"[E] STEAL [E]");
        }
    }

    // 1. 極細ひし形FCS質量スキャン枠 (Subdivision = 4 の Ring で45度傾いたダイヤ形状を描画)
    diamondObj_ = std::make_shared<Irufemi::GameObject>("PullHint_Diamond");
    scene->AddGameObject(diamondObj_);
    container->AddChild(diamondObj_);
    if (auto t = diamondObj_->GetTransform()) {
        t->SetPosition({0.0f, 0.0f, 0.0f});
    }
    diamondRenderer_ = diamondObj_->AddComponent<Irufemi::Primitive2DRendererComponent>().get();
    diamondRenderer_->SetShape(Irufemi::Primitive2DType::Ring);
    diamondRenderer_->SetSubdivision(kDiamondSubdivision);
    diamondRenderer_->SetSize(kDiamondSize);
    diamondRenderer_->SetThickness(kDiamondThickness);
    diamondRenderer_->SetColor({kDiamondNormalR, kDiamondNormalG, kDiamondNormalB, kDiamondInitialAlpha});
    diamondRenderer_->SetLayer(Irufemi::UILayer::GameHUD);
    diamondRenderer_->SetSortingOrder(kDiamondSortingOrder);
    diamondObj_->Initialize();

    // 2. 極小 [E] センサーラベル（控えめなアイスシアン）
    keyLabelObj_ = std::make_shared<Irufemi::GameObject>("PullHint_KeyLabel");
    scene->AddGameObject(keyLabelObj_);
    container->AddChild(keyLabelObj_);
    if (auto t = keyLabelObj_->GetTransform()) {
        t->SetPosition({0.0f, kKeyLabelOffsetY, 0.0f});
    }
    keyLabelText_ = keyLabelObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    keyLabelText_->SetFontId("NotoSansJP-Bold");
    keyLabelText_->SetText(L"[E]");
    keyLabelText_->SetBaseScale(kKeyLabelBaseScale);
    keyLabelText_->SetAlignment(Irufemi::TextAlignment::Center);
    keyLabelText_->SetColor(kKeyLabelNormalColor);
    keyLabelText_->SetLayer(Irufemi::UILayer::GameHUD);
    keyLabelText_->SetSortingOrder(kKeyLabelSortingOrder);
    keyLabelObj_->Initialize();

    isElementsCreated_ = true;
    SetVisualActive(false);
}

void DebrisPullHintUIComponent::CacheSceneRefs() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    // プレイヤー・ガレキマネージャー・スポットライトUIの参照を失効時のみ再取得してキャッシュ
    if (playerObj_.expired()) {
        gravityPlayer_ = nullptr;
        targetingComp_ = nullptr;
        railPlayer_ = nullptr;
        healthComp_ = nullptr;
        if (auto player = scene->FindGameObject("Player")) {
            playerObj_ = player;
            gravityPlayer_ = player->GetComponent<GravityPlayerComponent>();
            targetingComp_ = player->GetComponent<PlayerTargetingComponent>();
            railPlayer_ = player->GetComponent<RailShooterPlayerComponent>();
            healthComp_ = player->GetComponent<PlayerHealthComponent>();
        }
    }
    if (debrisMgrObj_.expired()) {
        debrisMgr_ = nullptr;
        if (auto dm = scene->FindGameObject("DebrisManager")) {
            debrisMgrObj_ = dm;
            debrisMgr_ = dm->GetComponent<DebrisManagerComponent>();
        }
    }
    if (spotlightObj_.expired()) {
        spotlight_ = nullptr;
        if (auto sp = scene->FindGameObject("UI_SpotlightFocusOverlay")) {
            spotlightObj_ = sp;
            spotlight_ = sp->GetComponent<SpotlightFocusUIComponent>();
        }
    }
}

void DebrisPullHintUIComponent::SetVisualActive(bool active) {
    // 状態に変化がなければ不要なアクティブ切替をスキップ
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
    auto debrisMgrOwner = debrisMgrObj_.lock();
    auto spotlightOwner = spotlightObj_.lock();
    if (!engine || !player || !debrisMgrOwner || !debrisMgr_ || !gravityPlayer_) {
        SetVisualActive(false);
        return;
    }

    // イントロ中・死亡中・保持満タン・スポットライト点灯中は邪魔にならないよう非表示
    if ((railPlayer_ && !railPlayer_->IsInputEnabled()) || (healthComp_ && healthComp_->IsDead()) ||
        (gravityPlayer_->GetOrbitingDebrisCount() >= gravityPlayer_->GetMaxOrbitCount()) ||
        (spotlightOwner && spotlight_ && spotlight_->IsFocusing())) {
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
        PullCandidateInfo candidate = debrisMgr_->SelectBestPullCandidate(pt->GetWorldPosition(), kMaxPullRadius);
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

    // 通常引き寄せとシールド強奪のモード切替時のみラベル文言・色を更新
    if (isShowingStealHint_ != isStealMode) {
        isShowingStealHint_ = isStealMode;
        if (keyLabelText_) {
            keyLabelText_->SetText(isStealMode ? L"STEAL [E]" : L"[E]");
            keyLabelText_->SetColor(isStealMode ? kKeyLabelStealColor : kKeyLabelNormalColor);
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
        float lerpFactor = 1.0f - std::exp(-kFollowSmoothSpeed * dt);
        smoothedUiPos_.x = std::lerp(smoothedUiPos_.x, targetUiPos.x, lerpFactor);
        smoothedUiPos_.y = std::lerp(smoothedUiPos_.y, targetUiPos.y, lerpFactor);
    }

    if (auto container = containerObj_.lock()) {
        if (auto t = container->GetTransform()) {
            t->SetPosition({smoothedUiPos_.x, smoothedUiPos_.y, 0.0f});
        }
    }

    // 控えめなFCS呼吸パルス（シールド強奪ホバー時のみやや鮮明に強調）
    float pulse = 1.0f + (isStealMode ? kStealPulseAmplitude : kNormalPulseAmplitude) *
                             std::sin(pulseTime_ * (isStealMode ? kStealPulseSpeed : kNormalPulseSpeed));
    float alpha = (isStealMode ? kStealAlphaBase : kNormalAlphaBase) +
                  kAlphaPulseAmplitude * std::sin(pulseTime_ * kAlphaPulseSpeed);
    if (diamondObj_) {
        if (auto t = diamondObj_->GetTransform()) {
            t->SetScale({pulse, pulse, 1.0f});
        }
    }
    if (diamondRenderer_) {
        diamondRenderer_->SetColor(isStealMode
                                       ? Irufemi::Vector4{kDiamondStealR, kDiamondStealG, kDiamondStealB, alpha}
                                       : Irufemi::Vector4{kDiamondNormalR, kDiamondNormalG, kDiamondNormalB, alpha});
    }
}
