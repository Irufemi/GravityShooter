#pragma once

#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include <memory>
#include <string>

namespace Irufemi {
class TransformComponent;
class CameraComponent;
} // namespace Irufemi
class RailShooterPlayerComponent;

/**
 * @class StageIntroDirectorComponent
 * @brief ゲームステージ開始時の自機突入（Warp-In）および到着シークエンスを司るディレクターコンポーネント
 * @details 出撃シーンからの余韻を受け継ぎ、カメラ後方から自機が超高速で飛来・滑らかに急減速して
 *          定位置へスナップし、HUD点灯と同時にプレイヤーへ操作権を委譲するFSM演出をデータ駆動で管理します。
 */
class StageIntroDirectorComponent : public Irufemi::Component {
public:
    /**
     * @enum StageIntroState
     * @brief ステージ開始イントロの有限状態機械（FSM）
     */
    enum class StageIntroState {
        WarpIn,  ///< [Phase 1: 飛来急減速] 自機がカメラ後方から飛来・3次急減速
        Arrival, ///< [Phase 2: 到着整流] 定位置到着スナップ・スラスター炎収縮
        Bootup,  ///< [Phase 3: システムブート] FCS起動チャイム再生・HUD展開・操作待機
        Active   ///< [Phase 4: 通常戦闘] 起動完了・プレイヤー操作権委譲
    };

    /// @brief コンストラクタ・デストラクタ
    StageIntroDirectorComponent() = default;
    ~StageIntroDirectorComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時に自機および演出の初期状態を構築する
    void Start() override;
    /// @brief 毎フレームのイントロ演出ステートとビジュアルを更新する
    void Update() override;
    /// @brief 破棄時にポストプロセスや物理膜リソースを解放する
    void OnDestroy() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "StageIntroDirectorComponent";
    }

    /**
     * @brief 現在のイントロ演出ステートを取得する
     */
    StageIntroState GetIntroState() const {
        return introState_;
    }

    /**
     * @brief イントロ演出が完了して通常プレイ中かどうか
     */
    bool IsActive() const {
        return introState_ == StageIntroState::Active;
    }

    /**
     * @brief イントロ演出中またはスキップ直後のためポーズ入力を抑止すべきかどうか
     */
    bool ShouldBlockPauseInput() const {
        return introState_ != StageIntroState::Active || skipPauseGraceTimer_ > 0.0f;
    }

    /**
     * @brief イントロ演出を即座にスキップして通常戦闘へ移行する (Bail-out)
     */
    void SkipIntroSequence();

