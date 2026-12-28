#pragma once
#include "Framework/Component/Component.h"
#include <memory>
#include <string>

class PlayerTargetingComponent;
namespace Irufemi {
class Primitive2DRendererComponent;
}

/**
 * @class ReticleUIComponent
 * @brief ゲームシーンにおける照準（レティクル）の統合制御および手応え（Juice）演出コンポーネント
 */
class ReticleUIComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    ReticleUIComponent() = default;
    ~ReticleUIComponent() override = default;

    /// @brief レティクル描画コンポーネント参照を初期化する
    void Initialize() override;
    /// @brief 照準位置追従・敵ホバー時の吸着・パルス演出・ブート演出を更新する
    void Update() override;
    /// @brief 描画前にレティクルのスケールおよび色状態を同期する
    void SyncRenderState() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;

    /**
     * @brief FCSブート時のスプリング展開アニメーションを発火する
     */
    void TriggerBootupAnimation();

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "ReticleUIComponent";
    }

private:
    std::weak_ptr<Irufemi::GameObject> targetingObj_;
    std::weak_ptr<Irufemi::Primitive2DRendererComponent> primitiveRenderer_;

    float currentScale_ = 1.0f;
    float pulseTimer_ = 0.0f;
    bool wasHovering_ = false;

    // FCSブートアップ展開アニメーション
    bool isBootingUp_ = false;
    float bootupTimer_ = 0.0f;
    static constexpr float kBootupDuration = 0.35f;

    static constexpr float kMagnetFriction = 0.5f; //!< 敵ホバー時のエイム吸着摩擦
};
