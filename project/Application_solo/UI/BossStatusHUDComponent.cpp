#include "UI/BossStatusHUDComponent.h"
#include <cstdint>
#include "Combat/Boss/BossComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include <algorithm>
#include <cmath>

namespace {
// レイアウト・Z深度・描画順定数
constexpr float kHudTopOffsetY = 34.0f;
constexpr float kBarOffsetY = 22.0f;
constexpr float kSubTextOffsetY = 12.0f;
constexpr float kTextDepthZ = 1.5f;
constexpr float kBarBgDepthZ = 1.6f;
constexpr float kBarGhostDepthZ = 1.4f;
constexpr float kBarFrontDepthZ = 1.2f;
constexpr int32_t kBarBgSortOrder = 5;
constexpr int32_t kBarGhostSortOrder = 6;
constexpr int32_t kBarFrontSortOrder = 7;
constexpr int32_t kTextSortOrder = 10;
constexpr float kHeaderFontScale = 12.0f;
constexpr float kSubFontScale = 10.0f;
constexpr Irufemi::Vector2 kLeftCenterAnchor = {0.0f, 0.5f};

// アニメーション・追従速度定数
constexpr float kHitFlashDuration = 0.10f;
constexpr float kFrontBarLerpSpeed = 22.0f;
constexpr float kGhostBarLerpSpeed = 5.0f;

// HUD カラーパレット定数
constexpr Irufemi::Vector4 kBarBgColor = {0.05f, 0.03f, 0.08f, 0.80f};
constexpr Irufemi::Vector4 kBarGhostColor = {1.0f, 0.50f, 0.15f, 0.90f};
constexpr Irufemi::Vector4 kBarShieldedColor = {0.55f, 0.25f, 0.65f, 0.85f};
constexpr Irufemi::Vector4 kBarExposedColor = {0.98f, 0.18f, 0.28f, 0.95f};
constexpr Irufemi::Vector4 kBarHitFlashColor = {2.4f, 2.4f, 2.4f, 1.0f};
constexpr Irufemi::Vector4 kHeaderShieldedColor = {0.95f, 0.35f, 0.85f, 0.90f};
constexpr Irufemi::Vector4 kHeaderExposedColor = {1.0f, 0.85f, 0.20f, 0.95f};
constexpr Irufemi::Vector4 kSubShieldedColor = {0.40f, 0.90f, 1.0f, 0.85f};
constexpr Irufemi::Vector4 kSubExposedColor = {1.0f, 0.88f, 0.35f, 0.95f};
} // namespace

BossStatusHUDComponent::BossStatusHUDComponent() = default;

BossStatusHUDComponent::~BossStatusHUDComponent() {
    UnbindBossComponent();
}

BossStatusHUDComponent* BossStatusHUDComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    if (auto obj = scene->FindGameObject("BossStatusHUD")) {
        if (auto comp = obj->GetComponent<BossStatusHUDComponent>()) {
            return comp;
        }
    }

    auto hudObj = std::make_shared<Irufemi::GameObject>("BossStatusHUD");
    hudObj->SetIsSerializable(false);
    auto comp = hudObj->AddComponent<BossStatusHUDComponent>();
    scene->AddGameObject(hudObj);
    hudObj->Initialize();
    return comp.get();
}

void BossStatusHUDComponent::Initialize() {
    EnsureUIElements();
}

void BossStatusHUDComponent::Start() {
    EnsureUIElements();
    BindBossComponent();
}

void BossStatusHUDComponent::OnDestroy() {
    UnbindBossComponent();
}

