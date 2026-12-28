#include "UI/PlayerStatusHUDComponent.h"
#include <cstdint>
#include "Core/System/IrufemiEngine.h"
#include "Player/PlayerHealthComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Audio/SoundHelper.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace {

// -------------------------------------------------------------------------
// レイアウト・サイズ・ソート順定数
// -------------------------------------------------------------------------
constexpr float kHudBaseX = 45.0f;
constexpr float kHudBaseY = 32.0f;
constexpr float kHpBarY = 20.0f;
constexpr float kHpBarWidth = 180.0f;
constexpr float kHpBarHeight = 10.0f;
constexpr float kHpTextOffsetX = 10.0f;
constexpr float kHpTextOffsetY = -6.0f;

constexpr float kDebrisRowY = 38.0f;
constexpr float kDebrisLabelOffsetY = -5.0f;
constexpr float kPipStartX = 52.0f;
constexpr float kPipHeight = 8.0f;
constexpr float kPipAvailableWidth = 126.0f;
constexpr float kPipDefaultSpacing = 3.5f;
constexpr float kPipMinWidth = 6.0f;
constexpr float kPipMinSpacing = 2.0f;
constexpr float kPipMaxWidth = 18.0f;
constexpr float kPipMaxSpacing = 5.0f;
constexpr float kPipInnerPadding = 2.0f;
constexpr float kPipCountRightMargin = 5.0f;
constexpr int32_t kDefaultMaxPipCount = 10;

constexpr float kShiftRowY = 55.0f;
constexpr float kShiftLabelOffsetY = -5.0f;
constexpr float kShiftBarStartX = kPipStartX;
constexpr float kShiftBarWidth = kPipAvailableWidth;
constexpr float kShiftBarHeight = 5.0f;
constexpr float kShiftStatusOffsetX = kShiftBarStartX + kShiftBarWidth + 8.0f;

constexpr float kFontScaleHeader = 11.0f;
constexpr float kFontScaleDebris = 10.0f;
constexpr float kFontScaleShift = 10.0f;

constexpr float kDepthBg = 1.6f;
constexpr float kDepthText = 1.5f;
constexpr float kDepthGhostBar = 1.4f;
constexpr float kDepthPipFill = 1.3f;
constexpr float kDepthFrontBar = 1.2f;

constexpr int32_t kOrderBg = 5;
constexpr int32_t kOrderGhostBar = 6;
constexpr int32_t kOrderFrontBar = 7;
constexpr int32_t kOrderText = 10;

// -------------------------------------------------------------------------
// アニメーション・閾値定数
// -------------------------------------------------------------------------
constexpr float kHitFlashDuration = 0.12f;
constexpr float kHpFollowLerpSpeed = 25.0f;
constexpr float kGhostFollowLerpSpeed = 5.5f;
constexpr float kHpSafeThreshold = 0.50f;
constexpr float kHpWarningThreshold = 0.25f;
constexpr float kPercentScale = 100.0f;

constexpr float kPipPopStartScale = 1.35f;
constexpr float kPipPopDecaySpeed = 14.0f;
constexpr float kPipPopSnapEpsilon = 1.005f;
constexpr float kCriticalPulseSpeed = 7.0f;
constexpr float kShiftReadyFlashDuration = 0.16f;
constexpr float kShiftRejectFlashDuration = 0.18f;
constexpr float kShiftRejectSeVolume = 0.35f;
constexpr float kShiftRejectSePitch = 0.70f;

// -------------------------------------------------------------------------
// カラーパレット定数
// -------------------------------------------------------------------------
constexpr Irufemi::Vector4 kColorHeaderNormal{0.35f, 0.80f, 1.0f, 0.75f};
constexpr Irufemi::Vector4 kColorBarBgNormal{0.03f, 0.07f, 0.12f, 0.75f};
constexpr Irufemi::Vector4 kColorGhostBar{1.0f, 0.40f, 0.15f, 0.85f};
constexpr Irufemi::Vector4 kColorHpSafe{0.15f, 0.95f, 0.85f, 0.95f};
constexpr Irufemi::Vector4 kColorHpWarning{1.0f, 0.85f, 0.20f, 0.95f};
constexpr Irufemi::Vector4 kColorHpCritical{1.0f, 0.15f, 0.20f, 0.95f};
constexpr Irufemi::Vector4 kColorHpFlash{2.2f, 2.2f, 2.2f, 1.0f};
constexpr Irufemi::Vector4 kColorHpTextNormal{1.0f, 1.0f, 1.0f, 0.90f};
constexpr Irufemi::Vector4 kColorHpTextCritical{1.0f, 0.25f, 0.25f, 1.0f};

