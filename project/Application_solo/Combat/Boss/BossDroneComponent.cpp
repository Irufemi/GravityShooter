#include "Combat/Boss/BossDroneComponent.h"
#include "Combat/ScoreManagerComponent.h"
#include "Effects/EffectManagerComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Player/TargetableComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"

void BossDroneComponent::Initialize() {
    if (!gameObject_) {
        return;
    }

    // ロックオン対象コンポーネントを確実に確保
    auto targetable = gameObject_->GetComponent<TargetableComponent>();
    if (!targetable) {
        auto comp = gameObject_->AddComponent<TargetableComponent>();
        targetable = comp.get();
    }
    if (targetable) {
        targetable->SetTargetType(TargetType::Enemy);
    }

    // 投擲ガレキとの接触判定がすり抜けないようトリガー設定を保証
    if (auto collider = gameObject_->GetComponent<Irufemi::SphereColliderComponent>()) {
        collider->SetTrigger(true);
    }
}

void BossDroneComponent::OnEnable() {
    hp_ = maxHp_;
    isDead_ = false;
}

void BossDroneComponent::OnRegisterProperties() {
    RegisterProperty("Max HP", &maxHp_);
    RegisterProperty("Drop Debris Count", &dropDebrisCount_);
    RegisterProperty("Score Points", &scorePoints_);
}

void BossDroneComponent::TakeDamage(float damage) {
    if (isDead_ || !gameObject_ || !gameObject_->GetIsActive()) {
        return;
    }

    hp_ -= damage;
    if (hp_ > 0.0f) {
        return;
    }

    isDead_ = true;

    Irufemi::Vector3 deadPos{0.0f, 0.0f, 0.0f};
    if (auto transform = gameObject_->GetTransform()) {
        deadPos = transform->GetWorldPosition();
    }

    // 自機手前方向への確定ガレキバーストドロップ（ボス戦中の弾切れ防止＆攻撃的リソース循環）
    if (auto scene = gameObject_->GetScene()) {
        if (dropDebrisCount_ > 0) {
            Irufemi::Vector3 playerPos = deadPos;
            if (auto playerObj = scene->FindGameObject("Player")) {
                if (auto pt = playerObj->GetTransform()) {
                    playerPos = pt->GetWorldPosition();
                }
            }
            if (auto dmObj = scene->FindGameObject("DebrisManager")) {
                if (auto debrisMgr = dmObj->GetComponent<DebrisManagerComponent>()) {
                    constexpr float kDropSpread = 2.8f;
                    constexpr float kDropSpeed = 12.0f;
                    debrisMgr->SpawnDebrisBurst(deadPos, playerPos, dropDebrisCount_, kDropSpread, kDropSpeed);
                }
            }
        }
    }

    // 撃破爆発エフェクト再生
    if (auto effectMgr = EffectManagerComponent::GetInstance()) {
        effectMgr->PlayEffect("EnemyExplosion", deadPos);
    }

    // スコア＆マルチキル通知
    if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
        scoreMgr->NotifyEnemyKilled(scorePoints_);
    }

    // 非アクティブ化することで DroneManagerComponent::Update() 側が自動でプールへ返却・描画除外する
    gameObject_->SetIsActive(false);
}
