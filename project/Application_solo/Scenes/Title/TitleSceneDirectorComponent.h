#pragma once
#include "Core/GameApplication.h"

#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Quaternion.h"
#include "Scenes/Title/State/ITitleLaunchState.h"
#include <algorithm>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Irufemi {
class TransformComponent;
class CameraComponent;
class ModelBatchRendererComponent;
class VoiceInstance;
} // namespace Irufemi
class TitleCosmicNebulaComponent;

/**
 * @class TitleSceneDirectorComponent
 * @brief タイトル画面の3D空間アニメーションおよび出撃シーケンス統括コンポーネント
 * @details 自機の待機ホバリング、周囲ガレキの公転、カメラの呼吸微動を制御し、
 *          GAME START 決定時に重力パルス・ガレキ収束・スラスター急加速・ドリーインを経て
 *          InGame シーンへシームレスに突入する一連の演出タイムラインを管理します。
 */
class TitleSceneDirectorComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleSceneDirectorComponent() = default;
    ~TitleSceneDirectorComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 毎フレームの待機アニメーション・出撃シーケンス・小惑星シミュレーションを更新する
    void Update() override;
    /// @brief 描画前にアステロイドベルトのインスタンシング状態を同期する
    void SyncRenderState() override;
    /// @brief 破棄時にアステロイド群とポストプロセスを安全に解放する
    void OnDestroy() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "TitleSceneDirectorComponent";
    }

    /**
     * @brief GAME START 決定時の出撃シーケンスを開始する
     */
    void StartLaunchSequence();

    /**
     * @brief 現在出撃シーケンス中かどうか
     */
    bool IsLaunching() const {
        return isLaunching_;
    }

    /**
     * @brief 出撃シーケンスを即座にスキップしてInGameシーンへフェード遷移する
     */
    void SkipLaunchSequence();

    /**
     * @brief 出撃完了時の遷移先シーン名を設定する（通常: "InGame", デモ時: "InGameDemo"）
     * @param[in] sceneName 遷移先シーン名
     */
    void SetNextSceneName(const std::string& sceneName) {
        nextSceneName_ = sceneName;
    }

    /**
     * @brief 出撃完了時の遷移先シーン名を取得する
     */
    const std::string& GetNextSceneName() const {
        return nextSceneName_;
    }

    // 出撃シーケンスのステージ分割定数（Accelerate以降の3.55秒がスラスター遠ざかり音と完全同期）
    static constexpr float kDurationCharge = 0.95f;      ///< [Phase 1: 蓄勢] 振り返り旋回・飛行フォーム移行・タメ
    static constexpr float kDurationAccelerate = 1.80f;  ///< [Phase 2: 咆哮] アフターバーナー急加速
    static constexpr float kDurationBreak = 1.30f;       ///< [Phase 3: 重力の壁突入] 正面壁激突・深層潜行
    static constexpr float kDurationAfterglow = 0.45f;   ///< [Phase 4: 余韻] 事象の地平線突破・暗転完了
    static constexpr float kDurationFreeze = 0.15f;      ///< 臨界蓄圧（マイクロフリーズ・真空の静寂）時間 (約9フレーム)
    static constexpr float kTotalLaunchDuration = 4.50f; ///< 全体演出長 (秒)

    /**
     * @enum LaunchState
     * @brief 出撃シーケンスの有限状態機械（FSM）
     */
    enum class LaunchState {
        Idle,       ///< 待機中（自機ホバリング・ガレキ公転・カメラ呼吸）
        Charge,     ///< [Phase 1: 蓄勢] 0.00s〜0.95s (タメ・重力収束・整流)
        Accelerate, ///< [Phase 2: 咆哮] 0.95s〜2.75s (アフターバーナー点火・急加速・動的FOV・微細振動)
        Break,      ///< [Phase 3: 重力の壁突入] 2.75s〜4.05s (正面壁激突・流体大波紋・深層潜行)
        Afterglow   ///< [Phase 4: 余韻] 4.05s〜4.50s (自機消失後の静寂・残光・風の抜け・暗転完了)
    };

    /**
     * @brief 出撃ステートを変更します（State パターン）
     * @param[in] newState 新しいステートオブジェクト
     */
    void ChangeState(std::unique_ptr<class ITitleLaunchState> newState);

    /**
     * @brief 出撃ステートをタイプ指定で変更します（外部互換用 Factory）
     * @param[in] newState 遷移先ステート
     */
    void ChangeState(LaunchState newState);

    /**
     * @brief 現在の出撃ステートを取得する
     */
    LaunchState GetLaunchState() const;

    /**
     * @brief 現在の出撃ステートの経過時間を取得する
     */
    float GetLaunchStateTimer() const {
        return stateTimer_;
    }

    /**
     * @brief 自機オブジェクトの Irufemi::TransformComponent を取得します。
     * @return Irufemi::TransformComponent* 存在しない場合は nullptr
     */
    Irufemi::TransformComponent* GetShipTransform() const;

    /**
     * @brief カメラオブジェクトの Irufemi::TransformComponent を取得します。
     * @return Irufemi::TransformComponent* 存在しない場合は nullptr
     */
    Irufemi::TransformComponent* GetCameraTransform() const;

    /**
     * @brief カメラオブジェクトの Irufemi::CameraComponent を取得します。
     * @return Irufemi::CameraComponent* 存在しない場合は nullptr
     */
    Irufemi::CameraComponent* GetCameraComponent() const;

    /**
     * @brief 星雲コンポーネントを取得します。
     * @return TitleCosmicNebulaComponent* 存在しない場合は nullptr
     */
    TitleCosmicNebulaComponent* GetNebulaComponent() const;

    /**
     * @brief 画面手前で現在最も見えやすい（反発実演に適した）ガレキの2DスクリーンUI座標を取得します
     * @param[out] outUIPos ガレキのスクリーンUI座標
     * @return true ガレキが画面手前に存在して取得成功した場合
     */
    bool GetClosestFrontDebrisScreenPos(Irufemi::Vector2& outUIPos) const;

    /**
     * @brief タイトル画面での重力波衝撃波（全ガレキ一斉共鳴・外周押し出し）を発火します
     * @param[in] power 衝撃波強度
     */
    void TriggerGravitationalShockwave(float power = 1.0f);

    // --- State パターン内部アクセス用アクセサ ---
    /// @brief 初期の自機ワールド座標を取得する
    const Irufemi::Vector3& GetInitialShipPos() const {
        return initialShipPos_;
    }
    /// @brief 初期の自機オイラー回転を取得する
    const Irufemi::Vector3& GetInitialShipRot() const {
        return initialShipRot_;
    }
    /// @brief 出撃開始時の自機オイラー回転を取得・設定する
    const Irufemi::Vector3& GetLaunchStartRot() const {
        return launchStartRot_;
    }
    void SetLaunchStartRot(const Irufemi::Vector3& rot) {
        launchStartRot_ = rot;
    }
    /// @brief 初期の自機クォータニオン回転を取得する
    const Irufemi::Quaternion& GetInitialShipRotQuat() const {
        return initialShipRotQuat_;
    }
    /// @brief 出撃開始時の自機クォータニオン回転を取得・設定する
    const Irufemi::Quaternion& GetLaunchStartRotQuat() const {
        return launchStartRotQuat_;
    }
    void SetLaunchStartRotQuat(const Irufemi::Quaternion& rot) {
        launchStartRotQuat_ = rot;
    }
    /// @brief 初期のカメラワールド座標を取得する
    const Irufemi::Vector3& GetInitialCameraPos() const {
        return initialCameraPos_;
    }
    /// @brief 初期のカメラFOV（ラジアン）を取得する
    float GetInitialCameraFov() const {
        return initialCameraFov_;
    }

    // アステロイドベルト（GPUインスタンシング）データ構造体
    struct AsteroidInstanceData {
        Irufemi::Vector3 basePos;
        Irufemi::Vector3 currentPos;
        Irufemi::Vector3 rotation;
        Irufemi::Vector3 initialScale;
        Irufemi::Vector3 currentScale;
        Irufemi::Vector3 tumbleSpeed;
        Irufemi::Vector3 driftAmp;
        Irufemi::Vector3 driftFreq;
        Irufemi::Vector3 blastVelocity;
        float phase = 0.0f;
        float orbitRadius = 0.0f; //!< 銀河公転半径 (m)
        float orbitAngle = 0.0f;  //!< 現在の公転角度 (rad)
        float orbitSpeed = 0.0f;  //!< 差動公転角速度 (rad/s)
    };

    /**
     * @brief 背景アステロイドのインスタンス配列を取得（C++20 span による安全な要素アクセス）
     */
    std::span<AsteroidInstanceData> GetAsteroidInstances() {
        return asteroidInstances_;
    }
    std::span<const AsteroidInstanceData> GetAsteroidInstances() const {
        return asteroidInstances_;
    }

    /// @brief 自機・カメラ・スラスターオブジェクトの弱参照を取得する
    std::weak_ptr<Irufemi::GameObject> GetShipObject() const {
        return shipObj_;
    }
    std::weak_ptr<Irufemi::GameObject> GetCameraObject() const {
        return cameraObj_;
    }
    std::weak_ptr<Irufemi::GameObject> GetThrusterObject() const {
        return thrusterObj_;
    }
    /// @brief スラスターの目標Zスケールを設定する
    /// @param scale 目標のZスケール
    void SetTargetThrusterScaleZ(float scale) {
        targetThrusterScaleZ_ = scale;
    }

    /**
     * @brief 待機時の無重力浮遊ポーズ用・足首/つま先プロシージャル回転オフセットの適用重みを設定する
     * @param[in] weight 0.0f（解除）〜 1.0f（完全適用）
     */
    void SetIdleFootFloatWeight(float weight);

    /**
     * @brief 待機アニメーションから出撃用の飛行アニメーション（Flying.gltf）へクロスフェード遷移する
     * @param[in] fadeDuration クロスフェード時間（秒）
     */
    void TransitionToLaunchPose(float fadeDuration = 0.70f);

    /**
     * @brief 飛行ポーズ時のルートボーン(mixamorig:Hips)前傾オフセットの適用重みを滑らかに設定する
     * @param[in] weight 0.0f（直立）〜 1.0f（launchAnimOffsetRotation_完全適用）
     */
    void SetLaunchPitchWeight(float weight);

    /**
     * @brief 常駐リグの右手重力パルス（GravityCastPulseRoot）を右手ボーン位置で発火する
     */
    void TriggerShipGravityPulse();
    /// @brief 出撃前の初期BGM音量を取得・設定する
    float GetInitialBgmVolume() const {
        return initialBgmVolume_;
    }
    void SetInitialBgmVolume(float volume) {
        initialBgmVolume_ = volume;
    }
    /// @brief 臨界蓄圧（マイクロフリーズ）中かを取得・設定する
    bool IsMicroFreezing() const {
        return isMicroFreezing_;
    }
    void SetMicroFreezing(bool freezing) {
        isMicroFreezing_ = freezing;
    }
    /// @brief マイクロフリーズ経過タイマーを取得・設定・加算する
    float GetFreezeTimer() const {
        return freezeTimer_;
    }
    void SetFreezeTimer(float timer) {
        freezeTimer_ = timer;
    }
    void AddFreezeTimer(float dt) {
        freezeTimer_ += dt;
    }
    /// @brief 臨界解放マイルストーン発火済みかを取得・設定する
    bool HasTriggeredRelease() const {
        return hasTriggeredRelease_;
    }
    void SetTriggeredRelease(bool triggered) {
        hasTriggeredRelease_ = triggered;
    }
    /// @brief 臨界解放マイルストーン演出を発火する
    void TriggerImpactRelease() {
        OnImpactRelease();
    }
    /// @brief シーン遷移発火済みかを取得・設定する
    bool HasTriggeredSceneTransition() const {
        return hasTriggeredSceneTransition_;
    }
    void SetTriggeredSceneTransition(bool triggered) {
        hasTriggeredSceneTransition_ = triggered;
    }
    /// @brief 設定された遷移先シーンへフェード遷移を実行する
    /// @param fadeDuration フェード時間（秒、負値の場合は設定値を使用）
    void TriggerSceneTransition(float fadeDuration = -1.0f);

    /// @brief シーン遷移フェード時間（秒）を取得・設定する
    float GetTransitionDuration() const {
        return transitionDuration_;
    }
    void SetTransitionDuration(float duration) {
        transitionDuration_ = (std::max)(0.05f, duration);
    }

    // --- データ駆動 SE パスアクセサ ---
    /// @brief 出撃演出用SE（チャージ・粉砕・ブースト・ワープ）のファイルパスを取得する
    const std::string& GetChargeSePath() const {
        return chargeSePath_;
    }
    const std::string& GetDebrisShatterSePath() const {
        return debrisShatterSePath_;
    }
    const std::string& GetPlayerBoostSePath() const {
        return playerBoostSePath_;
    }
    const std::string& GetGravityWarpSePath() const {
        return gravityWarpSePath_;
    }

    /**
     * @brief チャージ音のボイスインスタンスを設定します
     */
    void SetChargeVoiceInstance(std::weak_ptr<Irufemi::VoiceInstance> voice) {
        chargeVoiceInstance_ = voice;
    }

    /**
     * @brief 再生中のチャージ音を強制停止し、真空の静寂を作り出します
     */
    void StopChargeVoice();

