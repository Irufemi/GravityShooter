#pragma once
#include "RailMechanics/State/IRailShooterEnemyState.h"

/**
 * @class RailShooterEnemyStateDisengage
 * @brief 敵キャラクターの離脱フェーズ（制限時間終了によるすれ違い離脱・後方退場）
 */
class RailShooterEnemyStateDisengage : public IRailShooterEnemyState {
public:
    /// @brief コンストラクタ・デストラクタ
    RailShooterEnemyStateDisengage() = default;
    ~RailShooterEnemyStateDisengage() override = default;

    /// @brief 離脱フェーズ開始時の初期化を行う
    /// @param enemy 対象の敵コンポーネント
    void Enter(RailShooterEnemyComponent* enemy) override;
    /// @brief 後方への離脱移動を更新し、画面外到達時に退場処理を行う
    /// @param enemy 対象の敵コンポーネント
    /// @param dt デルタタイム（秒）
    void Update(RailShooterEnemyComponent* enemy, float dt) override;
    /// @brief 離脱フェーズ終了時の後処理を行う
    /// @param enemy 対象の敵コンポーネント
    void Exit(RailShooterEnemyComponent* enemy) override;

    /// @brief 現在のステートタイプ（Disengage）を取得する
    /// @return 状態タイプ
    EnemyAIState GetStateType() const override {
        return EnemyAIState::Disengage;
    }
};
