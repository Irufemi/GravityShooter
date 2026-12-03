#pragma once
#include "Framework/Component/Component.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include <memory>
#include <string>

namespace Irufemi {
class BaseScene;
class GameObject;
class SpriteRendererComponent;
} // namespace Irufemi

/**
 * @class SpotlightFocusUIComponent
 * @brief 2D Rounded Box SDF シェーダー（SpotlightMask.PS.hlsl）を用いて、
 *        周囲をソフト暗転しつつ注目箇所を真円・角丸四角でくり抜き＋発光リング枠を描画するUIコンポーネント
 * @details UILayer::SystemOverlay（TopMostPass）の sortingOrder = 0 で1ドローコール描画し、
 *          3D空間および GameHUD を一括でフォーカス制御します。
 */
class SpotlightFocusUIComponent : public Irufemi::Component {
public:
    /// @brief HLSL register(b6) と完全一致する256バイト整列定数バッファ構造体
    struct alignas(256) SpotlightParamsCB {
        Irufemi::Vector4 overlayColor{0.02f, 0.04f, 0.08f, 0.60f};
        Irufemi::Vector4 ringColor{0.20f, 0.90f, 1.00f, 1.00f};
        Irufemi::Vector2 centerPx{640.0f, 360.0f};
        Irufemi::Vector2 halfSizePx{100.0f, 100.0f};
        Irufemi::Vector2 resolution{1280.0f, 720.0f};
        float cornerRadiusPx = 100.0f;
        float featherPx = 12.0f;
        float ringThicknessPx = 3.0f;
        float ringGlowPx = 14.0f;
        float intensity = 0.0f;
        float time = 0.0f;
    };

    static_assert(sizeof(SpotlightParamsCB) % 256 == 0,
                  "SpotlightParamsCB must be 256-byte aligned for D3D12 Constant Buffer.");

    SpotlightFocusUIComponent() = default;
    ~SpotlightFocusUIComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;

    /**
     * @brief ポーズ中（TimeScale == 0.0f）もスポットライト演出を実時間で更新する
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    std::string GetComponentName() const override {
        return "SpotlightFocusUIComponent";
    }

    /// @brief シーン上に存在する SpotlightFocusUIComponent を取得（未存在時は自動生成）
    static SpotlightFocusUIComponent* GetOrCreate(Irufemi::BaseScene* scene);

    /**
     * @brief UI論理座標の指定位置を真円でフォーカスする
     * @param centerPx 中心座標（UI論理空間）
     * @param radiusPx 穴半径（px）
     * @param fadeInSec フェードイン秒数
     */
    void FocusCircleScreen(const Irufemi::Vector2& centerPx, float radiusPx, float fadeInSec = 0.22f);

    /**
     * @brief UI論理座標の指定領域を角丸四角でフォーカスする（HUD枠ハイライト用）
     * @param centerPx 中心座標（UI論理空間）
     * @param halfSizePx 半幅・半高（px）
     * @param cornerRadiusPx 角丸半径（px）
     * @param fadeInSec フェードイン秒数
     */
    void FocusRoundedRectScreen(const Irufemi::Vector2& centerPx, const Irufemi::Vector2& halfSizePx,
                                float cornerRadiusPx = 12.0f, float fadeInSec = 0.20f);

    /**
     * @brief 3Dワールド座標をスクリーン投影して真円フォーカスする
     * @param worldPos 注目対象のワールド座標
     * @param radiusPx 穴半径（px）
     * @param fadeInSec フェードイン秒数
     */
    void FocusWorldPosition(const Irufemi::Vector3& worldPos, float radiusPx, float fadeInSec = 0.22f);

    /**
     * @brief ワールド座標フォーカス中の追従位置を更新する（スナップアニメを再起動しない）
     */
    void UpdateWorldPosition(const Irufemi::Vector3& worldPos);

    /**
     * @brief 指定した3D GameObject を毎フレーム自動追従して真円フォーカスする
     * @param targetObj 追従対象オブジェクト
     * @param radiusPx 穴半径（px）
     * @param fadeInSec フェードイン秒数
     */
    void FocusWorldObject(const std::shared_ptr<Irufemi::GameObject>& targetObj, float radiusPx,
                          float fadeInSec = 0.22f);

    /**
     * @brief フォーカス演出をフェードアウト解除する
     * @param fadeOutSec フェードアウト秒数
     */
    void ClearFocus(float fadeOutSec = 0.25f);

    /**
     * @brief 周囲暗転カラー・不透明度を設定する
     */
    void SetOverlayColor(const Irufemi::Vector4& color) {
        params_.overlayColor = color;
    }

    /**
     * @brief 発光リング枠カラーを設定する
     */
    void SetRingColor(const Irufemi::Vector4& color) {
        params_.ringColor = color;
    }

    /**
     * @brief 現在フォーカス演出が表示中かどうか
     */
    bool IsFocusing() const {
        return isFocusActive_ || currentIntensity_ > 0.001f;
    }

private:
    enum class TrackingMode {
        None,
        ScreenSpace,
        WorldPosition,
        WorldObject
    };

    void EnsureResources();
    bool ProjectWorldToUI(const Irufemi::Vector3& worldPos, Irufemi::Vector2& outUiPos) const;

    std::shared_ptr<Irufemi::GameObject> overlayObj_;
    Irufemi::SpriteRendererComponent* overlaySprite_ = nullptr;
    Irufemi::ConstantBuffer<SpotlightParamsCB> constantBuffer_;
    SpotlightParamsCB params_{};

    TrackingMode trackingMode_ = TrackingMode::None;
    Irufemi::Vector3 trackedWorldPos_{0.0f, 0.0f, 0.0f};
    std::weak_ptr<Irufemi::GameObject> trackedWorldObj_;

    Irufemi::Vector2 targetHalfSizePx_{100.0f, 100.0f};
    float targetCornerRadiusPx_ = 100.0f;

    bool isFocusActive_ = false;
    float currentIntensity_ = 0.0f;
    float fadeSpeed_ = 4.5f;

    float snapTimer_ = 1.0f;
    static constexpr float kSnapDuration_ = 0.28f;
    static constexpr float kSnapStartMultiplier_ = 2.2f;

    float elapsedTime_ = 0.0f;
    bool isResourcesCreated_ = false;
};
