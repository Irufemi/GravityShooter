#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include <functional>
#include <vector>

namespace Irufemi {
class AnimatorComponent;
} // namespace Irufemi
class PlayerHealthComponent;

/**
 * @enum PlayerFlightState
 * @brief 自機の飛行・機動ステート（一線級シューターのStateパターン）
 */
enum class PlayerFlightState {
    WarpEntry,    ///< 【ワープ突入射出】特異点から戦場へ超光速で滑り込んでくる進入状態
    Idle,         ///< 静止ホバリング中（微小呼吸振動）
    Cruise,       ///< 通常移動中（標準バンク・ピッチ）
    Boost,        ///< 急加速中（前傾姿勢、アフターバーナー点火）
    Brake,        ///< 急制動中（ノーズアップ、減速）
    GravityShift, ///< 重力位相スライド（能動回避・高初速スライド機動）
    Dying         ///< 撃破・制御不能
};

/**
 * @class RailShooterPlayerComponent
 * @brief レールシューティング用のプレイヤー制御コンポーネント（3軸姿勢制御・Stateパターン対応）
 */
class RailShooterPlayerComponent : public Irufemi::Component {
public:
    using StateChangeCallback = std::function<void(PlayerFlightState newState, PlayerFlightState oldState)>;
    using ThrottleChangeCallback = std::function<void(float throttle01)>;
    using ShiftRejectedCallback = std::function<void()>;
    using ListenerId = uint32_t;

