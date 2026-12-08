#pragma once
#include "RailMechanics/State/IRailShooterEnemyState.h"
#include "Core/Math/Vector2.h"

/**
 * @class RailShooterEnemyStateDive
 * @brief 敵キャラクターの特攻急降下フェーズ（DiveBomber専用: 自機位置めがけて斜め一直線に急加速突進）
 */
class RailShooterEnemyStateDive : public IRailShooterEnemyState {
public:
    RailShooterEnemyStateDive() = default;
    ~RailShooterEnemyStateDive() override = default;

    void Enter(RailShooterEnemyComponent* enemy) override;
    void Update(RailShooterEnemyComponent* enemy, float dt) override;
    void Exit(RailShooterEnemyComponent* enemy) override;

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
