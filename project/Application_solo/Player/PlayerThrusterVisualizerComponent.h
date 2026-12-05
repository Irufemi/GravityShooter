#pragma once
#include "Framework/Component/Component.h"
#include <memory>

namespace Irufemi {
class EffectMaskComponent;
class GameObject;
} // namespace Irufemi
class PlayerHealthComponent;
enum class PlayerFlightState;

/**
 * @class PlayerThrusterVisualizerComponent
 * @brief 自機の推進スラスター演出を制御するコンポーネント（Observerパターンによるスロットル・ステート連動）
 */
class PlayerThrusterVisualizerComponent : public Irufemi::Component {
public:
    PlayerThrusterVisualizerComponent() = default;
    ~PlayerThrusterVisualizerComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;
    void OnDestroy() override;
    void OnRegisterProperties() override;

    std::string GetComponentName() const override {
        return "PlayerThrusterVisualizerComponent";
    }

    /**
     * @brief スラスターエフェクトの表示/非表示（アクティブ状態）を明示的に切り替える
     * @param active trueなら点火・表示、falseなら消火・非表示
     */
    void SetThrusterActive(bool active);
    bool IsThrusterActive() const {
        return isThrusterActive_;
    }

    /**
     * @brief スラスターの目標伸長スケールを設定する（演出・ブースト用）
     * @param targetScaleZ 目標のZスケール
     */
    void SetTargetScaleZ(float targetScaleZ) {
        targetScaleZ_ = targetScaleZ;
    }

    /**
     * @brief スラスターの現在スケールを即座に上書き設定する
     * @param scaleZ 設定するZスケール
     */
    void SetCurrentScaleZ(float scaleZ) {
        currentScaleZ_ = scaleZ;
        targetScaleZ_ = scaleZ;
    }

private:
    /// @brief スロットル変更時のコールバック関数
    /// @param throttle スロットル開度 (0.0 ~ 1.0)
    void OnThrottleChanged(float throttle);

    /// @brief 飛行ステート変更時のコールバック関数
    /// @param newState 遷移後のステート
    /// @param oldState 遷移前のステート
    void OnStateChanged(PlayerFlightState newState, PlayerFlightState oldState);

    /// @brief スロットル・ブースト連動の全身重力リム発光（EffectMask）を更新する
    void UpdateGravityAuraGlow(float dt);

private:
    std::weak_ptr<Irufemi::GameObject> thrusterObj_; ///< アタッチされたスラスター/重力オーラGameObject
    bool isDynamicallySpawnedThruster_ = false;      ///< Start()でフォールバック動的生成したか（シーン事前アタッチ時はfalse）

    Irufemi::Vector3 nozzleOffset_ = {0.0f, 0.0f, 0.0f}; ///< 機体中心/重力残滓トレイル相対座標
    float minScaleZ_ = 0.8f;                               ///< アイドル時のスケール
    float maxScaleZ_ = 1.8f;                               ///< 全力ブースト時のスケール
    float currentScaleZ_ = 1.0f;                           ///< 現在のZスケール
    float targetScaleZ_ = 1.0f;                            ///< 目標のZスケール
    bool isThrusterActive_ = false;                        ///< オーラ/スラスターの有効・無効状態（初期状態は待機）

    uint32_t throttleListenerId_ = 0;                       ///< スロットル変更リスナーID
    uint32_t stateListenerId_ = 0;                          ///< ステート変更リスナーID
    PlayerHealthComponent* healthComp_ = nullptr;           ///< 自機ヘルスコンポーネント（生存・無敵監視用）
    Irufemi::EffectMaskComponent* effectMaskComp_ = nullptr; ///< 全身重力リム発光連動用

    // --- 重力オーラ輝度連動パラメータ ---
    float currentThrottle_ = 0.0f;
    float currentAuraGlowFactor_ = 0.0f;
    bool isBoosting_ = false;
    Irufemi::Vector4 baseRimColor_{0.15f, 0.90f, 1.0f, 1.0f};
    bool hasCachedBaseRimColor_ = false;
};
