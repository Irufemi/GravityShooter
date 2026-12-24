#include "UI/LockonMarkerUIComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Pipeline/PSOManager.h"
#include "Core/Utility/Ease.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Math/MathFunction.h"
#include "Framework/UI/DebugUI.h"
#include "Core/Utility/ErrorUtility.h"
#define NOMINMAX
#include <windows.h>
#include <string>
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace {
// スケール・距離・サイズ定数
constexpr float kLockonInitialScale = 3.0f;
constexpr float kDistanceReference = 50.0f;
constexpr float kMinDistanceScale = 0.3f;
constexpr float kMaxDistanceScale = 1.2f;
constexpr float kBaseMarkerSize = 64.0f;
constexpr float kHoverSizeScale = 1.15f;

// アニメーション・回転定数
constexpr float kLockonAnimationSpeed = 5.0f;
constexpr float kStackRotationSpeed = 2.0f;
constexpr float kBaseRotationSpeed = 1.5f;

// カラー・スタック演出定数
const Irufemi::Vector4 kHoverColor = {0.35f, 0.90f, 1.0f, 0.55f};
const Irufemi::Vector4 kPrimaryLockColor = {1.0f, 0.95f, 0.25f, 1.0f};
constexpr float kStackColorGreenMax = 0.85f;
constexpr float kStackColorGreenStep = 0.25f;
constexpr float kStackColorGreenMin = 0.12f;
constexpr float kStackColorBlue = 0.15f;
constexpr float kStackScaleMin = 0.45f;
constexpr float kStackScaleStep = 0.15f;
} // namespace

void LockonMarkerUIComponent::Initialize() {
    auto engine = GetEngine();
    if (!engine) {
        return; // シーンへのエンジンバインド完了まで初期化を遅延
    }

    if (!markerBatch_) {
        // 1. SpriteBatch の生成（依存サブシステムを注入してから初期化）
        markerBatch_ = std::make_unique<Irufemi::SpriteBatch>();
        auto* dx = engine->GetDirectXCommon();
        markerBatch_->SetDirectXCommon(dx);
        markerBatch_->SetSrvAllocator(dx ? dx->GetSrvPool() : nullptr);
        markerBatch_->SetTextureManager(engine->GetTextureManager());
        markerBatch_->SetDrawManager(engine->GetDrawManager());
        markerBatch_->SetCameraManager(engine->GetCameraManager());
        markerBatch_->Initialize("resources/reticle.jpg");

        // 2. カスタムシェーダー（輝度アルファ抜き）の適用 (名前指定によるホットリロード安全化)
        markerBatch_->SetCustomPSO("LuminanceAlpha2D", Irufemi::BlendMode::kBlendModeNormal,
                                   Irufemi::PSOManager::DepthWrite::Off, Irufemi::PSOManager::CullMode::None);
    }
}

void LockonMarkerUIComponent::SyncTargets(const std::vector<std::shared_ptr<Irufemi::GameObject>>& confirmedTargets,
                                          const std::shared_ptr<Irufemi::GameObject>& hoverTarget) {
    nextMarkersCache_.clear();
    targetCountsCache_.clear();
    hoverTarget_ = hoverTarget;

    for (const auto& target : confirmedTargets) {
        if (!target) {
            continue;
        }

        int32_t occurrenceIndex = targetCountsCache_[target->GetInstanceID()]++;

        bool found = false;
        int32_t activeOccurrence = 0;
        for (const auto& active : activeMarkers_) {
            if (active.target.lock() == target) {
                if (activeOccurrence == occurrenceIndex) {
                    nextMarkersCache_.push_back(active);
                    found = true;
                    break;
                }
                activeOccurrence++;
            }
        }

        if (!found) {
            // 新規ロックオン対象
            LockonMarkerState newState;
            newState.target = target;
            newState.currentScale = kLockonInitialScale; // 初期スケール（大きめに出現）
            newState.animationT = 0.0f;
            nextMarkersCache_.push_back(newState);
        }
    }

    activeMarkers_ = nextMarkersCache_;
}

