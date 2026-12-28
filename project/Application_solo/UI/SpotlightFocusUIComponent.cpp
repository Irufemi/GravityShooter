#include "UI/SpotlightFocusUIComponent.h"
#include <cstdint>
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

namespace {
constexpr float kMinFadeDurationSec = 0.01f;
constexpr float kMinVisibleIntensity = 0.001f;
constexpr float kScreenEdgeMarginPx = 40.0f;
} // namespace

SpotlightFocusUIComponent* SpotlightFocusUIComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return nullptr;
    }
    // 既存のスポットライトオーバーレイがあれば再利用し、未生成なら新規作成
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

    // スポットライトシェーダー用の定数バッファを初期化
    if (!constantBuffer_.IsInitialized()) {
        constantBuffer_.Initialize(dx);
        constantBuffer_.UpdateAll(params_);
    }

    // フルスクリーン覆い用のスプライトオブジェクトを生成し、カスタムPSOとCBVを設定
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
    // 画面座標の円形スポットへフォーカスし、フェードインと収縮スナップを開始
    EnsureResources();
    trackingMode_ = TrackingMode::ScreenSpace;
    trackedWorldObj_.reset();
    multiSpots_.clear();
    singleCenterPx_ = centerPx;
    targetHalfSizePx_ = {radiusPx, radiusPx};
    targetCornerRadiusPx_ = radiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, kMinFadeDurationSec);
    snapTimer_ = 0.0f;
}

void SpotlightFocusUIComponent::FocusRoundedRectScreen(const Irufemi::Vector2& centerPx,
                                                       const Irufemi::Vector2& halfSizePx, float cornerRadiusPx,
                                                       float fadeInSec) {
    EnsureResources();
    trackingMode_ = TrackingMode::ScreenSpace;
    trackedWorldObj_.reset();
    multiSpots_.clear();
    singleCenterPx_ = centerPx;
    targetHalfSizePx_ = halfSizePx;
    targetCornerRadiusPx_ = cornerRadiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, kMinFadeDurationSec);
    snapTimer_ = 0.0f;
}

void SpotlightFocusUIComponent::FocusWorldPosition(const Irufemi::Vector3& worldPos, float radiusPx, float fadeInSec) {
    // ワールド座標追跡モードへ切り替え、初回フレームから位置がずれないよう即時投影
    EnsureResources();
    trackingMode_ = TrackingMode::WorldPosition;
    trackedWorldPos_ = worldPos;
    trackedWorldObj_.reset();
    multiSpots_.clear();
    targetHalfSizePx_ = {radiusPx, radiusPx};
    targetCornerRadiusPx_ = radiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, kMinFadeDurationSec);
    snapTimer_ = 0.0f;

    Irufemi::Vector2 projected{};
    if (ProjectWorldToUI(worldPos, projected)) {
        singleCenterPx_ = projected;
    }
}

void SpotlightFocusUIComponent::UpdateWorldPosition(const Irufemi::Vector3& worldPos) {
    trackedWorldPos_ = worldPos;
    if (trackingMode_ == TrackingMode::WorldPosition) {
        Irufemi::Vector2 projected{};
        if (ProjectWorldToUI(worldPos, projected)) {
            singleCenterPx_ = projected;
        }
    }
}

void SpotlightFocusUIComponent::FocusWorldObject(const std::shared_ptr<Irufemi::GameObject>& targetObj, float radiusPx,
                                                 float fadeInSec) {
    EnsureResources();
    trackingMode_ = TrackingMode::WorldObject;
    trackedWorldObj_ = targetObj;
    multiSpots_.clear();
    targetHalfSizePx_ = {radiusPx, radiusPx};
    targetCornerRadiusPx_ = radiusPx;
    isFocusActive_ = true;
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, kMinFadeDurationSec);
    snapTimer_ = 0.0f;

    if (targetObj) {
        if (auto t = targetObj->GetComponent<Irufemi::TransformComponent>()) {
            Irufemi::Vector2 projected{};
            if (ProjectWorldToUI(t->GetWorldPosition(), projected)) {
                singleCenterPx_ = projected;
            }
        }
    }
}

void SpotlightFocusUIComponent::FocusMultipleWorldObjects(
    const std::vector<std::shared_ptr<Irufemi::GameObject>>& primaryObjs, float primaryRadiusPx,
    const std::shared_ptr<Irufemi::GameObject>& secondaryObj, float secondaryRadiusPx, float fadeInSec) {
    EnsureResources();
    trackingMode_ = TrackingMode::MultipleWorldObjects;
    trackedWorldObj_.reset();
    multiSpots_.clear();

    // Secondary（文脈対象：敵本体）を先に登録し、Primary（各シールド）を後続登録（最大 kMaxSpots）
    if (secondaryObj && static_cast<int32_t>(multiSpots_.size()) < kMaxSpots) {
        MultiSpotEntry entry{};
        entry.obj = secondaryObj;
        entry.radiusPx = secondaryRadiusPx;
        entry.isSecondary = true;
        if (auto t = secondaryObj->GetComponent<Irufemi::TransformComponent>()) {
            ProjectWorldToUI(t->GetWorldPosition(), entry.lastUiPos);
        }
        multiSpots_.push_back(entry);
    }

    for (const auto& obj : primaryObjs) {
        if (!obj || static_cast<int32_t>(multiSpots_.size()) >= kMaxSpots) {
            continue;
        }
        MultiSpotEntry entry{};
        entry.obj = obj;
        entry.radiusPx = primaryRadiusPx;
        entry.isSecondary = false;
        if (auto t = obj->GetComponent<Irufemi::TransformComponent>()) {
            ProjectWorldToUI(t->GetWorldPosition(), entry.lastUiPos);
        }
        multiSpots_.push_back(entry);
    }

    isFocusActive_ = !multiSpots_.empty();
    fadeSpeed_ = 1.0f / (std::max)(fadeInSec, kMinFadeDurationSec);
    snapTimer_ = 0.0f;
}

