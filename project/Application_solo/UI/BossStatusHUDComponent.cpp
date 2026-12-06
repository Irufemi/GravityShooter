#include "UI/BossStatusHUDComponent.h"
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
    constexpr float kBarY = 22.0f;

    // 2. ボス名・フェーズヘッダー
    headerObj_ = std::make_shared<Irufemi::GameObject>("HUD_BossHeader");
    headerObj_->SetIsSerializable(false);
    scene->AddGameObject(headerObj_);
    rootContainerObj_->AddChild(headerObj_);
    if (auto t = headerObj_->GetTransform()) {
        t->SetPosition({0.0f, 0.0f, 1.5f});
    }
    headerText_ = headerObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    headerText_->SetFontId("NotoSansJP-Bold");
    headerText_->SetAlignment(Irufemi::TextAlignment::Center);
    headerText_->SetBaseScale(12.0f);
    headerText_->SetLayer(Irufemi::UILayer::GameHUD);
    headerText_->SetSortingOrder(10);
    headerText_->SetColor({0.95f, 0.35f, 0.85f, 0.90f});
    headerText_->SetText(L"// SINGULARITY CORE : SHIELD ACTIVE");
    headerObj_->Initialize();

    // 3. HPゲージ背景枠
    hpBarBgObj_ = std::make_shared<Irufemi::GameObject>("HUD_BossHPBarBg");
    hpBarBgObj_->SetIsSerializable(false);
    scene->AddGameObject(hpBarBgObj_);
    rootContainerObj_->AddChild(hpBarBgObj_);
    if (auto t = hpBarBgObj_->GetTransform()) {
        t->SetPosition({-halfBarW, kBarY, 1.6f});
    }
    hpBarBgSprite_ = hpBarBgObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    hpBarBgSprite_->SetBaseSize({kBarWidth_, kBarHeight_});
    hpBarBgSprite_->SetAnchor({0.0f, 0.5f});
    hpBarBgSprite_->SetColor({0.05f, 0.03f, 0.08f, 0.80f});
    hpBarBgSprite_->SetLayer(Irufemi::UILayer::GameHUD);
    hpBarBgSprite_->SetSortingOrder(5);
    hpBarBgObj_->Initialize();

    // 4. HP Ghost Bar（後追い遅延バー）
    hpGhostBarObj_ = std::make_shared<Irufemi::GameObject>("HUD_BossHPGhostBar");
    hpGhostBarObj_->SetIsSerializable(false);
    scene->AddGameObject(hpGhostBarObj_);
    rootContainerObj_->AddChild(hpGhostBarObj_);
    if (auto t = hpGhostBarObj_->GetTransform()) {
        t->SetPosition({-halfBarW, kBarY, 1.4f});
    }
    hpGhostBarSprite_ = hpGhostBarObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    hpGhostBarSprite_->SetBaseSize({kBarWidth_, kBarHeight_});
    hpGhostBarSprite_->SetAnchor({0.0f, 0.5f});
    hpGhostBarSprite_->SetColor({1.0f, 0.50f, 0.15f, 0.90f});
    hpGhostBarSprite_->SetLayer(Irufemi::UILayer::GameHUD);
    hpGhostBarSprite_->SetSortingOrder(6);
    hpGhostBarObj_->Initialize();

    // 5. HP Front Bar（即時実HPバー）
    hpFrontBarObj_ = std::make_shared<Irufemi::GameObject>("HUD_BossHPFrontBar");
    hpFrontBarObj_->SetIsSerializable(false);
    scene->AddGameObject(hpFrontBarObj_);
    rootContainerObj_->AddChild(hpFrontBarObj_);
    if (auto t = hpFrontBarObj_->GetTransform()) {
        t->SetPosition({-halfBarW, kBarY, 1.2f});
    }
    hpFrontBarSprite_ = hpFrontBarObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    hpFrontBarSprite_->SetBaseSize({kBarWidth_, kBarHeight_});
    hpFrontBarSprite_->SetAnchor({0.0f, 0.5f});
    hpFrontBarSprite_->SetColor({0.55f, 0.25f, 0.65f, 0.85f});
    hpFrontBarSprite_->SetLayer(Irufemi::UILayer::GameHUD);
    hpFrontBarSprite_->SetSortingOrder(7);
    hpFrontBarObj_->Initialize();

    // 6. サブステータス（シールド残数 / コア露出HP%）
    statusSubObj_ = std::make_shared<Irufemi::GameObject>("HUD_BossStatusSub");
    statusSubObj_->SetIsSerializable(false);
    scene->AddGameObject(statusSubObj_);
    rootContainerObj_->AddChild(statusSubObj_);
    if (auto t = statusSubObj_->GetTransform()) {
        t->SetPosition({0.0f, kBarY + 12.0f, 1.5f});
    }
    statusSubText_ = statusSubObj_->AddComponent<Irufemi::TextRendererComponent>().get();
    statusSubText_->SetFontId("NotoSansJP-Bold");
    statusSubText_->SetAlignment(Irufemi::TextAlignment::Center);
    statusSubText_->SetBaseScale(10.0f);
    statusSubText_->SetLayer(Irufemi::UILayer::GameHUD);
    statusSubText_->SetSortingOrder(10);
    statusSubText_->SetColor({0.40f, 0.90f, 1.0f, 0.85f});
    statusSubText_->SetText(L"SHIELD: 10 / 10");
    statusSubObj_->Initialize();

    rootContainerObj_->Initialize();
    UpdateLayout();
    rootContainerObj_->SetIsActive(false);
    isElementsCreated_ = true;
}