constexpr Irufemi::Vector4 kColorDebrisHeader{0.30f, 0.75f, 0.95f, 0.70f};
constexpr Irufemi::Vector4 kColorDebrisCount{0.60f, 0.85f, 1.0f, 0.75f};
constexpr Irufemi::Vector4 kColorPipFilled{0.15f, 0.90f, 1.0f, 0.95f};
constexpr Irufemi::Vector4 kColorPipEmpty{0.06f, 0.10f, 0.15f, 0.25f};

constexpr Irufemi::Vector4 kColorShiftHeader{0.30f, 0.75f, 0.95f, 0.70f};
constexpr Irufemi::Vector4 kColorShiftReady{0.18f, 0.92f, 1.0f, 0.95f};
constexpr Irufemi::Vector4 kColorShiftActive{0.85f, 1.45f, 1.60f, 1.0f};
constexpr Irufemi::Vector4 kColorShiftCharging{0.14f, 0.48f, 0.68f, 0.85f};
constexpr Irufemi::Vector4 kColorShiftReadyFlash{2.0f, 2.3f, 2.5f, 1.0f};
constexpr Irufemi::Vector4 kColorShiftReject{1.0f, 0.32f, 0.18f, 1.0f};
constexpr Irufemi::Vector4 kColorShiftStatusReady{0.45f, 0.95f, 1.0f, 0.90f};
constexpr Irufemi::Vector4 kColorShiftStatusCharging{0.55f, 0.72f, 0.85f, 0.72f};

constexpr float kCriticalHeaderRgbPeak = 0.25f;
constexpr float kCriticalHeaderAlpha = 0.95f;
constexpr float kCriticalBgRedPeak = 0.15f;
constexpr float kCriticalBgGreen = 0.03f;
constexpr float kCriticalBgBlue = 0.05f;
constexpr float kCriticalBgAlpha = 0.85f;

constexpr const char* kHudFontId = "NotoSansJP-Bold";

// -------------------------------------------------------------------------
// UI 生成ヘルパー (OAOO 共通化)
// -------------------------------------------------------------------------
std::pair<std::shared_ptr<Irufemi::GameObject>, Irufemi::TextRendererComponent*>
CreateTextElement(Irufemi::BaseScene* scene, const std::shared_ptr<Irufemi::GameObject>& parent,
                  const std::string& name, const Irufemi::Vector3& pos, float scale, const Irufemi::Vector4& color,
                  const std::wstring& initialText) {
    auto obj = std::make_shared<Irufemi::GameObject>(name);
    obj->SetIsSerializable(false);
    scene->AddGameObject(obj);
    parent->AddChild(obj);
    if (auto t = obj->GetTransform()) {
        t->SetPosition(pos);
    }
    auto* text = obj->AddComponent<Irufemi::TextRendererComponent>().get();
    text->SetFontId(kHudFontId);
    text->SetAlignment(Irufemi::TextAlignment::Left);
    text->SetBaseScale(scale);
    text->SetLayer(Irufemi::UILayer::GameHUD);
    text->SetSortingOrder(kOrderText);
    text->SetColor(color);
    text->SetText(initialText);
    obj->Initialize();
    return {obj, text};
}