void BossStatusHUDComponent::EnsureUIElements() {
    if (isElementsCreated_ || !gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    // 1. ルートコンテナ（画面上部中央・初期状態は非表示）
    rootContainerObj_ = std::make_shared<Irufemi::GameObject>("HUD_BossStatusRoot");
    rootContainerObj_->SetIsSerializable(false);
    scene->AddGameObject(rootContainerObj_);

    const float halfBarW = kBarWidth_ * 0.5f;

    // 共通HUD子オブジェクト生成ヘルパー（OAOO原則）
    auto createHudChild = [&](const char* name, const Irufemi::Vector3& localPos) {
        auto obj = std::make_shared<Irufemi::GameObject>(name);
        obj->SetIsSerializable(false);
        scene->AddGameObject(obj);
        rootContainerObj_->AddChild(obj);
        if (auto t = obj->GetTransform()) {
            t->SetPosition(localPos);
        }
        return obj;
    };

    auto createBarSprite = [&](const char* name, float depthZ, int32_t sortOrder, const Irufemi::Vector4& color,
                               std::shared_ptr<Irufemi::GameObject>& outObj) {
        outObj = createHudChild(name, {-halfBarW, kBarOffsetY, depthZ});
        auto* sprite = outObj->AddComponent<Irufemi::SpriteRendererComponent>().get();
        sprite->SetBaseSize({kBarWidth_, kBarHeight_});
        sprite->SetAnchor(kLeftCenterAnchor);
        sprite->SetColor(color);
        sprite->SetLayer(Irufemi::UILayer::GameHUD);
        sprite->SetSortingOrder(sortOrder);
        outObj->Initialize();
        return sprite;
    };

    auto createHudText = [&](const char* name, float posY, float scale, const Irufemi::Vector4& color,
                             const std::wstring& initialText, std::shared_ptr<Irufemi::GameObject>& outObj) {
        outObj = createHudChild(name, {0.0f, posY, kTextDepthZ});
        auto* text = outObj->AddComponent<Irufemi::TextRendererComponent>().get();
        text->SetFontId("NotoSansJP-Bold");
        text->SetAlignment(Irufemi::TextAlignment::Center);
        text->SetBaseScale(scale);
        text->SetLayer(Irufemi::UILayer::GameHUD);
        text->SetSortingOrder(kTextSortOrder);
        text->SetColor(color);
        text->SetText(initialText);
        outObj->Initialize();
        return text;
    };

    // 2. ボス名・フェーズヘッダー
    headerText_ = createHudText("HUD_BossHeader", 0.0f, kHeaderFontScale, kHeaderShieldedColor,
                                L"// SINGULARITY CORE : SHIELD ACTIVE", headerObj_);

    // 3〜5. HPゲージ（背景枠 / 後追いGhost Bar / 即時実HP Front Bar）
    hpBarBgSprite_ = createBarSprite("HUD_BossHPBarBg", kBarBgDepthZ, kBarBgSortOrder, kBarBgColor, hpBarBgObj_);
    hpGhostBarSprite_ =
        createBarSprite("HUD_BossHPGhostBar", kBarGhostDepthZ, kBarGhostSortOrder, kBarGhostColor, hpGhostBarObj_);
    hpFrontBarSprite_ =
        createBarSprite("HUD_BossHPFrontBar", kBarFrontDepthZ, kBarFrontSortOrder, kBarShieldedColor, hpFrontBarObj_);

    // 6. サブステータス（シールド残数 / コア露出HP%）
    statusSubText_ = createHudText("HUD_BossStatusSub", kBarOffsetY + kSubTextOffsetY, kSubFontScale, kSubShieldedColor,
                                   L"SHIELD: 10 / 10", statusSubObj_);

    rootContainerObj_->Initialize();
    UpdateLayout();
    rootContainerObj_->SetIsActive(false);
    isElementsCreated_ = true;
}

void BossStatusHUDComponent::UpdateLayout() {
    auto engine = GetEngine();
    if (!rootContainerObj_ || !engine) {
        return;
    }
    const auto res = engine->GetGameResolution();
    if (res.x <= 0.0f) {
        return;
    }
    if (auto t = rootContainerObj_->GetTransform()) {
        t->SetPosition({res.x * 0.5f, kHudTopOffsetY, 0.0f});
    }
}

void BossStatusHUDComponent::BindBossComponent() {
    if (!gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    auto bossObj = scene->FindGameObject("Boss");
    if (!bossObj) {
        return;
    }

    auto bossComp = bossObj->GetComponent<BossComponent>();
    if (!bossComp) {
        return;
    }

    if (cachedBossComp_ == bossComp && !bossObj_.expired()) {
        return;
    }

    UnbindBossComponent();
    bossObj_ = bossObj;
    cachedBossComp_ = bossComp;

    float maxHp = bossComp->GetMaxHp();
    float ratio = (maxHp > 0.0f) ? std::clamp(bossComp->GetHp() / maxHp, 0.0f, 1.0f) : 1.0f;
    currentHpRatio_ = ratio;
    targetHpRatio_ = ratio;
    ghostHpRatio_ = ratio;

    std::weak_ptr<Irufemi::GameObject> weakSelf = gameObject_->weak_from_this();
    damageListenerId_ = bossComp->AddOnDamageTakenListener([this, weakSelf](float /*damage*/) {
        if (weakSelf.expired()) {
            return;
        }
        hitFlashTimer_ = kHitFlashDuration;
        ghostDelayTimer_ = kGhostDelayDuration_;
    });
}

void BossStatusHUDComponent::UnbindBossComponent() {
    if (damageListenerId_ != 0) {
        if (auto bossObj = bossObj_.lock()) {
            if (auto bossComp = bossObj->GetComponent<BossComponent>()) {
                bossComp->RemoveOnDamageTakenListener(damageListenerId_);
            }
        }
        damageListenerId_ = 0;
    }
    cachedBossComp_ = nullptr;
    bossObj_.reset();
}

void BossStatusHUDComponent::Update() {
    EnsureUIElements();

    // ポーズ画面など別シーンが前面にある場合は自動非表示
    bool isCurrentSceneActive = true;
    auto engine = GetEngine();
    if (engine) {
        if (auto sm = engine->GetSceneManager()) {
            if (gameObject_ && gameObject_->GetScene()) {
                isCurrentSceneActive = (sm->GetCurrentScene() == gameObject_->GetScene());
            }
        }
    }

    if (!isCurrentSceneActive) {
        if (rootContainerObj_ && rootContainerObj_->GetIsActive()) {
            rootContainerObj_->SetIsActive(false);
        }
        return;
    }

    if (!cachedBossComp_ || bossObj_.expired()) {
        BindBossComponent();
    }

    bool shouldShow = false;
    if (cachedBossComp_ && !bossObj_.expired()) {
        if (auto bossObj = bossObj_.lock()) {
            shouldShow =
                bossObj->GetIsActive() && cachedBossComp_->IsCombatActive() && (cachedBossComp_->GetHp() > 0.0f);
        }
    }

    if (rootContainerObj_) {
        if (rootContainerObj_->GetIsActive() != shouldShow) {
            rootContainerObj_->SetIsActive(shouldShow);
            if (shouldShow) {
                UpdateLayout();
            }
        }
    }

    if (!shouldShow || !engine) {
        return;
    }

    float dt = engine->GetGameDeltaTime();
    UpdateHealthAndShieldVisuals(dt);
}

void BossStatusHUDComponent::UpdateHealthAndShieldVisuals(float dt) {
    if (!cachedBossComp_) {
        return;
    }

    float maxHp = cachedBossComp_->GetMaxHp();
    targetHpRatio_ = (maxHp > 0.0f) ? std::clamp(cachedBossComp_->GetHp() / maxHp, 0.0f, 1.0f) : 0.0f;

    // 実HPバーの即時追従
    currentHpRatio_ = std::lerp(currentHpRatio_, targetHpRatio_, (std::min)(1.0f, dt * kFrontBarLerpSpeed));

    // 後追いGhost Barの遅延減衰
    if (ghostDelayTimer_ > 0.0f) {
        ghostDelayTimer_ -= dt;
    } else {
        ghostHpRatio_ = std::lerp(ghostHpRatio_, currentHpRatio_, (std::min)(1.0f, dt * kGhostBarLerpSpeed));
    }
    if (ghostHpRatio_ < currentHpRatio_) {
        ghostHpRatio_ = currentHpRatio_;
    }

    bool isExposed = cachedBossComp_->IsCoreExposed();

    if (hpFrontBarSprite_) {
        float frontW = (std::max)(0.0f, kBarWidth_ * currentHpRatio_);
        hpFrontBarSprite_->SetBaseSize({frontW, kBarHeight_});

        if (hitFlashTimer_ > 0.0f) {
            hitFlashTimer_ -= dt;
            hpFrontBarSprite_->SetColor(kBarHitFlashColor); // 白熱閃光
        } else if (isExposed) {
            hpFrontBarSprite_->SetColor(kBarExposedColor); // 露出時クリムゾン
        } else {
            hpFrontBarSprite_->SetColor(kBarShieldedColor); // シールド保護中パープル
        }
    }

    if (hpGhostBarSprite_) {
        float ghostW = (std::max)(0.0f, kBarWidth_ * ghostHpRatio_);
        hpGhostBarSprite_->SetBaseSize({ghostW, kBarHeight_});
    }

    // ヘッダー＆サブテキスト更新（変化時のみ文字列再構築）
    int32_t shieldCount = cachedBossComp_->GetActiveShieldCount();
    int32_t maxShields = cachedBossComp_->GetMaxShieldCount();
    int32_t hpPercent = static_cast<int32_t>(std::round(std::clamp(currentHpRatio_, 0.0f, 1.0f) * 100.0f));

    if (headerText_ && (isExposed != wasCoreExposed_ || lastShieldCount_ < 0)) {
        if (isExposed) {
            headerText_->SetText(L"// SINGULARITY CORE : CORE EXPOSED");
            headerText_->SetColor(kHeaderExposedColor);
        } else {
            headerText_->SetText(L"// SINGULARITY CORE : SHIELD ACTIVE");
            headerText_->SetColor(kHeaderShieldedColor);
        }
    }

    if (statusSubText_ &&
        (isExposed != wasCoreExposed_ || shieldCount != lastShieldCount_ || hpPercent != lastHpPercent_)) {
        if (isExposed) {
            statusSubText_->SetText(L"CORE VULNERABLE  //  HP " + std::to_wstring(hpPercent) + L"%");
            statusSubText_->SetColor(kSubExposedColor);
        } else {
            statusSubText_->SetText(L"SHIELD: " + std::to_wstring(shieldCount) + L" / " + std::to_wstring(maxShields) +
                                    L"  [STRIP SHIELD TO EXPOSE CORE]");
            statusSubText_->SetColor(kSubShieldedColor);
        }
    }

    wasCoreExposed_ = isExposed;
    lastShieldCount_ = shieldCount;
    lastHpPercent_ = hpPercent;
}
