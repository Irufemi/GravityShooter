#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include <vector>
#include <memory>
#include <functional>

namespace Irufemi {
class GameObject;
class AnimatorComponent;
} // namespace Irufemi
class PlayerTargetingComponent;
class PlayerHealthComponent;
class RailShooterPlayerComponent;
class IPlayerCommand;

/**
 * @class GravityPlayerComponent
 * @brief ガレキを引き寄せて投げる「重力スロー」アクションを制御するコンポーネント
 */
class GravityPlayerComponent : public Irufemi::Component {
public:
    GravityPlayerComponent() = default;
    ~GravityPlayerComponent() override = default;

    /**
     * @brief 初期化処理
     */
    void Initialize() override;

    /**
     * @brief 開始処理。ターゲティングやマネージャー等の参照を取得します。
     */
    void Start() override;

    /**
     * @brief 毎フレーム更新処理。入力受付やガレキの投擲・回転軌道を更新します。
     */
    void Update() override;

    /**
     * @brief プロパティ登録処理
     */
    void OnRegisterProperties() override;

    /**
     * @brief コンポーネント名を取得する
     * @return コンポーネント名文字列
     */
    std::string GetComponentName() const override {
        return "GravityPlayerComponent";
    }

    /**
     * @brief JSONファイルからプレイヤーステータス（保持数、引き寄せ半径等）を読み込む
     */
    void LoadStatusFromJson();

    /**
     * @brief ステータスJSONのパスを取得する
     * @return ファイルパス文字列
     */
    std::string GetStatusDataPath() const {
        return statusDataPath_;
    }

    /**
     * @brief ステータスJSONのパスを設定する
     * @param path 設定するファイルパス
     */
    void SetStatusDataPath(const std::string& path) {
        statusDataPath_ = path;
    }

    /**
     * @brief 自機撃破時、オービット中の全ガレキを中心特異点へ高速吸引・消滅させる
     */
    void AbsorbOrbitingDebrisToSingularity();

    /**
     * @brief プレイヤーコマンドを実行する（Command Pattern）
     * @param[in] command 実行するコマンドオブジェクト
     */
    void ExecuteCommand(IPlayerCommand& command);

    /**
     * @brief ガレキ引き寄せアクションを実行する
     */
    void ExecutePullAction();

    /**
     * @brief ガレキ投擲アクションを実行する
     */
    void ExecuteThrowAction();

    /**
     * @brief ターゲットマーキングアクションを実行する
     */
    void ExecuteMarkAction();

    /**
     * @brief 現在プレイヤー周囲を回転・保持しているガレキ数を取得する
     */
    int32_t GetOrbitingDebrisCount() const {
        return static_cast<int32_t>(orbitingDebris_.size());
    }

    /**
     * @brief ガレキの最大保持数を取得する
     */
    int32_t GetMaxOrbitCount() const {
        return maxOrbitCount_;
    }

    /**
     * @brief 引き寄せ入力の有効/無効を設定する（チュートリアル段階制御用）
     */
    void SetPullEnabled(bool enabled) {
        isPullEnabled_ = enabled;
    }

    /**
     * @brief ロックオンマーキング入力の有効/無効を設定する（チュートリアル段階制御用）
     */
    void SetMarkEnabled(bool enabled) {
        isMarkEnabled_ = enabled;
    }

    /**
     * @brief 投擲入力の有効/無効を設定する（チュートリアル段階制御用）
     */
    void SetThrowEnabled(bool enabled) {
        isThrowEnabled_ = enabled;
    }

    /**
     * @brief 引き寄せ成功時のコールバックを設定する
     * @param callback (現在の保持ガレキ数, シールド強奪かどうか)
     */
    void SetOnPullSucceededCallback(std::function<void(int32_t, bool)> callback) {
        onPullSucceededCallback_ = std::move(callback);
    }

    /**
     * @brief 投擲シーケンス開始時のコールバックを設定する
     * @param callback (確定ロック数, 今回の射出予定数)
     */
    void SetOnThrowStartedCallback(std::function<void(int32_t, int32_t)> callback) {
        onThrowStartedCallback_ = std::move(callback);
    }

private:
    /**
     * @brief ガレキの引き寄せ入力（Eキー / LT・LB等）の処理
     */
    void HandlePullInput();