std::pair<std::shared_ptr<Irufemi::GameObject>, Irufemi::SpriteRendererComponent*>
CreateSpriteElement(Irufemi::BaseScene* scene, const std::shared_ptr<Irufemi::GameObject>& parent,
                    const std::string& name, const Irufemi::Vector3& pos, const Irufemi::Vector2& size,
                    const Irufemi::Vector2& anchor, const Irufemi::Vector4& color, int32_t sortingOrder) {
    auto obj = std::make_shared<Irufemi::GameObject>(name);
    obj->SetIsSerializable(false);
    scene->AddGameObject(obj);
    parent->AddChild(obj);
    if (auto t = obj->GetTransform()) {
        t->SetPosition(pos);
    }
    auto* sprite = obj->AddComponent<Irufemi::SpriteRendererComponent>().get();
    sprite->SetBaseSize(size);
    sprite->SetAnchor(anchor);
    sprite->SetColor(color);
    sprite->SetLayer(Irufemi::UILayer::GameHUD);
    sprite->SetSortingOrder(sortingOrder);
    obj->Initialize();
    return {obj, sprite};
}

} // namespace

PlayerStatusHUDComponent::PlayerStatusHUDComponent() = default;
PlayerStatusHUDComponent::~PlayerStatusHUDComponent() = default;

PlayerStatusHUDComponent* PlayerStatusHUDComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    if (auto obj = scene->FindGameObject("PlayerStatusHUD")) {
        if (auto comp = obj->GetComponent<PlayerStatusHUDComponent>()) {
            return comp;
        }
    }

    auto hudObj = std::make_shared<Irufemi::GameObject>("PlayerStatusHUD");
    hudObj->SetIsSerializable(false);
    auto comp = hudObj->AddComponent<PlayerStatusHUDComponent>();
    scene->AddGameObject(hudObj);
    hudObj->Initialize();
    return comp.get();
}

void PlayerStatusHUDComponent::Initialize() {
    EnsureUIElements();
}

void PlayerStatusHUDComponent::Start() {
    EnsureUIElements();
    BindPlayerComponents();
}

void PlayerStatusHUDComponent::OnDestroy() {
    UnbindShiftRejectedListener();
    UnbindHealthChangedListener();
}

void PlayerStatusHUDComponent::UnbindShiftRejectedListener() {
    if (shiftRejectedListenerId_ != 0) {
        if (auto player = playerObj_.lock()) {
            if (auto railComp = player->GetComponent<RailShooterPlayerComponent>()) {
                railComp->RemoveOnShiftRejectedListener(shiftRejectedListenerId_);
            }
        }
        shiftRejectedListenerId_ = 0;
    }
}

void PlayerStatusHUDComponent::UnbindHealthChangedListener() {
    if (healthChangedListenerId_ != 0) {
        if (auto player = playerObj_.lock()) {
            if (auto healthComp = player->GetComponent<PlayerHealthComponent>()) {
                healthComp->RemoveOnHealthChangedListener(healthChangedListenerId_);
            }
        }
        healthChangedListenerId_ = 0;
    }
}

void PlayerStatusHUDComponent::OnShiftRejected() {
    shiftRejectFlashTimer_ = kShiftRejectFlashDuration;
    SoundHelper::Play(GameSE::HudSnap, kShiftRejectSeVolume, kShiftRejectSePitch);
}

void PlayerStatusHUDComponent::SetVisible(bool visible) {
    isVisible_ = visible;
    if (rootContainerObj_) {
        rootContainerObj_->SetIsActive(visible);
    }
}

