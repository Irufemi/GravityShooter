#pragma once

#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include <cstdint>
#include <memory>

class EnemyBeamComponent;

/**
 * @struct BeamConfig
 * @brief ビーム諸元および演出パラメータを集約するデータ構造体
 */
struct BeamConfig {
    float beamLength = 200.0f;         //!< ビームの最大長
    float beamMaxRadius = 1.0f;        //!< ビームの最大半径
    float chargeDuration = 1.5f;       //!< 溜め時間（秒）
    float fireDuration = 0.8f;         //!< 発射時間（秒）
    float lockLeadTime = 0.4f;         //!< 発射前何秒で射線を固定するか
    int32_t beamDamage = 30;           //!< 直撃ダメージ
    float hitCheckRadiusMargin = 0.5f; //!< 当たり判定マージン

    Irufemi::Vector4 telegraphColor = {1.0f, 0.1f, 0.1f, 0.7f}; //!< 予兆円柱の基本色
    Irufemi::Vector4 chargeColor = {0.7f, 0.0f, 0.9f, 1.0f};    //!< チャージ球の色

    Irufemi::Vector4 beamColor = {0.8f, 0.0f, 1.0f, 1.0f};     //!< ビーム主色
    Irufemi::Vector4 beamCoreColor = {0.0f, 1.0f, 1.0f, 1.0f}; //!< ビームコア色
    float beamIntensity = 6.0f;
    float beamCoreIntensity = 40.0f;
    float beamSpeed = 3.0f;

    Irufemi::Vector4 auraColor = {0.1f, 0.0f, 0.2f, 1.0f};     //!< 外側オーラ色
    Irufemi::Vector4 auraCoreColor = {0.8f, 0.0f, 1.0f, 1.0f}; //!< オーラコア色
    float auraIntensity = 12.0f;
    float auraSpeed = 0.8f;

    uint32_t aoeShapeType = 2;                                    //!< AOE形状タイプ (2: Cylinder)
    float lockPulseFrequency = 40.0f;                             //!< 射線ロック時の警告点滅周波数
    Irufemi::Vector4 lockPulseColorA = {1.0f, 0.2f, 0.2f, 0.9f};  //!< ロック中点滅色A
    Irufemi::Vector4 lockPulseColorB = {1.0f, 1.0f, 1.0f, 0.95f}; //!< ロック中点滅色B
    float chargeMinScale = 0.1f;                                  //!< チャージ球の最小スケール
    float chargeMaxScale = 4.0f;                                  //!< チャージ球の最大スケール
    float chargePulseAmplitude = 0.3f;                            //!< チャージ球のパルス振動幅
    float chargePulseFrequency = 50.0f;                           //!< チャージ球のパルス振動周波数
};

/**
 * @class IBeamState
 * @brief ビームの状態遷移と個別フェーズの振る舞いを司るインターフェース (State Pattern)
 */
class IBeamState {
public:
    /// @brief 仮想デストラクタ
    virtual ~IBeamState() = default;

    /// @brief ステート突入時の初期化処理を行う
    /// @param owner 所有するビームコンポーネント
    virtual void OnEnter(EnemyBeamComponent& owner) {}
    /// @brief 毎フレームのステート更新処理を行う
    /// @param owner 所有するビームコンポーネント
    /// @param deltaTime 経過時間（秒）
    virtual void OnUpdate(EnemyBeamComponent& owner, float deltaTime) = 0;
    /// @brief ステートに応じたビーム描画処理を行う
    /// @param owner 所有するビームコンポーネント
    /// @param frameIndex バックバッファインデックス
    virtual void OnDraw(EnemyBeamComponent& owner, uint32_t frameIndex) = 0;
    /// @brief ステート離脱時の終了処理を行う
    /// @param owner 所有するビームコンポーネント
    virtual void OnExit(EnemyBeamComponent& owner) {}
    /// @brief 射線が固定（ロックオン）されているかを取得する
    /// @return 射線ロック中であれば true
    virtual bool IsAimLocked() const {
        return false;
    }
    /// @brief チャージ完了までの残り時間（秒）を取得する
    /// @param owner 所有するビームコンポーネント
    /// @return 残り秒数（チャージ中以外は負値）
    virtual float GetChargeTimeRemaining(const EnemyBeamComponent& /*owner*/) const {
        return -1.0f;
    }
};

/**
 * @class BeamChargingState
 * @brief 溜め・AOE予兆追尾および射線ロックオン制御を行うステート
 */
class BeamChargingState : public IBeamState {
public:
    /// @brief チャージ開始時の初期化処理を行う
    /// @param owner 所有するビームコンポーネント
    void OnEnter(EnemyBeamComponent& owner) override;
    /// @brief チャージ進行・予兆追尾・射線ロックを更新する
    /// @param owner 所有するビームコンポーネント
    /// @param deltaTime 経過時間（秒）
    void OnUpdate(EnemyBeamComponent& owner, float deltaTime) override;
    /// @brief チャージ球およびAOE予兆円柱を描画する
    /// @param owner 所有するビームコンポーネント
    /// @param frameIndex バックバッファインデックス
    void OnDraw(EnemyBeamComponent& owner, uint32_t frameIndex) override;
    /// @brief チャージ終了時の後処理を行う
    /// @param owner 所有するビームコンポーネント
    void OnExit(EnemyBeamComponent& owner) override;
    /// @brief 射線がロックされているかを返す
    /// @return ロック中であれば true
    bool IsAimLocked() const override {
        return isAimLocked_;
    }
    /// @brief チャージ完了までの残り時間（秒）を返す
    /// @param owner 所有するビームコンポーネント
    /// @return 残り秒数
    float GetChargeTimeRemaining(const EnemyBeamComponent& owner) const override;

private:
    float stateTimer_ = 0.0f;
    float warningRatio_ = 0.0f;
    bool isAimLocked_ = false;
};

/**
 * @class BeamFiringState
 * @brief レーザー照射・当たり判定・カメラシェイク制御を行うステート
 */
class BeamFiringState : public IBeamState {
public:
    /// @brief ビーム照射開始時の初期化・カメラシェイク発火を行う
    /// @param owner 所有するビームコンポーネント
    void OnEnter(EnemyBeamComponent& owner) override;
    /// @brief ビーム照射タイマーと当たり判定を更新する
    /// @param owner 所有するビームコンポーネント
    /// @param deltaTime 経過時間（秒）
    void OnUpdate(EnemyBeamComponent& owner, float deltaTime) override;
    /// @brief レーザーコアおよび外側オーラを描画する
    /// @param owner 所有するビームコンポーネント
    /// @param frameIndex バックバッファインデックス
    void OnDraw(EnemyBeamComponent& owner, uint32_t frameIndex) override;
    /// @brief ビーム照射終了時の後処理を行う
    /// @param owner 所有するビームコンポーネント
    void OnExit(EnemyBeamComponent& owner) override;

private:
    float stateTimer_ = 0.0f;
};
