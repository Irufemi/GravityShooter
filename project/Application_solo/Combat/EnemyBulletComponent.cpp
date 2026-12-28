#include "Combat/EnemyBulletComponent.h"
#include <cstdint>
#include "Combat/EnemyBulletManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "Environment/DebrisComponent.h"
#include "Framework/Component/Collider/ColliderComponent.h"
#include "Physics/CollisionManager.h"
#include "Effects/EffectManagerComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/BaseScene.h"
#include "Combat/ScoreManagerComponent.h"

void EnemyBulletComponent::Initialize() {
    lifeTimer_ = 0.0f;
}

void EnemyBulletComponent::Launch(const Irufemi::Vector3& direction, float speed, int32_t damage) {
    // 発射方向と弾速から移動ベクトルを算出し、寿命タイマーをリセット
    velocity_ = {direction.x * speed, direction.y * speed, direction.z * speed};
    damage_ = damage;
    lifeTimer_ = 0.0f;
}

void EnemyBulletComponent::ResetForPool() {
    velocity_ = {0.0f, 0.0f, 0.0f};
    damage_ = 10;
    lifeTimer_ = 0.0f;
}

void EnemyBulletComponent::Deactivate() {
    // マネージャー管理下ならプールへ返却し、単独生成時のみオブジェクトを破棄
    if (manager_) {
        manager_->ReturnBullet(this);
    } else if (gameObject_) {
        gameObject_->Destroy();
    }
}

void EnemyBulletComponent::Update() {
    if (!gameObject_) {
        return;
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    float dt = engine->GetGameDeltaTime();
    if (dt <= 0.0f) {
        return;
    }

    // 寿命タイマーを加算し、最大生存時間を超えたら自動回収
    lifeTimer_ += dt;
    if (lifeTimer_ >= maxLifeTime_) {
        Deactivate();
        return;
    }

    // 速度ベクトルに沿ってワールド座標を更新
    if (auto transform = GetTransform()) {
        Irufemi::Vector3 pos = transform->GetWorldPosition();
        pos.x += velocity_.x * dt;
        pos.y += velocity_.y * dt;
        pos.z += velocity_.z * dt;
        transform->SetWorldPosition(pos);
    }
}

void EnemyBulletComponent::OnCollisionEnter(Irufemi::GameObject* other) {
    if (!other || !gameObject_) {
        return;
    }

    // 着弾エフェクト再生用ヘルパー（シングルトン優先、未取得時はシーン検索でフォールバック）
    auto playBulletImpact = [this]() {
        if (auto transform = GetTransform()) {
            if (auto effectMgr = EffectManagerComponent::GetInstance()) {
                effectMgr->PlayEffect("debris_dust_effect", transform->GetWorldPosition());
            } else {
                auto effectGo = effectManagerObj_.lock();
                if (!effectGo) {
                    if (auto scene = gameObject_->GetScene()) {
                        effectGo = scene->FindGameObject("EffectManager");
                        effectManagerObj_ = effectGo;
                    }
                }
                if (effectGo) {
                    if (auto effectMgrFallback = effectGo->GetComponent<EffectManagerComponent>()) {
                        effectMgrFallback->PlayEffect("debris_dust_effect", transform->GetWorldPosition());
                    }
                }
            }
        }
    };

    // 1. 自機オービットガレキ（シールド）との接触判定
    if (auto debris = other->GetComponent<DebrisComponent>()) {
        if (debris->GetState() == DebrisState::Orbiting) {
            playBulletImpact();
            if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
                scoreMgr->NotifyBulletBlocked();
            }
            Deactivate();
            return;
        }
    }

    // 2. 無敵時間中の弾消費（素通りの防止）
    if (auto health = other->GetComponent<PlayerHealthComponent>()) {
        if (!health->IsInvincible()) {
            health->TakeDamage(damage_);
        }
        // 無敵時間中であっても弾は機体表面で着弾・消滅（幽霊素通りを防止）
        playBulletImpact();
        Deactivate();
        return;
    }

    // 3. 環境遮蔽（壁や障害物への着弾消滅）
    if (auto collider = other->GetComponent<Irufemi::ColliderComponent>()) {
        if (auto engine = GetEngine()) {
            if (auto cm = engine->GetCollisionManager()) {
                uint32_t envMask = cm->GetLayerMask("Environment");
                if ((collider->GetLayer() & envMask) != 0) {
                    playBulletImpact();
                    Deactivate();
                    return;
                }
            }
        }
    }
}
