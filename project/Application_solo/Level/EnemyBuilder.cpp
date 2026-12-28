#include "Level/EnemyBuilder.h"
#include <cstdint>
#include "Combat/EnemySpawnerComponent.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "Framework/GameObject/GameObject.h"

EnemyBuilder::EnemyBuilder(EnemySpawnerComponent* spawner) : spawner_(spawner) {}

EnemyBuilder& EnemyBuilder::WithPrefab(const std::string& prefabPath) {
    prefabPath_ = prefabPath;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithCombatDuration(float duration) {
    combatDuration_ = duration;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithTargetDistance(float distance) {
    targetDistance_ = distance;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithShootInterval(float interval) {
    shootInterval_ = interval;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithBulletSpeed(float speed) {
    bulletSpeed_ = speed;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithSpeed(float speed) {
    speed_ = speed;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithBehaviorType(EnemyBehaviorType type) {
    behaviorType_ = type;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithShield(int32_t count, float radius) {
    shieldCount_ = count;
    shieldRadius_ = radius;
    return *this;
}

EnemyBuilder& EnemyBuilder::WithRailTrackingParams(Irufemi::SplineComponent* spline,
                                                   SplineFollowerComponent* playerFollower, float initialDistOffset,
                                                   float targetDistance, const Irufemi::Vector2& formationOffset) {
    spline_ = spline;
    playerFollower_ = playerFollower;
    initialDistOffset_ = initialDistOffset;
    trackingTargetDistance_ = targetDistance;
    formationOffset_ = formationOffset;
    hasTrackingParams_ = true;
    return *this;
}

Irufemi::GameObject* EnemyBuilder::Build(const Irufemi::Vector3& position, const Irufemi::Vector3& rotation,
                                         float scaleMultiplier) {
    if (!spawner_) {
        return nullptr;
    }

    // プレハブ指定があればプレハブ経由で、未指定ならデフォルト構成で敵オブジェクトを生成
    Irufemi::GameObject* enemyObj = nullptr;
    if (!prefabPath_.empty()) {
        enemyObj = spawner_->SpawnEnemyByPrefab(prefabPath_, position, rotation, scaleMultiplier);
    } else {
        enemyObj = spawner_->SpawnEnemy(position, rotation, scaleMultiplier);
    }

    if (!enemyObj) {
        return nullptr;
    }

    // 生成した敵のコンポーネントへ戦闘パラメータ・行動タイプ・レール追従・シールド設定を一括適用
    if (auto enemyComp = enemyObj->GetComponent<RailShooterEnemyComponent>()) {
        enemyComp->SetCombatDuration(combatDuration_);
        enemyComp->SetTargetDistance(targetDistance_);
        enemyComp->SetShootInterval(shootInterval_);
        enemyComp->SetBulletSpeed(bulletSpeed_);
        enemyComp->SetSpeed(speed_);

        if (behaviorType_.has_value()) {
            enemyComp->SetBehaviorType(behaviorType_.value());
        }

        // レール追従パラメータが設定されている場合のみ追従モードを有効化
        if (hasTrackingParams_ && spline_ && playerFollower_) {
            enemyComp->SetRailTrackingParams(spline_, playerFollower_, initialDistOffset_, trackingTargetDistance_,
                                             formationOffset_);
        }

        // シールド枚数指定があれば初期シールドを展開
        if (shieldCount_ > 0) {
            enemyComp->DeployShields(shieldCount_, shieldRadius_);
        }
    }

    return enemyObj;
}