void LockonMarkerUIComponent::Update() {
    if (!markerBatch_) {
        Initialize();
        if (!markerBatch_) {
            return;
        }
    }

    // バッチへの登録をリセット
    markerBatch_->ClearInstances();

    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    float deltaTime = engine->GetDeltaTime();

    auto cameraManager = engine->GetCameraManager();
    IRUFEMI_ASSERT_MSG(cameraManager != nullptr, "cameraManager is null");
    auto camera = cameraManager->GetActiveCamera();
    IRUFEMI_ASSERT_MSG(camera != nullptr, "camera is null");

    drawCountsCache_.clear();

    Irufemi::Matrix4x4 viewProj = camera->GetViewProjectionMatrix3D();
    Irufemi::Vector3 cameraPos = camera->GetTranslate();

    // 1. ホバー中ターゲット（未確定）：半透明シアン静止枠で「ロック前」を明確に区別
    if (auto hover = hoverTarget_.lock()) {
        if (hover->GetIsActive() && !hover->IsDestroyed()) {
            if (auto transform = hover->GetComponent<Irufemi::TransformComponent>()) {
                Irufemi::Vector3 worldPos = transform->GetWorldPosition();
                Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);
                if (clipPos.z > 0.0f && clipPos.z < 1.0f) {
                    float screenX = (clipPos.x + 1.0f) * 0.5f * camera->GetViewportWidth();
                    float screenY = (1.0f - clipPos.y) * 0.5f * camera->GetViewportHeight();
                    Irufemi::Vector2 uiPos = camera->ScreenToUIPosition({screenX, screenY});

                    float dist3D = Irufemi::Math::Length(Irufemi::Math::Subtract(worldPos, cameraPos));
                    float distanceScale =
                        std::clamp(kDistanceReference / (std::max)(dist3D, 1.0f), kMinDistanceScale, kMaxDistanceScale);
                    float size = kBaseMarkerSize * distanceScale * kHoverSizeScale;
                    markerBatch_->AddInstance(uiPos, Irufemi::Vector2{size, size}, 0.0f, kHoverColor);
                }
            }
        }
    }

    // 2. 確定ロックオン対象：3.0x -> 1.0x 縮小スナップ＋高輝度イエロー〜クリムゾン回転枠
    for (auto& marker : activeMarkers_) {
        auto target = marker.target.lock();
        if (!target) {
            continue;
        }

        auto transform = target->GetComponent<Irufemi::TransformComponent>();
        if (!transform) {
            continue;
        }

        // 3D座標から2Dスクリーン座標への手動変換（Zは0.0～1.0の深度）
        Irufemi::Vector3 worldPos = transform->GetWorldPosition();
        Irufemi::Vector3 clipPos = Irufemi::Math::Transform(worldPos, viewProj);

        Irufemi::Vector3 screenPos;
        screenPos.z = clipPos.z;
        screenPos.x = (clipPos.x + 1.0f) * 0.5f * camera->GetViewportWidth();
        screenPos.y = (1.0f - clipPos.y) * 0.5f * camera->GetViewportHeight();

        Irufemi::Vector2 uiPos = camera->ScreenToUIPosition({screenPos.x, screenPos.y});
        screenPos.x = uiPos.x;
        screenPos.y = uiPos.y;

        // 画面奥に行っている場合はスキップ（Z > 1.0 または Z < 0.0）
        if (screenPos.z >= 1.0f || screenPos.z <= 0.0f) {
            continue;
        }

        // 距離に応じた基本スケールの計算（遠近法: 基準距離50.0fとして反比例）
        float dist3D = Irufemi::Math::Length(Irufemi::Math::Subtract(worldPos, cameraPos));
        float distanceScale =
            std::clamp(kDistanceReference / (std::max)(dist3D, 1.0f), kMinDistanceScale, kMaxDistanceScale);
        marker.targetScale = distanceScale;

        // アニメーション（イージング）の進行
        if (marker.animationT < 1.0f) {
            marker.animationT += deltaTime * kLockonAnimationSpeed; // アニメーション速度 (約0.2秒で完了)
            if (marker.animationT > 1.0f) {
                marker.animationT = 1.0f;
            }
        }

        // EaseOutCubic を使ってシュッと縮小するアニメーション
        float easedT = Irufemi::EaseOutCubic(marker.animationT);
        marker.currentScale = std::lerp(kLockonInitialScale, marker.targetScale, easedT);

        int32_t idx = drawCountsCache_[target->GetInstanceID()]++;
        float finalScale = marker.currentScale;
        Irufemi::Vector2 finalPos = {screenPos.x, screenPos.y};

        // 回転と色の設定
        float maxLocks = (std::max)(1.0f, static_cast<float>(maxLockonCount_));
        float angleStep = (2.0f * Irufemi::Math::PI) / maxLocks;
        float rotation = 0.0f;

        // 1ロック目は高輝度レモンイエロー、重複スタックするごとにオレンジ→クリムゾンへ変化
        Irufemi::Vector4 color = kPrimaryLockColor;
        if (idx > 0) {
            float green = std::clamp(kStackColorGreenMax - (idx * kStackColorGreenStep), kStackColorGreenMin,
                                     kStackColorGreenMax);
            color = {1.0f, green, kStackColorBlue, 1.0f};

            // 同心円（スタック）方式：重なるごとに少しずつ小さくする
            finalScale *= (std::max)(kStackScaleMin, 1.0f - idx * kStackScaleStep);

            // 上限数で分割した角度ずつずらして回転させる
            float rotationSpeed = (idx % 2 == 0) ? kStackRotationSpeed : -kStackRotationSpeed;
            rotation = idx * angleStep + (engine->GetGameTime() * rotationSpeed);
        } else {
            // ベースの確定マーカーも回転
            rotation = engine->GetGameTime() * kBaseRotationSpeed;
        }

        // バッチにインスタンスを追加
        float size = kBaseMarkerSize * finalScale;
        markerBatch_->AddInstance(finalPos, Irufemi::Vector2{size, size}, rotation, color);
    }

    // インスタンスバッファを構築（これを呼ばないとGPUにデータが送られない）
    markerBatch_->Update();

    // 描画キューにバッチを登録する（これを呼ばないと描画されない）
    markerBatch_->Draw();
}