void BossStatusHUDComponent::UpdateLayout() {
    if (!rootContainerObj_) {
        return;
    }
    float centerX = 640.0f;
    if (auto engine = GetEngine()) {
        auto res = engine->GetGameResolution();
        if (res.x > 0.0f) {
            centerX = res.x * 0.5f;
        }
    }
    if (auto t = rootContainerObj_->GetTransform()) {
        t->SetPosition({centerX, 34.0f, 0.0f});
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

    damageListenerId_ = bossComp->AddOnDamageTakenListener([this](float /*damage*/) {
        hitFlashTimer_ = 0.10f;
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
            shouldShow = bossObj->GetIsActive() && cachedBossComp_->IsCombatActive() &&
                         (cachedBossComp_->GetHp() > 0.0f);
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
    currentHpRatio_ = std::lerp(currentHpRatio_, targetHpRatio_, (std::min)(1.0f, dt * 22.0f));

    // 後追いGhost Barの遅延減衰
    if (ghostDelayTimer_ > 0.0f) {
        ghostDelayTimer_ -= dt;
    } else {
        ghostHpRatio_ = std::lerp(ghostHpRatio_, currentHpRatio_, (std::min)(1.0f, dt * 5.0f));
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
            hpFrontBarSprite_->SetColor({2.4f, 2.4f, 2.4f, 1.0f}); // 白熱閃光
        } else if (isExposed) {
            hpFrontBarSprite_->SetColor({0.98f, 0.18f, 0.28f, 0.95f}); // 露出時クリムゾン
        } else {
            hpFrontBarSprite_->SetColor({0.55f, 0.25f, 0.65f, 0.85f}); // シールド保護中パープル
        }
    }

    if (hpGhostBarSprite_) {
        float ghostW = (std::max)(0.0f, kBarWidth_ * ghostHpRatio_);
        hpGhostBarSprite_->SetBaseSize({ghostW, kBarHeight_});
    }

    // ヘッダー＆サブテキスト更新（変化時のみ文字列再構築）
    int shieldCount = cachedBossComp_->GetActiveShieldCount();
    int maxShields = cachedBossComp_->GetMaxShieldCount();
    int hpPercent = static_cast<int>(std::round(std::clamp(currentHpRatio_, 0.0f, 1.0f) * 100.0f));

    if (headerText_ && (isExposed != wasCoreExposed_ || lastShieldCount_ < 0)) {
        if (isExposed) {
            headerText_->SetText(L"// SINGULARITY CORE : CORE EXPOSED");
            headerText_->SetColor({1.0f, 0.85f, 0.20f, 0.95f});
        } else {
            headerText_->SetText(L"// SINGULARITY CORE : SHIELD ACTIVE");
            headerText_->SetColor({0.95f, 0.35f, 0.85f, 0.90f});
        }
    }

    if (statusSubText_ && (isExposed != wasCoreExposed_ || shieldCount != lastShieldCount_ || hpPercent != lastHpPercent_)) {
        if (isExposed) {
            statusSubText_->SetText(L"CORE VULNERABLE  //  HP " + std::to_wstring(hpPercent) + L"%");
            statusSubText_->SetColor({1.0f, 0.88f, 0.35f, 0.95f});
        } else {
            statusSubText_->SetText(L"SHIELD: " + std::to_wstring(shieldCount) + L" / " +
                                    std::to_wstring(maxShields) + L"  [STRIP SHIELD TO EXPOSE CORE]");
            statusSubText_->SetColor({0.40f, 0.90f, 1.0f, 0.85f});
        }
    }

    wasCoreExposed_ = isExposed;
    lastShieldCount_ = shieldCount;
    lastHpPercent_ = hpPercent;
}