private:
    /// @brief 自機・カメラ・星雲などタイトル演出対象エンティティをキャッシュする
    void CacheEntities();
    /// @brief 待機中の自機ホバリングとカメラ呼吸微動を更新する
    /// @param deltaTime デルタタイム（秒）
    void UpdateIdling(float deltaTime);
    /// @brief 出撃シーケンスのステートマシンおよび関連演出を更新する
    /// @param deltaTime デルタタイム（秒）
    void UpdateLaunchSequence(float deltaTime);
    /// @brief 42基のアステロイドの公転・自転・衝撃波反発を更新する
    /// @param deltaTime デルタタイム（秒）
    void UpdateAsteroidSimulation(float deltaTime);
    /// @brief 自機のスラスターおよび重力パルスVFXリグをセットアップする
    void SetupThrusterEffect();
    /// @brief 背景アステロイドベルトの初期配置を生成する
    void SpawnAsteroidBelt();
    /// @brief 背景アステロイドベルトのインスタンスデータを解放する
    void CleanupAsteroidBelt();
    /// @brief アステロイド群の行列をGPUインスタンシングバッチへ提出する
    void RenderAsteroidBelt();

    /**
     * @brief
     * 出撃加速・突破時の動的シネマティック・ポストプロセス制御（トンネル視野狭窄・特異点ラジアルブラー・動的色収差）
     * @param[in] deltaTime 経過時間
     */
    void UpdateLaunchPostProcess(float deltaTime);

    /**
     * @brief 出撃時ポストプロセスの安全なクリーンアップ（スタックからの完全除去・パラメータ初期化）
     */
    void CleanupLaunchPostProcess();

    /**
     * @brief ガレキVoxel粉砕および複合粉塵パーティクルの発火処理
     */
    void TriggerDebrisExplosion();

    /**
     * @brief 臨界解放マイルストーン（フリーズ解除瞬間の大爆破・音響同時点火・慣性開放）
     */
    void OnImpactRelease();

    /**
     * @brief 42基の小惑星を一括描画するGPUインスタンシングレンダラーを取得する（ライフサイクル安全）
     */
    Irufemi::ModelBatchRendererComponent* GetAsteroidBatchRenderer() const;

