#pragma once
#include "RailMechanics/State/IRailShooterEnemyState.h"
#include "Core/Math/Vector2.h"

/**
 * @class RailShooterEnemyStateDive
 * @brief 敵キャラクターの特攻急降下フェーズ（DiveBomber専用: 自機位置めがけて斜め一直線に急加速突進）
 */
class RailShooterEnemyStateDive : public IRailShooterEnemyState {
public:
    /// @brief コンストラクタ・デストラクタ
    RailShooterEnemyStateDive() = default;
    ~RailShooterEnemyStateDive() override = default;

    /// @brief 特攻急降下フェーズ開始時のタメ状態と開始座標を記録する
    /// @param enemy 対象の敵コンポーネント
    void Enter(RailShooterEnemyComponent* enemy) override;
    /// @brief 予備動作および自機位置への急加速突進を更新する
    /// @param enemy 対象の敵コンポーネント
    /// @param dt デルタタイム（秒）
    void Update(RailShooterEnemyComponent* enemy, float dt) override;
    /// @brief 特攻急降下フェーズ終了時の後処理を行う
    /// @param enemy 対象の敵コンポーネント
    void Exit(RailShooterEnemyComponent* enemy) override;

    /// @brief 現在のステートタイプ（Dive）を取得する
    /// @return 状態タイプ
    EnemyAIState GetStateType() const override {
        return EnemyAIState::Dive;
    }

private:
    float chargeStartDist_ = 50.0f;                  ///< タメ開始時の距離オフセット (m)
    float startDist_ = 50.0f;                        ///< 突撃開始時の自機との距離オフセット (m)
    Irufemi::Vector2 startOffset_ = {0.0f, 0.0f};    ///< 突撃開始時のローカルXYオフセット
    Irufemi::Vector2 targetOffset_ = {0.0f, 0.0f};   ///< 突撃開始時にロックした自機のローカルXYオフセット
    float diveTimer_ = 0.0f;                         ///< ステート経過時間
    bool hasLaunched_ = false;                       ///< タメ完了し急加速突撃へ移行したか
    static constexpr float kChargeDuration_ = 0.45f; ///< タメ（予備動作）の所要時間 (秒)
};
