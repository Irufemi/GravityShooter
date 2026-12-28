#pragma once
#include "RailMechanics/Strategy/IEnemyAttackStrategy.h"

/**
 * @class EnemyAttackStrategyPredictiveSniper
 * @brief 偏差スナイパー（PredictiveSniper）の攻撃戦略：予兆線追従 ➔ 射線ロックオン ➔ 未来予測偏差射撃
 */
class EnemyAttackStrategyPredictiveSniper : public IEnemyAttackStrategy {
public:
    /// @brief コンストラクタ・デストラクタ
    EnemyAttackStrategyPredictiveSniper() = default;
    ~EnemyAttackStrategyPredictiveSniper() override = default;

    /// @brief 交戦開始時に予兆リソースと射撃タイマーを初期化する
    /// @param enemy 制御対象の敵コンポーネント
    void OnEnterCombat(RailShooterEnemyComponent* enemy) override;
    /// @brief 予兆レーザー追従・射線ロック・偏差射撃のサイクルを更新する
    /// @param enemy 制御対象の敵コンポーネント
    /// @param dt デルタタイム（秒）
    void UpdateCombat(RailShooterEnemyComponent* enemy, float dt) override;
    /// @brief 交戦終了時に予兆ステートをリセットする
    /// @param enemy 制御対象の敵コンポーネント
    void OnExitCombat(RailShooterEnemyComponent* enemy) override;

private:
    float shootTimer_ = 1.2f; //!< 予兆および射撃タイマー
};