private: // メンバ変数
    // 対象エンティティの安全な弱参照（Dangling Pointer防止）
    std::weak_ptr<Irufemi::GameObject> shipObj_;
    std::weak_ptr<Irufemi::GameObject> cameraObj_;
    std::vector<AsteroidInstanceData> asteroidInstances_; ///< プロシージャル生成した42基のアステロイド群
    std::weak_ptr<Irufemi::GameObject> nebulaObj_;

    // 自機VFXリグ演出（常駐Nested Prefab優先検出・未配置時フォールバック生成）
    std::weak_ptr<Irufemi::GameObject> thrusterObj_;
    std::weak_ptr<Irufemi::GameObject> gravityPulseObj_;
    Irufemi::Vector3 nozzleOffset_{0.0f, 0.0f, 0.0f};
    std::string thrusterEffectPrefabPath_ = "resources/prefabs/player_gravity_aura_effect.json";
    float currentThrusterScaleZ_ = 0.85f;
    float targetThrusterScaleZ_ = 0.85f;

    // 人型キャラクター待機・出撃アニメーション制御（データ駆動）
    std::string idleAnimationPath_ = "resources/model/PlayerCharacter/Standing Idle.gltf";
    std::string launchAnimationPath_ = "resources/model/PlayerCharacter/Flying.gltf";
    Irufemi::Vector3 launchAnimOffsetRotation_{0.45f, 0.0f, 0.0f};
    Irufemi::Vector3 idleFootOffset_{0.55f, 0.0f, 0.0f}; ///< 無重力浮遊立ち用の足首つま先下げオフセット (rad)
    Irufemi::Vector3 idleToeOffset_{0.20f, 0.0f, 0.0f};  ///< 無重力浮遊立ち用のつま先追従オフセット (rad)
    float currentFootFloatWeight_ = 1.0f;
    bool hasTransitionedToLaunchPose_ = false;
    bool hasConfiguredAnimator_ = false;

    // 出撃シークエンス演出用SEプロパティ（完全データ駆動化・ハードコード排除）
    std::string chargeSePath_;
    std::string debrisShatterSePath_;
    std::string playerBoostSePath_;
    std::string gravityWarpSePath_;
    std::weak_ptr<Irufemi::VoiceInstance> chargeVoiceInstance_; ///< チャージ音のボイス弱参照（真空の静寂制御用）
    float transitionDuration_ =
        0.22f; ///< シーン遷移（暗転・明転）にかける時間（秒: 0.22sの鋭い暗転・明転でインゲーム演出との重複を排除）

    // 初期トランスフォームとカメラパラメータのキャッシュ
    Irufemi::Vector3 initialShipPos_{0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 initialShipRot_{0.08f, -0.25f, 0.05f};
    Irufemi::Vector3 launchStartRot_{0.08f, -0.25f, 0.05f};
    Irufemi::Quaternion initialShipRotQuat_{0.0f, 0.0f, 0.0f, 1.0f};
    Irufemi::Quaternion launchStartRotQuat_{0.0f, 0.0f, 0.0f, 1.0f};
    Irufemi::Vector3 initialCameraPos_{0.0f, 0.5f, -5.0f};
    float initialCameraFov_{0.785398f}; ///< 初期視野角 (約45度)

    // アイドリング用タイマー
    float idleTimer_ = 0.0f;
    float shockwaveIntensity_ = 0.0f; ///< 重力波衝撃波の現在強度（小惑星外周押し出し・減衰）
    float initialBgmVolume_ = 0.70f;  ///< BGM初期音量キャッシュ

    // 出撃シーケンス用状態 (State パターン)
    std::unique_ptr<class ITitleLaunchState> currentLaunchState_;
    LaunchState currentLaunchStateType_ = LaunchState::Idle;
    float stateTimer_ = 0.0f;
    bool isLaunching_ = false;
    float launchTimer_ = 0.0f;
    bool hasTriggeredSceneTransition_ = false;
    bool hasExplodedDebris_ = false;
    bool hasTriggeredEtherealVoxel_ = false; ///< 白熱クリスタルVoxel散華多重発火防止フラグ
    std::string debrisVoxelModelPath_ =
        "resources/model/Debris/Generic/Debris_Generic.obj";      ///< タイトル散華用ガレキモデル
    bool isMicroFreezing_ = false;                                ///< 現在臨界蓄圧（マイクロフリーズ）中かどうか
    float freezeTimer_ = 0.0f;                                    ///< マイクロフリーズ経過タイマー
    bool hasTriggeredRelease_ = false;                            ///< 臨界解放マイルストーン発火済みフラグ
    bool isLaunchPostProcessActive_ = false;                      ///< 出撃ポストプロセス（多層エフェクト）稼働中フラグ
    std::string nextSceneName_ = std::string(GameScenes::InGame); ///< 出撃完了時の遷移先シーン名
};
