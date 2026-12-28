#pragma once
#include "RailMechanics/Strategy/IEnemyAttackStrategy.h"

/**
 * @class EnemyAttackStrategyNormal
 * @brief 通常機（StandardGunner）の攻撃戦略：一定周期でプレイヤーの現在位置へ直接弾を発射
 */
class EnemyAttackStrategyNormal : public IEnemyAttackStrategy {
public:
    /// @brief コンストラクタ・デストラクタ
    EnemyAttackStrategyNormal() = default;
    ~EnemyAttackStrategyNormal() override = default;

    /// @brief 交戦開始時に射撃タイマーを初期化する
    /// @param enemy 制御対象の敵コンポーネント
    void OnEnterCombat(RailShooterEnemyComponent* enemy) override;
    /// @brief 一定周期でプレイヤー現在位置へ通常射撃を行う
    /// @param enemy 制御対象の敵コンポーネント
    /// @param dt デルタタイム（秒）
    void UpdateCombat(RailShooterEnemyComponent* enemy, float dt) override;
    /// @brief 交戦終了時のクリーンアップを行う
    /// @param enemy 制御対象の敵コンポーネント
    void OnExitCombat(RailShooterEnemyComponent* enemy) override;

private:
    float shootTimer_ = 0.6f; //!< 射撃タイマー
};
