#include "UI/SpotlightFocusUIComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/SpriteRendererComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Math/MathFunction.h"
#include "Core/Utility/Ease.h"
#include <algorithm>
#include <cmath>

SpotlightFocusUIComponent* SpotlightFocusUIComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    if (auto existing = scene->FindGameObject("UI_SpotlightFocusOverlay")) {
        if (auto comp = existing->GetComponent<SpotlightFocusUIComponent>()) {
            return comp;
        }
    }

    auto obj = std::make_shared<Irufemi::GameObject>("UI_SpotlightFocusOverlay");
    scene->AddGameObject(obj);
    auto comp = obj->AddComponent<SpotlightFocusUIComponent>();
    obj->Initialize();
    return comp.get();
}

void SpotlightFocusUIComponent::Initialize() {
    EnsureResources();
}

void SpotlightFocusUIComponent::Start() {
    EnsureResources();
}

void SpotlightFocusUIComponent::EnsureResources() {
    if (isResourcesCreated_) {
        return;
    }
    auto engine = GetEngine();
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!engine || !scene) {
        return;
    }

    auto dx = engine->GetDirectXCommon();
    if (!dx) {
        return;
    }

    if (!constantBuffer_.IsInitialized()) {
        constantBuffer_.Initialize(dx);
        constantBuffer_.UpdateAll(params_);
    }

    const Irufemi::Vector2 res = engine->GetGameResolution();
    params_.resolution = res;

    overlayObj_ = std::make_shared<Irufemi::GameObject>("SpotlightMask_FullScreen");
    scene->AddGameObject(overlayObj_);
    gameObject_->AddChild(overlayObj_);

    if (auto t = overlayObj_->GetTransform()) {
        t->SetPosition({res.x * 0.5f, res.y * 0.5f, 0.0f});
    }

    overlaySprite_ = overlayObj_->AddComponent<Irufemi::SpriteRendererComponent>().get();
    overlaySprite_->SetBaseSize(res);
    overlaySprite_->SetAnchor({0.5f, 0.5f});
    overlaySprite_->SetColor({1.0f, 1.0f, 1.0f, 1.0f});
    overlaySprite_->SetLayer(Irufemi::UILayer::SystemOverlay);
    overlaySprite_->SetSortingOrder(0);
    overlaySprite_->SetCustomPSO("SpotlightMask", Irufemi::BlendMode::kBlendModeNormal,
                                 Irufemi::PSOManager::DepthWrite::Off, Irufemi::PSOManager::CullMode::None);
    overlaySprite_->SetCustomCBVAddress(constantBuffer_.GetGPUVirtualAddress(dx->GetFrameIndex()));

    overlayObj_->Initialize();
    overlayObj_->SetActive(false);

    isResourcesCreated_ = true;
}

void SpotlightFocusUIComponent::FocusCircleScreen(const Irufemi::Vector2& centerPx, float radiusPx, float fadeInSec) {
    EnsureResources();
    trackingMode_ = TrackingMode::ScreenSpace;
    trackedWorldObj_.reset();
    params_.centerPx = centerPx;
    targetHalfSizePx_ = {radiusPx, radiusPx};
    targetCornerRadiusPx_ = radiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, 0.01f);
    snapTimer_ = 0.0f;
}

void SpotlightFocusUIComponent::FocusRoundedRectScreen(const Irufemi::Vector2& centerPx,
                                                       const Irufemi::Vector2& halfSizePx, float cornerRadiusPx,
                                                       float fadeInSec) {
    EnsureResources();
    trackingMode_ = TrackingMode::ScreenSpace;
    trackedWorldObj_.reset();
    params_.centerPx = centerPx;
    targetHalfSizePx_ = halfSizePx;
    targetCornerRadiusPx_ = cornerRadiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, 0.01f);
    snapTimer_ = 0.0f;
}

void SpotlightFocusUIComponent::FocusWorldPosition(const Irufemi::Vector3& worldPos, float radiusPx, float fadeInSec) {
    EnsureResources();
    trackingMode_ = TrackingMode::WorldPosition;
    trackedWorldPos_ = worldPos;
    trackedWorldObj_.reset();
    targetHalfSizePx_ = {radiusPx, radiusPx};
    targetCornerRadiusPx_ = radiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, 0.01f);
    snapTimer_ = 0.0f;

    Irufemi::Vector2 projected{};
    if (ProjectWorldToUI(worldPos, projected)) {
        params_.centerPx = projected;
    }
}

void SpotlightFocusUIComponent::UpdateWorldPosition(const Irufemi::Vector3& worldPos) {
    trackedWorldPos_ = worldPos;
    if (trackingMode_ == TrackingMode::WorldPosition) {
        Irufemi::Vector2 projected{};
        if (ProjectWorldToUI(worldPos, projected)) {
            params_.centerPx = projected;
        }
    }
}