void PlayerStatusHUDComponent::EnsureUIElements() {
    if (isElementsCreated_ || !gameObject_) {
        return;
    }
    auto scene = gameObject_->GetScene();
    if (!scene) {
        return;
    }

    // 1. ルートコンテナ（透過フレームレスデザイン）
    rootContainerObj_ = std::make_shared<Irufemi::GameObject>("HUD_PlayerStatusRoot");
    rootContainerObj_->SetIsSerializable(false);
    scene->AddGameObject(rootContainerObj_);
    if (auto t = rootContainerObj_->GetTransform()) {
        t->SetPosition({kHudBaseX, kHudBaseY, 0.0f});
    }

    // 2. HPヘッダーテキスト
    std::tie(hpHeaderObj_, hpHeaderText_) =
        CreateTextElement(scene, rootContainerObj_, "HUD_HPHeader", {0.0f, 0.0f, kDepthText}, kFontScaleHeader,
                          kColorHeaderNormal, L"// HULL INTEGRITY");

    // 3. HPゲージ枠（スリット構造）
    std::tie(hpBarBgObj_, hpBarBgSprite_) =
        CreateSpriteElement(scene, rootContainerObj_, "HUD_HPBarBg", {0.0f, kHpBarY, kDepthBg},
                            {kHpBarWidth, kHpBarHeight}, {0.0f, 0.5f}, kColorBarBgNormal, kOrderBg);

    // 4. HP Ghost Bar（後追い遅延バー）
    std::tie(hpGhostBarObj_, hpGhostBarSprite_) =
        CreateSpriteElement(scene, rootContainerObj_, "HUD_HPGhostBar", {0.0f, kHpBarY, kDepthGhostBar},
                            {kHpBarWidth, kHpBarHeight}, {0.0f, 0.5f}, kColorGhostBar, kOrderGhostBar);

    // 5. HP Front Bar（即時実HPバー）
    std::tie(hpFrontBarObj_, hpFrontBarSprite_) =
        CreateSpriteElement(scene, rootContainerObj_, "HUD_HPFrontBar", {0.0f, kHpBarY, kDepthFrontBar},
                            {kHpBarWidth, kHpBarHeight}, {0.0f, 0.5f}, kColorHpSafe, kOrderFrontBar);

    // 6. HPパーセントテキスト
    std::tie(hpTextObj_, hpText_) =
        CreateTextElement(scene, rootContainerObj_, "HUD_HPText",
                          {kHpBarWidth + kHpTextOffsetX, kHpBarY + kHpTextOffsetY, kDepthFrontBar}, kFontScaleHeader,
                          kColorHpTextNormal, L"100%");

    // 7. デブリヘッダー（HPバー直下）
    std::tie(debrisHeaderObj_, debrisHeaderText_) = CreateTextElement(
        scene, rootContainerObj_, "HUD_DebrisHeader", {0.0f, kDebrisRowY + kDebrisLabelOffsetY, kDepthText},
        kFontScaleDebris, kColorDebrisHeader, L"DEBRIS");

    // 8. デブリカウントテキスト
    std::tie(debrisCountObj_, debrisCountText_) = CreateTextElement(
        scene, rootContainerObj_, "HUD_DebrisCount", {0.0f, kDebrisRowY + kDebrisLabelOffsetY, kDepthText},
        kFontScaleDebris, kColorDebrisCount, L"(0/10)");

    // 9. 動的Pipスロットの初期構築（10個またはプレイヤー設定）
    int32_t initialMax = cachedGravityComp_ ? cachedGravityComp_->GetMaxOrbitCount() : kDefaultMaxPipCount;
    SetupDebrisPips(initialMax);

    // 10. グラビティ・シフト クールダウンバー（DEBRIS行直下）
    std::tie(shiftHeaderObj_, shiftHeaderText_) = CreateTextElement(scene, rootContainerObj_, "HUD_ShiftHeader",
                                                                    {0.0f, kShiftRowY + kShiftLabelOffsetY, kDepthText},
                                                                    kFontScaleShift, kColorShiftHeader, L"SHIFT");

    std::tie(shiftBarBgObj_, shiftBarBgSprite_) =
        CreateSpriteElement(scene, rootContainerObj_, "HUD_ShiftBarBg", {kShiftBarStartX, kShiftRowY, kDepthBg},
                            {kShiftBarWidth, kShiftBarHeight}, {0.0f, 0.5f}, kColorBarBgNormal, kOrderBg);

    std::tie(shiftBarFillObj_, shiftBarFillSprite_) =
        CreateSpriteElement(scene, rootContainerObj_, "HUD_ShiftBarFill", {kShiftBarStartX, kShiftRowY, kDepthFrontBar},
                            {kShiftBarWidth, kShiftBarHeight}, {0.0f, 0.5f}, kColorShiftReady, kOrderFrontBar);

    std::tie(shiftStatusObj_, shiftStatusText_) = CreateTextElement(
        scene, rootContainerObj_, "HUD_ShiftStatus", {kShiftStatusOffsetX, kShiftRowY + kShiftLabelOffsetY, kDepthText},
        kFontScaleShift, kColorShiftStatusReady, L"READY");

    rootContainerObj_->Initialize();
    isElementsCreated_ = true;
}

