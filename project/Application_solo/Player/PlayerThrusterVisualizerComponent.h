#pragma once
#include "Framework/Component/Component.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include <memory>

namespace Irufemi {
class CameraComponent;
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
    /// @brief コンストラクタ・デストラクタ
    PlayerThrusterVisualizerComponent() = default;
    ~PlayerThrusterVisualizerComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にスラスター参照とイベントリスナーを登録する
    void Start() override;
    /// @brief 毎フレームのスラスター伸長・重力オーラ・カメラ演出を更新する
    void Update() override;
    /// @brief 破棄時にリスナー解除とカメラ・ポストプロセス演出を復元する
    void OnDestroy() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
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

    /// @brief スロットル・ブースト・グラビティシフト連動の全身重力リム発光（EffectMask）を更新する
    void UpdateGravityAuraGlow(float dt);

    /// @brief ブースト・グラビティシフト連動の控えめなカメラFOVを更新する
    void UpdateFlightCameraFeedback(float dt);

    /// @brief 本コンポーネントが適用したFOVおよび3D局所歪曲を安全に復元・停止する
    void CleanupFlightCameraFeedback();

    /// @brief 発動地点へ楕円スリット局所重力歪曲ボリュームを発生させる
    void TriggerShiftRiftDistortion();

    /// @brief 楕円スリット局所重力歪曲ボリュームの毎フレーム更新（スクリーン投影＋レール追従＋ポストプロセス提出）
    void UpdateShiftRiftDistortion(float dt);

    /// @brief シーン内のメインカメラコンポーネントを取得する
    Irufemi::CameraComponent* ResolveMainCameraComponent();

    /// @brief 自機のヘルスコンポーネントを安全に取得する（ダングリング防止のため生ポインタをキャッシュしない）
    PlayerHealthComponent* ResolveHealthComponent() const;

private:
    std::weak_ptr<Irufemi::GameObject> thrusterObj_; ///< アタッチされたスラスター/重力オーラGameObject
    bool isDynamicallySpawnedThruster_ =
        false; ///< Start()でフォールバック動的生成したか（シーン事前アタッチ時はfalse）

    Irufemi::Vector3 nozzleOffset_ = {0.0f, 0.0f, 0.0f}; ///< 機体中心/重力残滓トレイル相対座標
    float minScaleZ_ = 0.8f;                             ///< アイドル時のスケール
    float maxScaleZ_ = 1.8f;                             ///< 全力ブースト時のスケール
    float currentScaleZ_ = 1.0f;                         ///< 現在のZスケール
    float targetScaleZ_ = 1.0f;                          ///< 目標のZスケール
    bool isThrusterActive_ = false;                      ///< オーラ/スラスターの有効・無効状態（初期状態は待機）

    uint32_t throttleListenerId_ = 0;                        ///< スロットル変更リスナーID
    uint32_t stateListenerId_ = 0;                           ///< ステート変更リスナーID
    Irufemi::EffectMaskComponent* effectMaskComp_ = nullptr; ///< 全身重力リム発光連動用

    // --- 重力オーラ輝度連動パラメータ ---
    float currentThrottle_ = 0.0f;
    float currentAuraGlowFactor_ = 0.0f;
    bool isBoosting_ = false;
    bool isGravityShifting_ = false;
    bool isWarpEntry_ = true;
    Irufemi::Vector4 baseRimColor_{0.15f, 0.90f, 1.0f, 1.0f};
    bool hasCachedBaseRimColor_ = false;

    // --- 速度感・重力シフト連動（控えめFOV ＆ 案①: 進行方向楕円スリット3D局所重力歪曲） ---
    std::weak_ptr<Irufemi::GameObject> mainCameraObj_;
    float baseCameraFovRad_ = 0.0f;
    bool hasCachedBaseFov_ = false;
    float currentFovOffsetRad_ = 0.0f;

    /// @brief グラビティ・シフト回避用カスタムポストプロセスシェーダー (GravityShiftRift.PS.hlsl) 用 CBV 構造体
    struct ShiftRiftCBData {
        Irufemi::Vector4 centerProgressSeed = {0.5f, 0.5f, 0.0f, 0.0f}; //!< xy: centerUV, z: progress, w: seed
        Irufemi::Vector4 params = {0.0f, 0.0f, 0.0f,
                                   0.0f}; //!< x: intensity, y: maxRadiusUV, z: angleRad, w: chromaticRatio
    };
    static_assert(sizeof(ShiftRiftCBData) % 16 == 0, "ShiftRiftCBData must be 16-byte aligned for HLSL CBV.");

    Irufemi::ConstantBuffer<ShiftRiftCBData> shiftRiftCB_;
    bool isShiftRiftActive_ = false;
    float shiftRiftElapsed_ = 0.0f;
    float shiftRiftDuration_ = 0.28f;
    float shiftRiftWorldRadius_ = 2.1f;
    float shiftRiftIntensity_ = 0.095f;
    float shiftRiftChromatic_ = 0.025f;
    float shiftRiftRollAngle_ = 0.0f;
    float shiftRiftSeed_ = 1.0f;
    Irufemi::Vector3 shiftRiftWorldPos_ = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 lastParentWorldPos_ = {0.0f, 0.0f, 0.0f};
    bool hasLastParentWorldPos_ = false;

    // --- 回避時・画面縁シアン重力ビネット（画面中央の視認性を保ちつつ外周へ重力圧を演出） ---
    float shiftVignetteTimer_ = 0.0f;
    float shiftVignetteDuration_ = 0.30f;
    bool hasCachedBaseVignette_ = false;
    bool didEnableVignetteMode_ = false;
    Irufemi::Vector4 baseVignetteColor_ = {0.0f, 0.0f, 0.0f, 1.0f};
    float baseVignetteRadius_ = 0.8f;
    float baseVignetteSoftness_ = 0.5f;
};
