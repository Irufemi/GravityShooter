#include "UI/ReticleUIComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/Primitive2DRendererComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Player/PlayerTargetingComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include <cmath>
#include <algorithm>
#include <cstdint>

namespace {

const Irufemi::Vector2 kReticleSize = {36.0f, 36.0f};
constexpr float kReticleThickness = 2.0f;
constexpr int32_t kReticleSortingOrder = 20;

constexpr float kBootupInitialScale = 2.2f;
constexpr float kHoverPulseDuration = 0.2f;

const Irufemi::Vector4 kNormalColor = {0.1f, 0.85f, 1.0f, 0.65f};
const Irufemi::Vector4 kHoverColor = {1.0f, 0.35f, 0.2f, 0.85f};
constexpr float kHoverPulseScale = 1.18f;
constexpr float kHoverScale = 1.06f;

constexpr float kBootupSpringAmplitude = 1.2f;
constexpr float kBootupSpringDamping = 8.0f;
constexpr float kBootupSpringFrequency = 14.0f;
constexpr float kBootupFlashDecay = 10.0f;
constexpr float kScaleLerpSpeed = 16.0f;

} // namespace

void ReticleUIComponent::Initialize() {
    currentScale_ = 1.0f;
    pulseTimer_ = 0.0f;
    wasHovering_ = false;

    if (gameObject_) {
        primitiveRenderer_ = gameObject_->GetComponent<Irufemi::Primitive2DRendererComponent>();
        if (primitiveRenderer_) {
            primitiveRenderer_->SetShape(Irufemi::Primitive2DType::Ring);
            primitiveRenderer_->SetSize(kReticleSize);
            primitiveRenderer_->SetThickness(kReticleThickness);
            primitiveRenderer_->SetLayer(Irufemi::UILayer::GameHUD);
            primitiveRenderer_->SetSortingOrder(kReticleSortingOrder);
        }
    }

    // ゲーム開始時は画面中央から照準を開始
    if (auto engine = GetEngine()) {
        if (auto inputManager = engine->GetInputManager()) {
            inputManager->SetVirtualCursorPosition(engine->GetGameResolution() * 0.5f);
        }
    }
}

void ReticleUIComponent::TriggerBootupAnimation() {
    isBootingUp_ = true;
    bootupTimer_ = kBootupDuration_;
    currentScale_ = kBootupInitialScale;
}

void ReticleUIComponent::SyncRenderState() {
    if (!gameObject_) {
        return;
    }
    auto engine = GetEngine();
    auto transform = GetTransform();
    if (!engine || !transform) {
        return;
    }
    if (!primitiveRenderer_) {
        primitiveRenderer_ = gameObject_->GetComponent<Irufemi::Primitive2DRendererComponent>();
        if (primitiveRenderer_) {
            primitiveRenderer_->SetShape(Irufemi::Primitive2DType::Ring);
            primitiveRenderer_->SetSize({36.0f, 36.0f});
            primitiveRenderer_->SetThickness(2.0f);
            primitiveRenderer_->SetLayer(Irufemi::UILayer::GameHUD);
            primitiveRenderer_->SetSortingOrder(20);
        }
    }
    if (auto inputManager = engine->GetInputManager()) {
        const auto& cursorPos = inputManager->GetVirtualCursorPosition();
        transform->SetPosition(Irufemi::Vector3{cursorPos.x, cursorPos.y, 0.0f});
        transform->UpdateMatrixImmediate();
    }
    if (primitiveRenderer_) {
        primitiveRenderer_->SetColor({0.1f, 0.85f, 1.0f, 0.65f});
        primitiveRenderer_->SyncRenderState();
    }
}