void PlayerStatusHUDComponent::SetupDebrisPips(int32_t maxCount) {
    if (maxCount <= 0) {
        maxCount = kDefaultMaxPipCount;
    }
    if (maxPipCount_ == maxCount && !debrisPipBgObjs_.empty()) {
        return;
    }

    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene || !rootContainerObj_) {
        return;
    }

    // 既存Pipのクリーンアップ
    for (auto& obj : debrisPipBgObjs_) {
        if (obj) {
            rootContainerObj_->RemoveChild(obj);
            obj->Destroy();
        }
    }
    for (auto& obj : debrisPipFillObjs_) {
        if (obj) {
            rootContainerObj_->RemoveChild(obj);
            obj->Destroy();
        }
    }
    debrisPipBgObjs_.clear();
    debrisPipFillObjs_.clear();
    debrisPipFillSprites_.clear();
    pipPopScales_.clear();

    maxPipCount_ = maxCount;
    debrisPipBgObjs_.resize(maxPipCount_);
    debrisPipFillObjs_.resize(maxPipCount_);
    debrisPipFillSprites_.resize(maxPipCount_, nullptr);
    pipPopScales_.resize(maxPipCount_, 1.0f);

    // HPバーの右端直下にフィットするよう、スロット数に応じて幅・間隔を算出
    float pipSpacing = kPipDefaultSpacing;
    float pipW = (kPipAvailableWidth - (maxPipCount_ - 1) * pipSpacing) / static_cast<float>(maxPipCount_);
    if (pipW < kPipMinWidth) {
        pipW = kPipMinWidth;
        pipSpacing = kPipMinSpacing;
    } else if (pipW > kPipMaxWidth) {
        pipW = kPipMaxWidth;
        pipSpacing = kPipMaxSpacing;
    }
    pipWidth_ = pipW;
    pipHeight_ = kPipHeight;

    for (int32_t i = 0; i < maxPipCount_; ++i) {
        float pipX = kPipStartX + i * (pipW + pipSpacing);
        float centerX = pipX + pipW * 0.5f;

        // Pip背景枠
        auto [bgObj, bgSprite] = CreateSpriteElement(scene, rootContainerObj_, "HUD_PipBg_" + std::to_string(i),
                                                     {centerX, kDebrisRowY, kDepthText}, {pipW, kPipHeight},
                                                     {0.5f, 0.5f}, kColorBarBgNormal, kOrderBg);
        (void)bgSprite;
        debrisPipBgObjs_[i] = bgObj;

        // Pip充填バー
        auto [fillObj, fillSprite] = CreateSpriteElement(
            scene, rootContainerObj_, "HUD_PipFill_" + std::to_string(i), {centerX, kDebrisRowY, kDepthPipFill},
            {(std::max)(1.0f, pipW - kPipInnerPadding), kPipHeight - kPipInnerPadding}, {0.5f, 0.5f}, kColorPipEmpty,
            kOrderFrontBar);
        debrisPipFillObjs_[i] = fillObj;
        debrisPipFillSprites_[i] = fillSprite;
        pipPopScales_[i] = 1.0f;
    }

    // デブリカウントテキスト位置の更新（最後のスロットの右横）
    float countX = kPipStartX + maxPipCount_ * (pipW + pipSpacing) + kPipCountRightMargin;
    if (debrisCountObj_) {
        if (auto t = debrisCountObj_->GetTransform()) {
            t->SetPosition({countX, kDebrisRowY + kDebrisLabelOffsetY, kDepthText});
        }
    }
    if (debrisCountText_) {
        debrisCountText_->SetText(L"(0/" + std::to_wstring(maxPipCount_) + L")");
    }
}