    /**
     * @brief ターゲットマーキング入力の処理
     */
    void HandleMarkInput();

    /**
     * @brief ガレキ投擲入力（左クリック等）の処理
     */
    void HandleThrowInput();

    /**
     * @brief ガレキ連続投擲シーケンスの更新
     */
    void UpdateThrowing();

    /**
     * @brief 自機（または右手ソケット）の現在ワールド座標から正規化スクリーンUV (0.0〜1.0) を算出する
     * @return スクリーンUV座標（投影不能時は {0.5f, 0.55f}）
     */
    [[nodiscard]] Irufemi::Vector2 CalculatePlayerScreenUV() const;

    /**
     * @brief 右手ボーンソケット（mixamorig:RightHand）へ重力パルスVFXを再生する
     */
    void PlayRightHandGravityPulse() const;

    /**
     * @brief 投擲射出時の軽快なリコイルカメラシェイクを発火する
     */
    void TriggerThrowRecoilShake();

private:
    std::vector<std::shared_ptr<Irufemi::GameObject>>
        orbitingDebris_;        ///< 現在プレイヤーの周囲を回転しているガレキのリスト
    int32_t maxOrbitCount_ = 5; ///< 最大保持数
    float pullRadius_ = 100.0f; ///< 引き寄せ検知半径

    PlayerTargetingComponent* targetingComp_ = nullptr;   ///< 敵ターゲティングコンポーネントの参照
    std::weak_ptr<Irufemi::GameObject> debrisManagerObj_; ///< ガレキマネージャーオブジェクトの弱参照

    // Orbit parameters for pulled debris
    float orbitRadiusMin_ = 2.0f;       ///< ガレキ回転半径（最小）
    float orbitRadiusMax_ = 4.0f;       ///< ガレキ回転半径（最大）
    float orbitAngleRandomMax_ = 6.28f; ///< 回転初期角度のランダム範囲

    bool isThrowing_ = false;      ///< 投擲中フラグ
    bool isFirstThrowShot_ = true; ///< 今回の投擲シーケンスの1発目フラグ（連射モーション再同期用）
    float throwTimer_ = 0.0f;      ///< 投擲インターバルタイマー
    float hoverFrequency_ = 2.0f;  ///< 浮遊の揺れ速度

    float throwInterval_ = 0.15f;     ///< 投擲インターバル（秒）
    int32_t throwRemainingCount_ = 0; ///< 今回の射撃ループで撃つ残弾数

    /// ノーロック射撃時に、レイキャストが何にも当たらなかった場合の最大飛距離
    float noLockThrowDistance_ = 1000.0f;

    std::string statusDataPath_ = "resources/GameData/PlayerStatus.json"; ///< ステータス設定ファイルパス

    PlayerHealthComponent* healthComp_ = nullptr;          ///< プレイヤー体力コンポーネントの参照
    RailShooterPlayerComponent* railPlayerComp_ = nullptr; ///< 入力有効状態の参照用コンポーネント
    Irufemi::AnimatorComponent* animatorComp_ = nullptr;   ///< アニメーション制御コンポーネント（人型自機用）
    std::weak_ptr<Irufemi::GameObject> mainCameraObj_;     ///< リコイルシェイク用のメインカメラ弱参照
    bool isHumanoidInitialized_ = false;                   ///< 人型レイヤードアニメーションの初期設定完了フラグ
    bool isHumanoidMaskInitialized_ = false;               ///< レイヤー1（右腕）ボーンマスクの確立フラグ

    // チュートリアル・イベント向け段階制御フラグおよびコールバック
    bool isPullEnabled_ = true;
    bool isMarkEnabled_ = true;
    bool isThrowEnabled_ = true;
    float pullHoldTimer_ = 0.0f;                       ///< 長押し連続捕縛用タイマー
    static constexpr float kPullHoldInterval_ = 0.22f; ///< 長押し時の重厚捕縛リズム間隔 (sec)
    std::function<void(int32_t, bool)> onPullSucceededCallback_;
    std::function<void(int32_t, int32_t)> onThrowStartedCallback_;
};