void ReticleUIComponent::Update() {
    if (!gameObject_) {
        return;
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    auto transform = GetTransform();
    if (!transform) {
        return;
    }

    auto inputManager = engine->GetInputManager();
    auto cameraManager = engine->GetCameraManager();
    if (!inputManager || !cameraManager || !cameraManager->GetActiveCamera()) {
        return;
    }
    [[maybe_unused]] auto camera = cameraManager->GetActiveCamera();
    float deltaTime = engine->GetGameDeltaTime();
    if (deltaTime <= 0.0f) {
        deltaTime = engine->GetDeltaTime();
    }

    if (!primitiveRenderer_) {
        primitiveRenderer_ = gameObject_->GetComponent<Irufemi::Primitive2DRendererComponent>();
        if (primitiveRenderer_) {
            primitiveRenderer_->SetShape(Irufemi::Primitive2DType::Ring);
            primitiveRenderer_->SetSize(kReticleSize);
            primitiveRenderer_->SetThickness(kReticleThickness);
            primitiveRenderer_->SetLayer(Irufemi::UILayer::GameHUD);
            primitiveRenderer_->SetSortingOrder(kReticleSortingOrder);
        }
    }

    // ターゲットコンポーネントの参照を取得（キャッシュ）
    if (!targetingComp_) {
        if (auto scene = gameObject_->GetScene()) {
            if (auto playerObj = scene->FindGameObject("Player")) {
                targetingComp_ = playerObj->GetComponent<PlayerTargetingComponent>();
            }
        }
    }

    // 1. 敵ホバー状態の判定
    bool isHovering = false;
    if (targetingComp_) {
        isHovering = (targetingComp_->GetHoverTarget() != nullptr);
    }

    // ホバー開始時の瞬間パルス
    if (isHovering && !wasHovering_) {
        pulseTimer_ = kHoverPulseDuration; // パルス発生
    }
    wasHovering_ = isHovering;

    // 2. 仮想カーソル更新（ホバーマグネット摩擦を適用）
    float speedMultiplier = isHovering ? kMagnetFriction_ : 1.0f;
    inputManager->UpdateVirtualCursor(deltaTime, speedMultiplier);

    // 3. レティクル座標の更新（仮想カーソルと同期）
    const auto& cursorPos = inputManager->GetVirtualCursorPosition();
    // 仮想カーソル座標（1280x720 UI論理空間）をそのままTransformに反映
    transform->SetPosition(Irufemi::Vector3{cursorPos.x, cursorPos.y, 0.0f});

    // 4. Game Juice 演出（パルス拡縮と発光カラー）
    float targetScale = 1.0f;
    Irufemi::Vector4 targetColor = kNormalColor; // 通常時: 控えめなネオンシアンリング

    if (isHovering) {
        targetColor = kHoverColor; // ホバー時: ロック警告レッド/オレンジ
        if (pulseTimer_ > 0.0f) {
            pulseTimer_ -= deltaTime;
            targetScale = kHoverPulseScale; // パルス瞬間拡大
        } else {
            targetScale = kHoverScale; // ホバー維持時
        }
    }

    // FCSブートアップ時のスプリング展開処理（減衰振動スケール収縮とネオン閃光エミッシブ整流）
    if (isBootingUp_) {
        bootupTimer_ -= deltaTime;
        if (bootupTimer_ <= 0.0f) {
            bootupTimer_ = 0.0f;
            isBootingUp_ = false;
        }

        float progress = 1.0f - (bootupTimer_ / kBootupDuration_);
        // スプリング減衰収縮: 2.2 -> 0.92 -> 1.0
        float t = progress;
        float springScale =
            1.0f + kBootupSpringAmplitude * std::exp(-kBootupSpringDamping * t) * std::cos(kBootupSpringFrequency * t);
        currentScale_ = springScale;

        // 瞬間的なネオン閃光 (白光 -> シアン)
        float flash = std::exp(-kBootupFlashDecay * t);
        targetColor = Irufemi::Vector4{std::lerp(kNormalColor.x, 1.0f, flash), std::lerp(kNormalColor.y, 1.0f, flash),
                                       kNormalColor.z, std::lerp(kNormalColor.w, 1.0f, flash)};
    } else {
        // スケールのスムーズ補間
        currentScale_ = std::lerp(currentScale_, targetScale, (std::min)(1.0f, deltaTime * kScaleLerpSpeed));
    }

    transform->SetScale({currentScale_, currentScale_, 1.0f});

    if (primitiveRenderer_) {
        primitiveRenderer_->SetColor(targetColor);
    }
}