void PlayerStatusHUDComponent::BindPlayerComponents() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    auto player = scene->FindGameObject("Player");
    if (!player) {
        return;
    }

    UnbindShiftRejectedListener();
    UnbindHealthChangedListener();
    playerObj_ = player;

    cachedHealthComp_ = player->GetComponent<PlayerHealthComponent>();
    cachedGravityComp_ = player->GetComponent<GravityPlayerComponent>();
    cachedRailPlayerComp_ = player->GetComponent<RailShooterPlayerComponent>();

    if (cachedRailPlayerComp_ && gameObject_) {
        std::weak_ptr<Irufemi::GameObject> weakSelf = gameObject_->shared_from_this();
        shiftRejectedListenerId_ = cachedRailPlayerComp_->AddOnShiftRejectedListener([this, weakSelf]() {
            if (!weakSelf.expired()) {
                OnShiftRejected();
            }
        });
    }

    if (cachedGravityComp_) {
        SetupDebrisPips(cachedGravityComp_->GetMaxOrbitCount());
    }

    if (cachedHealthComp_ && gameObject_) {
        int32_t maxHp = cachedHealthComp_->GetMaxHp();
        int32_t hp = cachedHealthComp_->GetHp();
        currentHpRatio_ = (maxHp > 0) ? static_cast<float>(hp) / maxHp : 1.0f;
        targetHpRatio_ = currentHpRatio_;
        ghostHpRatio_ = currentHpRatio_;

        std::weak_ptr<Irufemi::GameObject> weakSelf = gameObject_->weak_from_this();
        healthChangedListenerId_ = cachedHealthComp_->AddOnHealthChangedListener(
            [this, weakSelf](int32_t currentHp, int32_t maxHp) {
                if (weakSelf.expired()) {
                    return;
                }
                targetHpRatio_ = (maxHp > 0) ? static_cast<float>(currentHp) / maxHp : 0.0f;
                targetHpRatio_ = std::clamp(targetHpRatio_, 0.0f, 1.0f);

                // 被弾時はGhost Barの遅延タイマーおよび白熱フラッシュを発火
                if (targetHpRatio_ < currentHpRatio_) {
                    ghostDelayTimer_ = kGhostDelayDuration;
                    hitFlashTimer_ = kHitFlashDuration;
                }
            });
    }
}