    /// @brief コンストラクタ・デストラクタ
    RailShooterPlayerComponent() = default;
    ~RailShooterPlayerComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にアニメーター・ヘルス参照をキャッシュする
    void Start() override;
    /// @brief 毎フレームの移動入力・慣性・3軸姿勢・グラビティシフトを更新する
    void Update() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "RailShooterPlayerComponent";
    }

    /**
     * @brief 飛行ステート変更リスナーを登録する（Observerパターン）
     */
    [[nodiscard]] ListenerId AddOnStateChangeListener(StateChangeCallback callback) {
        ListenerId id = ++nextListenerId_;
        stateChangeListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief 飛行ステート変更リスナーを解除する
     * @param[in] id AddOnStateChangeListener が返却したListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnStateChangeListener(ListenerId id);

    /**
     * @brief スロットル（速度比率 0.0〜1.0）変更リスナーを登録する（Observerパターン）
     */
    [[nodiscard]] ListenerId AddOnThrottleChangeListener(ThrottleChangeCallback callback) {
        ListenerId id = ++nextListenerId_;
        throttleChangeListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief スロットル変更リスナーを解除する
     * @param[in] id AddOnThrottleChangeListener が返却したListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnThrottleChangeListener(ListenerId id);

    /**
     * @brief クールダウン中のグラビティ・シフト入力拒否リスナーを登録する（Observerパターン）
     */
    [[nodiscard]] ListenerId AddOnShiftRejectedListener(ShiftRejectedCallback callback) {
        ListenerId id = ++nextListenerId_;
        shiftRejectedListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief クールダウン中のグラビティ・シフト入力拒否リスナーを解除する
     * @param[in] id AddOnShiftRejectedListener が返却したListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnShiftRejectedListener(ListenerId id);

    /**
     * @brief 現在の飛行ステートを取得する
     */
    PlayerFlightState GetCurrentFlightState() const {
        return currentState_;
    }

    /**
     * @brief 飛行ステートを強制設定する（被弾・撃破演出連携用）
     */
    void SetState(PlayerFlightState newState);

    /**
     * @brief プレイヤー入力の有効/無効を設定する（ステージ導入演出用）
     * @param[in] enabled 入力を受け付けるかどうか
     */
    void SetInputEnabled(bool enabled) {
        inputEnabled_ = enabled;
    }

    /**
     * @brief プレイヤー入力が有効かどうかを取得する
     * @return 有効なら true
     */
    bool IsInputEnabled() const {
        return inputEnabled_;
    }

    /**
     * @brief 現在グラビティ・シフト（重力位相スライド）中かどうか
     */
    bool IsGravityShifting() const {
        return shiftTimer_ > 0.0f;
    }

    /**
     * @brief グラビティ・シフトの残りクールダウン比率を取得する（0.0 = 使用可能, 1.0 = クールダウン開始直後）
     */
    float GetShiftCooldownRatio() const {
        return (shiftCooldown_ > 0.0f) ? (shiftCooldownTimer_ / shiftCooldown_) : 0.0f;
    }

    /**
     * @brief 直近（または実行中）のグラビティ・シフト方向ベクトル（正規化済み）を取得する
     */
    const Irufemi::Vector3& GetLastShiftDirection() const {
        return shiftDir_;
    }

    /**
     * @brief 外部（チュートリアル等）から指定方向へグラビティ・シフトを即時発動する
     * @param[in] shiftDir 正規化済みのシフト方向ベクトル
     */
    void ExecuteGravityShift(const Irufemi::Vector3& shiftDir) {
        TriggerGravityShift(shiftDir);
    }

private:
    /// @brief 入力量と現在速度から飛行ステート遷移を判定・実行する
    /// @param inputLen 移動入力ベクトルの長さ
    /// @param currentSpeed 現在の移動速度
    void UpdateStateTransitions(float inputLen, float currentSpeed);
    /// @brief 指定方向へグラビティ・シフト（高速スライド回避）を発動する
    /// @param shiftDir 正規化されたシフト方向ベクトル
    void TriggerGravityShift(const Irufemi::Vector3& shiftDir);
    /// @brief グラビティ・シフト中の人型体幹ボーン姿勢をプロシージャル更新する
    /// @param dt デルタタイム（秒）
    void UpdateShiftBodyPose(float dt);
    /// @brief プロシージャル体幹ボーン姿勢のオフセットを解除する
    void ClearShiftBodyPose();

    bool inputEnabled_ = true; ///< プレイヤー操作入力の受付可否（ステージ開始演出時はfalse）
    PlayerFlightState currentState_ = PlayerFlightState::WarpEntry; ///< 初期状態はワープ進入
    /**
     * @struct StateListenerEntry
     * @brief 飛行ステート変更通知のリスナー登録エントリ
     */
    struct StateListenerEntry {
        ListenerId id = 0;
        StateChangeCallback callback;
    };
    /**
     * @struct ThrottleListenerEntry
     * @brief スロットル変化通知のリスナー登録エントリ
     */
    struct ThrottleListenerEntry {
        ListenerId id = 0;
        ThrottleChangeCallback callback;
    };
    /**
     * @struct ShiftRejectedListenerEntry
     * @brief グラビティ・シフト拒否通知のリスナー登録エントリ
     */
    struct ShiftRejectedListenerEntry {
        ListenerId id = 0;
        ShiftRejectedCallback callback;
    };

    ListenerId nextListenerId_ = 0;
    std::vector<StateListenerEntry> stateChangeListeners_;
    std::vector<ThrottleListenerEntry> throttleChangeListeners_;
    std::vector<ShiftRejectedListenerEntry> shiftRejectedListeners_;

    float xySpeed_ = 10.0f;                      ///< 上下左右に避ける（回避運動）スピード
    Irufemi::Vector3 currentOffset_ = {0, 0, 0}; ///< レールの中心からどのくらいずれているか（上下左右のズレ幅）

    // 画面内を動き回れる範囲（限界値）
    Irufemi::Vector3 moveLimitMin_ = {-10.0f, -10.0f, 0.0f}; ///< 移動できる限界の左下座標
    Irufemi::Vector3 moveLimitMax_ = {10.0f, 10.0f, 0.0f};   ///< 移動できる限界の右上座標

    // --- グラビティ操作・慣性・姿勢制御パラメータ ---
    Irufemi::Vector3 currentVelocity_ = {0.0f, 0.0f, 0.0f};
    float acceleration_ = 150.0f; // 急発進の加速度
    float friction_ = 10.0f;      // 急制動の摩擦係数
    float maxSpeed_ = 15.0f;      // 最高速度

    // --- 3軸姿勢制御パラメータ（Pitch / Yaw / Roll） ---
    float rollAngle_ = 0.0f;    ///< 現在のロール角（Z軸: 左右の傾き）
    float maxRollAngle_ = 0.8f; ///< 最大ロール角度（約45度）

    float pitchAngle_ = 0.0f;      ///< 現在のピッチ角（X軸: 上下の傾き）
    float maxPitchAngle_ = 0.40f;  ///< 最大ピッチ角度（約23度: 上昇時にノーズアップ）
    float baseFlightPitch_ = 0.0f; ///< 巡航飛行時の基本前傾角（モデル側オフセット優先のため0基準）

    float yawAngle_ = 0.0f;     ///< 現在のヨー角（Y軸: 旋回方向への首振り）
    float maxYawAngle_ = 0.20f; ///< 最大ヨー角度（約11度: 旋回スリップ）

    float hoverTimer_ = 0.0f;      ///< 浮遊アニメーション用の経過時間
    float hoverAmplitude_ = 0.25f; ///< 浮遊の揺れ幅
    float hoverFrequency_ = 2.0f;  ///< 浮遊の揺れ速度

    // --- グラビティ・シフト（GRAVITY DAZE風 重力位相スライド）パラメータ ---
    float shiftDuration_ = 0.16f;                       ///< 重力スライド加速・滑走持続時間（秒）
    float slideBrakeDuration_ = 0.22f;                  ///< スライド終了後の低摩擦ドリフト制動余韻時間（秒）
    float slideBrakeFriction_ = 5.2f;                   ///< 制動余韻中の低摩擦係数（通常の急制動より滑らかに減速）
    float shiftCooldown_ = 0.65f;                       ///< シフト再使用クールダウン（秒）
    float shiftInvincibilityDuration_ = 0.22f;          ///< シフト時の回避無敵時間（秒）
    float shiftSpeedMultiplier_ = 2.2f;                 ///< 最高速度に対するシフト初速倍率
    float shiftMaxRollBonus_ = 0.15f;                   ///< シフト中の最大バンク強調角（ラジアン）
    float shiftTimer_ = 0.0f;                           ///< 現在のスライド滑走残り時間
    float slideBrakeTimer_ = 0.0f;                      ///< 現在の制動余韻残り時間
    float shiftCooldownTimer_ = 0.0f;                   ///< 現在のクールダウン残り時間
    Irufemi::Vector3 shiftDir_ = {1.0f, 0.0f, 0.0f};    ///< 実行中のシフト方向（正規化済み）
    Irufemi::Vector3 lastMoveDir_ = {1.0f, 0.0f, 0.0f}; ///< 無入力シフト用の直前移動方向

    // --- 人型プロシージャル体幹ボーン制御（スライド前傾→ブレーキ起こし） ---
    Irufemi::AnimatorComponent* animatorComp_ = nullptr;
    PlayerHealthComponent* healthComp_ = nullptr;
    Irufemi::Vector3 currentSpine1Euler_ = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 currentSpine2Euler_ = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 currentNeckEuler_ = {0.0f, 0.0f, 0.0f};
    bool hasActiveShiftBodyPose_ = false;
};
