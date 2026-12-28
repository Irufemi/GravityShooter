#pragma once
#include "RailMechanics/State/IRailShooterEnemyState.h"

/**
 * @class RailShooterEnemyStateCombat
 * @brief 敵キャラクターの交戦フェーズ（交戦距離維持・浮遊サイン波・通常射撃/偏差予兆射撃）
 */
class RailShooterEnemyStateCombat : public IRailShooterEnemyState {
public:
    /// @brief コンストラクタ・デストラクタ
    RailShooterEnemyStateCombat() = default;
    ~RailShooterEnemyStateCombat() override = default;

    /// @brief 交戦フェーズ開始時の初期化と攻撃戦略の開始通知を行う
    /// @param enemy 対象の敵コンポーネント
    void Enter(RailShooterEnemyComponent* enemy) override;
    /// @brief 浮遊移動と攻撃戦略の更新を行い、時間経過で離脱または急降下へ遷移する
    /// @param enemy 対象の敵コンポーネント
    /// @param dt デルタタイム（秒）
    void Update(RailShooterEnemyComponent* enemy, float dt) override;
    /// @brief 交戦フェーズ終了時の後処理と攻撃戦略の終了通知を行う
    /// @param enemy 対象の敵コンポーネント
    void Exit(RailShooterEnemyComponent* enemy) override;

    /// @brief 現在のステートタイプ（Combat）を取得する
    /// @return 状態タイプ
    EnemyAIState GetStateType() const override {
        return EnemyAIState::Combat;
    }

private:
    float stateTimer_ = 0.0f; //!< 交戦滞空タイマー
    float hoverTimer_ = 0.0f; //!< 浮遊サイン波タイマー
};