void PlayerStatusHUDComponent::Update() {
    if (!isVisible_) {
        return;
    }

    EnsureUIElements();

    // ポーズ画面（PauseScene）など別シーンが前面にある場合はHUDを自動非表示
    bool isCurrentSceneActive = true;
    if (auto engine = GetEngine()) {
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
    } else {
        if (isVisible_ && rootContainerObj_ && !rootContainerObj_->GetIsActive()) {
            rootContainerObj_->SetIsActive(true);
        }
    }

    if (!cachedHealthComp_ || !cachedGravityComp_ || !cachedRailPlayerComp_ || playerObj_.expired()) {
        BindPlayerComponents();
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    float dt = engine->GetGameDeltaTime();

    UpdateHealthAnimation(dt);
    UpdateDebrisPips(dt);
    UpdateShiftCooldown(dt);
    UpdateCriticalPulse(dt);
}

void PlayerStatusHUDComponent::UpdateHealthAnimation(float dt) {
    // 1. 実HPバーの即時・滑らかな追従
    currentHpRatio_ = std::lerp(currentHpRatio_, targetHpRatio_, (std::min)(1.0f, dt * kHpFollowLerpSpeed));

    // 2. Ghost Bar（後追いバー）の遅延＆減衰アニメーション
    if (ghostDelayTimer_ > 0.0f) {
        ghostDelayTimer_ -= dt;
    } else {
        ghostHpRatio_ = std::lerp(ghostHpRatio_, currentHpRatio_, (std::min)(1.0f, dt * kGhostFollowLerpSpeed));
    }
    if (ghostHpRatio_ < currentHpRatio_) {
        ghostHpRatio_ = currentHpRatio_;
    }

    // 3. スプライトサイズの更新（左端アンカー基準）
    if (hpFrontBarSprite_) {
        float frontW = (std::max)(0.0f, kHpBarWidth * currentHpRatio_);
        hpFrontBarSprite_->SetBaseSize({frontW, kHpBarHeight});

        // 被弾フラッシュまたはHP残量によるカラー変化
        if (hitFlashTimer_ > 0.0f) {
            hitFlashTimer_ -= dt;
            hpFrontBarSprite_->SetColor(kColorHpFlash); // 白熱閃光
        } else if (currentHpRatio_ > kHpSafeThreshold) {
            hpFrontBarSprite_->SetColor(kColorHpSafe); // ネオンエメラルドシアン
        } else if (currentHpRatio_ > kHpWarningThreshold) {
            hpFrontBarSprite_->SetColor(kColorHpWarning); // イエロー警告
        } else {
            // 危険域：赤色
            hpFrontBarSprite_->SetColor(kColorHpCritical);
        }
    }

    if (hpGhostBarSprite_) {
        float ghostW = (std::max)(0.0f, kHpBarWidth * ghostHpRatio_);
        hpGhostBarSprite_->SetBaseSize({ghostW, kHpBarHeight});
    }

    // 4. HPパーセント数値テキストの更新
    if (hpText_ && cachedHealthComp_) {
        int32_t percent = static_cast<int32_t>(std::round(std::clamp(currentHpRatio_, 0.0f, 1.0f) * kPercentScale));
        std::wstring text = std::to_wstring(percent) + L"%";
        hpText_->SetText(text);

        if (currentHpRatio_ <= kHpWarningThreshold) {
            hpText_->SetColor(kColorHpTextCritical);
        } else {
            hpText_->SetColor(kColorHpTextNormal);
        }
    }
}

void PlayerStatusHUDComponent::UpdateDebrisPips(float dt) {
    if (!cachedGravityComp_) {
        return;
    }

    int32_t maxCount = cachedGravityComp_->GetMaxOrbitCount();
    if (maxCount != maxPipCount_ || debrisPipBgObjs_.empty()) {
        SetupDebrisPips(maxCount);
    }

    int32_t currentCount = cachedGravityComp_->GetOrbitingDebrisCount();
    currentCount = std::clamp(currentCount, 0, maxPipCount_);

    // 新たにガレキをキャッチしたスロットに Pop-in アニメーションを付与
    if (currentCount > lastDebrisCount_) {
        for (int32_t i = lastDebrisCount_; i < currentCount; ++i) {
            if (i < maxPipCount_) {
                pipPopScales_[i] = kPipPopStartScale;
            }
        }
    }
    lastDebrisCount_ = currentCount;

    for (int32_t i = 0; i < maxPipCount_; ++i) {
        // Pop スケールの減衰
        if (pipPopScales_[i] > 1.0f) {
            pipPopScales_[i] = std::lerp(pipPopScales_[i], 1.0f, (std::min)(1.0f, dt * kPipPopDecaySpeed));
            if (pipPopScales_[i] < kPipPopSnapEpsilon) {
                pipPopScales_[i] = 1.0f;
            }
        }

        if (debrisPipFillSprites_[i]) {
            float s = pipPopScales_[i];
            float fillW = (std::max)(1.0f, pipWidth_ - kPipInnerPadding);
            float fillH = (std::max)(1.0f, pipHeight_ - kPipInnerPadding);
            debrisPipFillSprites_[i]->SetBaseSize({fillW * s, fillH * s});

            if (i < currentCount) {
                // 保持中：発光ネオンシアン
                debrisPipFillSprites_[i]->SetColor(kColorPipFilled);
            } else {
                // 空スロット：暗色半透明
                debrisPipFillSprites_[i]->SetColor(kColorPipEmpty);
            }
        }
    }

    if (debrisCountText_) {
        std::wstring countStr = L"(" + std::to_wstring(currentCount) + L"/" + std::to_wstring(maxPipCount_) + L")";
        debrisCountText_->SetText(countStr);
    }
}

void PlayerStatusHUDComponent::UpdateShiftCooldown(float dt) {
    if (!cachedRailPlayerComp_) {
        return;
    }

    const bool isShifting = cachedRailPlayerComp_->IsGravityShifting();
    const float cooldownRatio = std::clamp(cachedRailPlayerComp_->GetShiftCooldownRatio(), 0.0f, 1.0f);
    const bool isOnCooldown = (cooldownRatio > 0.001f);
    const float readyRatio = isShifting ? 1.0f : std::clamp(1.0f - cooldownRatio, 0.0f, 1.0f);

    // クールダウン終了の瞬間に白熱シアンフラッシュを発火
    if (wasShiftOnCooldown_ && !isOnCooldown && !isShifting) {
        shiftReadyFlashTimer_ = kShiftReadyFlashDuration;
    }
    wasShiftOnCooldown_ = isOnCooldown;

    if (shiftReadyFlashTimer_ > 0.0f) {
        shiftReadyFlashTimer_ = (std::max)(0.0f, shiftReadyFlashTimer_ - dt);
    }
    if (shiftRejectFlashTimer_ > 0.0f) {
        shiftRejectFlashTimer_ = (std::max)(0.0f, shiftRejectFlashTimer_ - dt);
    }

    if (shiftBarFillSprite_) {
        const float fillW = (std::max)(0.0f, kShiftBarWidth * readyRatio);
        shiftBarFillSprite_->SetBaseSize({fillW, kShiftBarHeight});

        if (shiftRejectFlashTimer_ > 0.0f) {
            shiftBarFillSprite_->SetColor(kColorShiftReject);
        } else if (shiftReadyFlashTimer_ > 0.0f) {
            shiftBarFillSprite_->SetColor(kColorShiftReadyFlash);
        } else if (isShifting) {
            shiftBarFillSprite_->SetColor(kColorShiftActive);
        } else if (!isOnCooldown) {
            shiftBarFillSprite_->SetColor(kColorShiftReady);
        } else {
            shiftBarFillSprite_->SetColor(kColorShiftCharging);
        }
    }

    if (shiftBarBgSprite_) {
        if (shiftRejectFlashTimer_ > 0.0f) {
            shiftBarBgSprite_->SetColor({0.25f, 0.05f, 0.04f, 0.88f});
        } else {
            shiftBarBgSprite_->SetColor(kColorBarBgNormal);
        }
    }

    if (shiftStatusText_) {
        if (shiftRejectFlashTimer_ > 0.0f) {
            int32_t percent = static_cast<int32_t>(std::round(readyRatio * kPercentScale));
            shiftStatusText_->SetText(std::to_wstring(percent) + L"%");
            shiftStatusText_->SetColor(kColorShiftReject);
        } else if (isShifting) {
            shiftStatusText_->SetText(L"ACTIVE");
            shiftStatusText_->SetColor(kColorShiftActive);
        } else if (!isOnCooldown) {
            shiftStatusText_->SetText(L"READY");
            shiftStatusText_->SetColor(shiftReadyFlashTimer_ > 0.0f ? kColorShiftReadyFlash : kColorShiftStatusReady);
        } else {
            int32_t percent = static_cast<int32_t>(std::round(readyRatio * kPercentScale));
            shiftStatusText_->SetText(std::to_wstring(percent) + L"%");
            shiftStatusText_->SetColor(kColorShiftStatusCharging);
        }
    }
}

void PlayerStatusHUDComponent::UpdateCriticalPulse(float dt) {
    if (currentHpRatio_ <= kHpWarningThreshold) {
        criticalPulseTimer_ += dt * kCriticalPulseSpeed;
        float pulse = (std::sin(criticalPulseTimer_) * 0.5f + 0.5f); // 0.0 〜 1.0

        if (hpHeaderText_) {
            hpHeaderText_->SetColor(
                {1.0f, kCriticalHeaderRgbPeak * pulse, kCriticalHeaderRgbPeak * pulse, kCriticalHeaderAlpha});
            hpHeaderText_->SetText(L"// CRITICAL WARNING");
        }
        if (hpBarBgSprite_) {
            hpBarBgSprite_->SetColor({kCriticalBgRedPeak * pulse, kCriticalBgGreen, kCriticalBgBlue, kCriticalBgAlpha});
        }
    } else {
        criticalPulseTimer_ = 0.0f;
        if (hpHeaderText_) {
            hpHeaderText_->SetColor(kColorHeaderNormal);
            hpHeaderText_->SetText(L"// HULL INTEGRITY");
        }
        if (hpBarBgSprite_) {
            hpBarBgSprite_->SetColor(kColorBarBgNormal);
        }
    }
}
