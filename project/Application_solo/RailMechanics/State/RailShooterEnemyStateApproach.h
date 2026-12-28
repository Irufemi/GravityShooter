#pragma once
#include "RailMechanics/State/IRailShooterEnemyState.h"

/**
 * @class RailShooterEnemyStateApproach
 * @brief 敵キャラクターの進入フェーズ（初期位置から交戦距離への接近）
 */
class RailShooterEnemyStateApproach : public IRailShooterEnemyState {
public:
    /// @brief コンストラクタ・デストラクタ
    RailShooterEnemyStateApproach() = default;
    ~RailShooterEnemyStateApproach() override = default;

    /// @brief 進入フェーズ開始時の初期化を行う
    /// @param enemy 対象の敵コンポーネント
    void Enter(RailShooterEnemyComponent* enemy) override;
    /// @brief 交戦距離への接近移動を更新し、到達時に交戦フェーズへ遷移する
    /// @param enemy 対象の敵コンポーネント
    /// @param dt デルタタイム（秒）
    void Update(RailShooterEnemyComponent* enemy, float dt) override;
    /// @brief 進入フェーズ終了時の後処理を行う
    /// @param enemy 対象の敵コンポーネント
    void Exit(RailShooterEnemyComponent* enemy) override;

    /// @brief 現在のステートタイプ（Approach）を取得する
    /// @return 状態タイプ
    EnemyAIState GetStateType() const override {
        return EnemyAIState::Approach;
    }

private:
    float stateTimer_ = 0.0f; //!< 進入タイマー
};
