#include "RailMechanics/Strategy/EnemyAttackStrategyPredictiveSniper.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include <algorithm>
#include <cmath>

void EnemyAttackStrategyPredictiveSniper::OnEnterCombat(RailShooterEnemyComponent* enemy) {
    if (enemy) {
        shootTimer_ = (std::max)(enemy->GetSniperTelegraphDuration(), 1.2f);
        enemy->SetShootTimer(shootTimer_);
    }
}

void EnemyAttackStrategyPredictiveSniper::UpdateCombat(RailShooterEnemyComponent* enemy, float dt) {
    if (!enemy) {
        return;
    }

    shootTimer_ -= dt;
    enemy->SetShootTimer(shootTimer_);

    Irufemi::GameObject* playerObj = enemy->GetPlayerObject();
    Irufemi::Vector3 currentPlayerPos = {0.0f, 0.0f, 0.0f};
    if (playerObj && playerObj->GetTransform()) {
        currentPlayerPos = playerObj->GetTransform()->GetWorldPosition();
    }

    float telegraphDuration = enemy->GetSniperTelegraphDuration();
    float lockLeadTime = enemy->GetSniperLockLeadTime();

    // スナイパー：予兆期間中の射線更新およびロック判定
    if (shootTimer_ <= telegraphDuration && shootTimer_ > 0.0f) {
        if (shootTimer_ > lockLeadTime) {
            // [追従フェーズ] 弾速適応＋スロットル傾向加味の未来位置をリアルタイム計算して射線を追従
            enemy->SetAimLocked(false);
            auto transform = enemy->GetTransform();
            if (transform) {
                Irufemi::Vector3 myPos = transform->GetWorldPosition();
                Irufemi::Vector3 lockedTarget =
                    enemy->ComputePredictiveTargetPos(myPos, currentPlayerPos, enemy->GetPlayerVelocity());
                enemy->SetLockedTargetPos(lockedTarget);

                Irufemi::Vector3 aimDiff = {lockedTarget.x - myPos.x, lockedTarget.y - myPos.y,
                                            lockedTarget.z - myPos.z};
                float aimLen = std::sqrt(aimDiff.x * aimDiff.x + aimDiff.y * aimDiff.y + aimDiff.z * aimDiff.z);
                if (aimLen > 0.0001f) {
                    enemy->SetLockedAimDir({aimDiff.x / aimLen, aimDiff.y / aimLen, aimDiff.z / aimLen});
                } else {
                    enemy->SetLockedAimDir({0.0f, 0.0f, -1.0f});
                }
            }
        } else {
            // [ロック固定フェーズ] 射線固定（追従停止。自機が動いても空間に射線が固定される）
            enemy->SetAimLocked(true);
        }
    }

    if (shootTimer_ <= 0.0f) {
        // 固定された射線ベクトル（または未来予測）へ高威力の偏差弾を発射
        enemy->ShootPredictiveAtPlayer(currentPlayerPos, enemy->GetPlayerVelocity());
        shootTimer_ = enemy->GetShootInterval();
        enemy->ResetTelegraph();
    }
}

void EnemyAttackStrategyPredictiveSniper::OnExitCombat(RailShooterEnemyComponent* enemy) {
    if (enemy) {
        enemy->ResetTelegraph();
    }
}