private:
    /// @brief 演出対象の自機参照と初期ローカル姿勢を初期化する
    /// @return 初期化に成功した場合 true
    bool EnsureShipInitialized();
    /// @brief ゲーム中HUDの有効・無効を切り替える
    /// @param active 有効にする場合 true
    void SetHUDActive(bool active);
    /// @brief 自機スラスターの点灯・消灯を切り替える
    /// @param active 点灯する場合 true
    void SetShipThrusterActive(bool active);
    /// @brief 自機スラスターのZスケールを設定する
    /// @param targetScaleZ 目標のZスケール
    /// @param snap 即座に反映する場合 true
    void SetShipThrusterScale(float targetScaleZ, bool snap = false);
    /// @brief イントロ演出ステートを遷移させる
    /// @param newState 遷移先のステート
    void SetIntroState(StageIntroState newState);
    struct PhaseConfig;
    /// @brief 指定ステートの演出設定パラメータを取得する
    /// @param state 対象のイントロステート
    /// @return ステートに対応する設定構造体への参照
    static const PhaseConfig& GetPhaseConfig(StageIntroState state);

    /// @brief 到着フェーズにおける機体の慣性・姿勢収束を適用する
    /// @param progress フェーズ進行度 (0.0〜1.0)
    void ApplyArrivalInertia(float progress);
    /// @brief FCSシステム起動チャイムとHUD点灯シーケンスを開始する
    void TriggerFCSBootupSequence();
    /// @brief 重力膜突破時のフラッシュ・カメラシェイク・SEを発火する
    void TriggerBreachImpulse();

    /// @brief 突入演出のFOV・ラジアルブラー等のビジュアルを更新する
    /// @param progress 突入フェーズ進行度 (0.0〜1.0)
    void UpdateWarpVisuals(float progress);
    /// @brief 突入演出で変更したカメラFOVやポストプロセスを復元する
    void CleanupWarpVisuals();

    // 物理的な重力水面膜（3Dメッシュ & EffectMask）管理
    /// @brief 重力水面膜オブジェクトの生成・初期化を保証する
    /// @return 初期化済みの場合 true
    bool EnsureMembraneInitialized();
    /// @brief 重力水面膜の歪み・表示ビジュアルを更新する
    /// @param progress 突入フェーズ進行度 (0.0〜1.0)
    void UpdateMembraneVisuals(float progress);
    /// @brief 生成した重力水面膜オブジェクトを破棄する
    void DestroyMembraneObject();

    /// @brief ワープ演出ビジュアルおよび物理膜オブジェクトを一括で安全解放する
    void CleanupIntroResources();

    // インスペクター調整可能プロパティ（完全データ駆動化・ハードコード排除）
    float warpInDuration_ =
        1.80f; ///< 重力の壁突破・急減速にかける時間（秒: 1.8秒でしっかりと水面膜の揺らぎと突破を視認可能に）
    float arrivalDuration_ = 0.35f;         ///< 到着整流・ノーズダイブ収束にかける時間（秒）
    float bootupDuration_ = 0.65f;          ///< FCSシステムブートにかける時間（秒）
    float startOffsetZ_ = -4.80f;           ///< 重力の壁突入時の初期後方オフセット（メートル:
                                            ///< カメラZ=-6.5mの前方1.7m、手前ドアップから前方の水面膜へ突進）
    float warpInFovBoostDeg_ = 24.0f;       ///< 突入時の最大FOV拡張ブースト量（度: 魚眼に近い超広角）
    float maxWarpBlurWidth_ = 0.14f;        ///< 突入時の最大ラジアルブラー強度（強烈な速度線）
    float warpInRailSpeedBoost_ = 2.2f;     ///< 突入開始時のレール前進初速ブースト倍率（2.2倍 -> 1.0倍へ滑らかに減衰）
    std::string targetShipName_ = "Player"; ///< 演出対象の自機オブジェクト名
    std::string warpSePath_;                ///< 空間突破・重力膜通過音
    std::string fcsBootSePath_;             ///< FCSシステム起動チャイム音

    // --- 空間物理配置 超高密度重力エネルギー界面（Gravity Membrane: Primitive + EffectMask）突破用プロパティ ---
    float membraneOffsetZ_ = -1.80f;               ///< 重力界面の初期ローカルZ位置（自機開始Z=-4.8mと定位置0.0mの中間）
    float membraneScaleX_ = 48.00f;                ///< 重力界面の横幅（メートル: 視界一面を覆い尽くす重力レンズ界面）
    float membraneScaleY_ = 36.00f;                ///< 重力界面の縦幅（メートル: 視界一面を覆い尽くす重力レンズ界面）
    float membraneDisplacementIntensity_ = 0.038f; ///< 重力界面の上品な局所Simplex Noise屈折歪み強度
    float membraneRgbShiftRatio_ = 0.04f;          ///< 重力界面の色収差比率（ギラつきを抑えた自然な空間屈折）
    std::string breachSePath_;                     ///< 重力界面破断・空間突破音
    float breachProgressThreshold_ =
        0.32f; ///< 重力膜を突き破るタイミング（進行割合: 0.32 = 自機が膜Z=-1.8mに接触・貫通する瞬間）
    float breachFlashIntensity_ = 0.30f;  ///< 重力膜突破時の白・シアン重力破断閃光強度（白飛びを抑え色収差を鮮明化）
    float breachShakeAmplitude_ = 0.090f; ///< 重力膜突破時の正面カメラ激震振幅（メートル）

    // 内部状態管理
    StageIntroState introState_ = StageIntroState::WarpIn;
    float stateTimer_ = 0.0f;
    bool hasInitializedShip_ = false;
    bool hasTriggeredBreach_ = false;  ///< 重力の壁突破インパルス発火済みフラグ
    float breachTimer_ = 0.0f;         ///< 突破フラッシュの経過タイマー
    float skipPauseGraceTimer_ = 0.0f; ///< イントロスキップ直後のポーズ誤爆防止タイマー

    std::weak_ptr<Irufemi::GameObject> shipObj_;
    std::weak_ptr<Irufemi::GameObject> playerCartObj_; ///< レール追従を行っている親オブジェクト（PlayerCart）
    std::shared_ptr<Irufemi::GameObject> membraneObj_; ///< 空間に物理配置される重力水面膜オブジェクト
    Irufemi::Vector3 initialShipLocalPos_{0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 initialShipLocalRot_{0.0f, 0.0f, 0.0f};

    // カメラFOV & ポストプロセス管理
    /// @brief 演出対象のメインカメラコンポーネントを取得する
    /// @return カメラコンポーネントのポインタ（未取得時は nullptr）
    Irufemi::CameraComponent* GetCameraComponent() const;
    std::weak_ptr<Irufemi::GameObject> cameraObj_;
    float baseCameraFov_ = 0.785398f;
    bool isRadialBlurActive_ = false;
    bool isChromaticActive_ = false;
    bool isFadeActive_ = false;
};