void SpotlightFocusUIComponent::ClearFocus(float fadeOutSec) {
    isFocusActive_ = false;
    fadeSpeed_ = 1.0f / (std::max)(fadeOutSec, kMinFadeDurationSec);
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

    // ワールド座標をクリップ空間へ変換し、カメラ背面・遠方クリップ外を除外
    Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();
    Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);
    if (clipPos.z <= 0.0f || clipPos.z >= 1.0f) {
        return false;
    }

    // NDC座標をビューポートピクセル座標経由でUI空間座標へ変換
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

    if (currentIntensity_ <= kMinVisibleIntensity) {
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

    // 3. 収縮スナップアニメーション (2.2x -> 1.0x, EaseOutCubic)
    if (snapTimer_ < 1.0f) {
        snapTimer_ = (std::min)(1.0f, snapTimer_ + dt / kSnapDuration_);
    }
    float eased = Irufemi::EaseOutCubic(snapTimer_);
    float scaleMult = std::lerp(kSnapStartMultiplier_, 1.0f, eased);

    // 4. 単一／複数ターゲットのスクリーン投影と定数バッファ構築
    const float clampMinX = (std::min)(kScreenEdgeMarginPx, res.x * 0.5f);
    const float clampMaxX = (std::max)(clampMinX, res.x - kScreenEdgeMarginPx);
    const float clampMinY = (std::min)(kScreenEdgeMarginPx, res.y * 0.5f);
    const float clampMaxY = (std::max)(clampMinY, res.y - kScreenEdgeMarginPx);

    if (trackingMode_ == TrackingMode::MultipleWorldObjects) {
        // 複数ターゲット追跡: 生存中の各オブジェクトを投影してスポット配列へ詰め、全滅時は自動解除
        int32_t activeSpotCount = 0;
        for (auto& entry : multiSpots_) {
            if (activeSpotCount >= kMaxSpots) {
                break;
            }
            if (auto target = entry.obj.lock()) {
                if (target->GetIsActive() && !target->IsDestroyed()) {
                    if (auto t = target->GetComponent<Irufemi::TransformComponent>()) {
                        Irufemi::Vector2 projected{};
                        if (ProjectWorldToUI(t->GetWorldPosition(), projected)) {
                            entry.lastUiPos = projected;
                        }
                    }
                    float cx = std::clamp(entry.lastUiPos.x, clampMinX, clampMaxX);
                    float cy = std::clamp(entry.lastUiPos.y, clampMinY, clampMaxY);
                    float r = entry.radiusPx * scaleMult;
                    params_.spotRects[activeSpotCount] = {cx, cy, r, r};
                    params_.spotStyles[activeSpotCount] = {r, 1.0f, entry.isSecondary ? 1.0f : 0.0f, 0.0f};
                    ++activeSpotCount;
                }
            }
        }
        params_.spotCount = activeSpotCount;
        if (activeSpotCount == 0) {
            isFocusActive_ = false;
        }
    } else {
        // 単一ターゲット追跡: ワールドオブジェクトまたは固定ワールド座標をUI座標へ投影
        if (trackingMode_ == TrackingMode::WorldObject) {
            if (auto target = trackedWorldObj_.lock()) {
                if (target->GetIsActive() && !target->IsDestroyed()) {
                    if (auto t = target->GetComponent<Irufemi::TransformComponent>()) {
                        Irufemi::Vector2 projected{};
                        if (ProjectWorldToUI(t->GetWorldPosition(), projected)) {
                            singleCenterPx_ = projected;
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
                singleCenterPx_ = projected;
            }
        }

        // 画面外への飛び出しをクランプしてリングが完全に見失われないように保護
        float cx = std::clamp(singleCenterPx_.x, clampMinX, clampMaxX);
        float cy = std::clamp(singleCenterPx_.y, clampMinY, clampMaxY);
        float hx = targetHalfSizePx_.x * scaleMult;
        float hy = targetHalfSizePx_.y * scaleMult;
        float cr = targetCornerRadiusPx_ * scaleMult;
        params_.spotCount = 1;
        params_.spotRects[0] = {cx, cy, hx, hy};
        params_.spotStyles[0] = {cr, 1.0f, 0.0f, 0.0f};
    }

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
