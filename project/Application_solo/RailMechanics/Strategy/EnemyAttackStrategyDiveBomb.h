#pragma once
#include "RailMechanics/Strategy/IEnemyAttackStrategy.h"

/**
 * @class EnemyAttackStrategyDiveBomb
 * @brief 特攻機（DiveBomber）の攻撃戦略：射撃を行わず突撃・急降下に専念
 */
class EnemyAttackStrategyDiveBomb : public IEnemyAttackStrategy {
public:
    /// @brief コンストラクタ・デストラクタ
    EnemyAttackStrategyDiveBomb() = default;
    ~EnemyAttackStrategyDiveBomb() override = default;

    /// @brief 交戦開始時の初期化を行う（特攻機のため射撃準備なし）
    /// @param enemy 制御対象の敵コンポーネント
    void OnEnterCombat(RailShooterEnemyComponent* enemy) override;
    /// @brief 交戦中の更新処理を行う（射撃せず突撃待機）
    /// @param enemy 制御対象の敵コンポーネント
    /// @param dt デルタタイム（秒）
    void UpdateCombat(RailShooterEnemyComponent* enemy, float dt) override;
    /// @brief 交戦終了時のクリーンアップを行う
    /// @param enemy 制御対象の敵コンポーネント
    void OnExitCombat(RailShooterEnemyComponent* enemy) override;
};