void SpotlightFocusUIComponent::FocusWorldObject(const std::shared_ptr<Irufemi::GameObject>& targetObj, float radiusPx,
                                                 float fadeInSec) {
    EnsureResources();
    trackingMode_ = TrackingMode::WorldObject;
    trackedWorldObj_ = targetObj;
    targetHalfSizePx_ = {radiusPx, radiusPx};
    targetCornerRadiusPx_ = radiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, 0.01f);
    snapTimer_ = 0.0f;

    if (targetObj) {
        if (auto t = targetObj->GetComponent<Irufemi::TransformComponent>()) {
            Irufemi::Vector2 projected{};
            if (ProjectWorldToUI(t->GetWorldPosition(), projected)) {
                params_.centerPx = projected;
            }
        }
    }
}

void SpotlightFocusUIComponent::ClearFocus(float fadeOutSec) {
    isFocusActive_ = false;
    fadeSpeed_ = 1.0f / (std::max)(fadeOutSec, 0.01f);
}

bool SpotlightFocusUIComponent::ProjectWorldToUI(const Irufemi::Vector3& worldPos, Irufemi::Vector2& outUiPos) const {
    auto engine = GetEngine();
    if (!engine) {
        return false;
    }
    auto camMgr = engine->GetCameraManager();
    auto camera = camMgr ? camMgr->GetActiveCamera() : nullptr;
    if (!camera) {
        return false;
    }

    Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();
    Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);
    if (clipPos.z <= 0.0f || clipPos.z >= 1.0f) {
        return false;
    }

    float screenX = (clipPos.x + 1.0f) * 0.5f * camera->GetViewportWidth();
    float screenY = (1.0f - clipPos.y) * 0.5f * camera->GetViewportHeight();
    outUiPos = camera->ScreenToUIPosition({screenX, screenY});
    return true;
}

void SpotlightFocusUIComponent::Update() {
    if (!isResourcesCreated_) {
        EnsureResources();
        if (!isResourcesCreated_) {
            return;
        }
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    // ポーズ・スローモーション中も滑らかに動くよう実時間 RealDeltaTime を使用
    float dt = engine->GetRealDeltaTime();
    elapsedTime_ += dt;

    // 1. 全体フェード強度の更新
    if (isFocusActive_) {
        currentIntensity_ = std::clamp(currentIntensity_ + dt * fadeSpeed_, 0.0f, 1.0f);
    } else {
        currentIntensity_ = std::clamp(currentIntensity_ - dt * fadeSpeed_, 0.0f, 1.0f);
    }

    if (currentIntensity_ <= 0.001f) {
        if (overlayObj_ && overlayObj_->GetIsActive()) {
            overlayObj_->SetActive(false);
        }
        return;
    }

    if (overlayObj_ && !overlayObj_->GetIsActive()) {
        overlayObj_->SetActive(true);
    }

    // 2. 画面解像度への動的同期
    const Irufemi::Vector2 res = engine->GetGameResolution();
    params_.resolution = res;
    if (overlayObj_ && overlaySprite_) {
        if (auto t = overlayObj_->GetTransform()) {
            t->SetPosition({res.x * 0.5f, res.y * 0.5f, 0.0f});
        }
        overlaySprite_->SetBaseSize(res);
    }

    // 3. 3Dターゲット追従座標の更新
    if (trackingMode_ == TrackingMode::WorldObject) {
        if (auto target = trackedWorldObj_.lock()) {
            if (target->GetIsActive() && !target->IsDestroyed()) {
                if (auto t = target->GetComponent<Irufemi::TransformComponent>()) {
                    Irufemi::Vector2 projected{};
                    if (ProjectWorldToUI(t->GetWorldPosition(), projected)) {
                        params_.centerPx = projected;
                    }
                }
            } else {
                isFocusActive_ = false;
            }
        } else {
            isFocusActive_ = false;
        }
    } else if (trackingMode_ == TrackingMode::WorldPosition) {
        Irufemi::Vector2 projected{};
        if (ProjectWorldToUI(trackedWorldPos_, projected)) {
            params_.centerPx = projected;
        }
    }

    // 画面外への飛び出しをクランプしてリングが完全に見失われないように保護
    params_.centerPx.x = std::clamp(params_.centerPx.x, 40.0f, res.x - 40.0f);
    params_.centerPx.y = std::clamp(params_.centerPx.y, 40.0f, res.y - 40.0f);

    // 4. 収縮スナップアニメーション (2.2x -> 1.0x, EaseOutCubic)
    if (snapTimer_ < 1.0f) {
        snapTimer_ = (std::min)(1.0f, snapTimer_ + dt / kSnapDuration_);
    }
    float eased = Irufemi::EaseOutCubic(snapTimer_);
    float scaleMult = std::lerp(kSnapStartMultiplier_, 1.0f, eased);

    params_.halfSizePx = {targetHalfSizePx_.x * scaleMult, targetHalfSizePx_.y * scaleMult};
    params_.cornerRadiusPx = targetCornerRadiusPx_ * scaleMult;
    params_.intensity = currentIntensity_;
    params_.time = elapsedTime_;

    // 5. 現フレームの定数バッファへ書き込み＆b6バインドアドレス更新
    if (auto dx = engine->GetDirectXCommon()) {
        const uint32_t frameIndex = dx->GetFrameIndex();
        constantBuffer_.Update(params_, frameIndex);
        if (overlaySprite_) {
            overlaySprite_->SetCustomCBVAddress(constantBuffer_.GetGPUVirtualAddress(frameIndex));
        }
    }
}
