#include "RailMechanics/State/RailShooterEnemyStateDive.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include <algorithm>
#include <cmath>

void RailShooterEnemyStateDive::Enter(RailShooterEnemyComponent* enemy) {
    diveTimer_ = 0.0f;
    hasLaunched_ = false;
    if (!enemy) {
        return;
    }

    chargeStartDist_ = (std::max)(enemy->GetCurrentDistanceOffset(), 1.0f);
    startDist_ = chargeStartDist_;
    startOffset_ = enemy->GetCurrentLocalOffset();
    targetOffset_ = {0.0f, 0.0f};
    enemy->SetDiveRollAngle(0.0f);
}

void RailShooterEnemyStateDive::Update(RailShooterEnemyComponent* enemy, float dt) {
    if (!enemy) {
        return;
    }

    diveTimer_ += dt;

    // フェーズ1：タメ / 予備動作（一瞬後ろへ引きつつ逆ロール捻りで自機を睨む）
    if (diveTimer_ < kChargeDuration_) {
        const float u = std::clamp(diveTimer_ / kChargeDuration_, 0.0f, 1.0f);
        const float easeOut = 1.0f - (1.0f - u) * (1.0f - u);

        // 3.5m ほど後ろへ引いて「構え」を作る
        enemy->SetCurrentDistanceOffset(chargeStartDist_ + 3.5f * easeOut);
        // 逆方向へわずかにロールを捻る予備動作
        enemy->SetDiveRollAngle(-0.55f * easeOut);

        // タメ完了の瞬間まで最新の自機XY座標をロックオンし続ける
        if (auto* playerObj = enemy->GetPlayerObject()) {
            if (auto* playerTransform = playerObj->GetTransform()) {
                const auto& playerLocalPos = playerTransform->GetPosition();
                targetOffset_.x = playerLocalPos.x;
                targetOffset_.y = playerLocalPos.y;
            }
        }
        return;
    }

    // フェーズ2突入フレームで突撃起点を確定
    if (!hasLaunched_) {
        hasLaunched_ = true;
        startDist_ = (std::max)(enemy->GetCurrentDistanceOffset(), 1.0f);
        startOffset_ = enemy->GetCurrentLocalOffset();
    }

    // フェーズ2：爆発的急加速ダイブ（0.6x -> 2.6x へ EaseInQuad 急加速）
    const float burstElapsed = diveTimer_ - kChargeDuration_;
    const float accelT = std::clamp(burstElapsed / 0.45f, 0.0f, 1.0f);
    const float speedMult = 0.6f + 2.0f * (accelT * accelT);

    float currentDist = enemy->GetCurrentDistanceOffset();
    currentDist -= enemy->GetSpeed() * speedMult * dt;
    enemy->SetCurrentDistanceOffset(currentDist);

    // 距離の進行度に応じて開始位置から自機ロック位置へ斜め一直線に移動（通過後も延長線上へ抜ける）
    const float progress = std::clamp((startDist_ - currentDist) / startDist_, 0.0f, 2.0f);
    Irufemi::Vector2 localOffset{
        startOffset_.x + (targetOffset_.x - startOffset_.x) * progress,
        startOffset_.y + (targetOffset_.y - startOffset_.y) * progress,
    };
    enemy->SetCurrentLocalOffset(localOffset);

    // 加速と同期してバレルロール回転を一気に立ち上げる
    float rollAngle = enemy->GetDiveRollAngle();
    rollAngle += dt * (6.0f + 8.0f * accelT);
    enemy->SetDiveRollAngle(rollAngle);

    // 自機後方に完全に抜けたら消滅
    if (currentDist < -30.0f) {
        enemy->NotifyDespawn(DespawnReason::OutOfBounds);
    }
}

void RailShooterEnemyStateDive::Exit(RailShooterEnemyComponent* /*enemy*/) {}
