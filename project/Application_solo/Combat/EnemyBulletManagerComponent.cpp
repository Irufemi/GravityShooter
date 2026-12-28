#include "Combat/EnemyBulletManagerComponent.h"
#include <cstdint>
#include "Combat/EnemyBulletComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/MeshRendererComponent.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Physics/CollisionManager.h"
#include "Resource/Model/ModelManager.h"
#include "Core/System/IrufemiEngine.h"
#include <algorithm>

EnemyBulletManagerComponent::EnemyBulletManagerComponent() = default;

void EnemyBulletManagerComponent::RegisterAsSceneInstance() {
    if (gameObject_ && !gameObject_->IsDestroyed() && gameObject_->GetScene()) {
        instanceObj_ = gameObject_->weak_from_this();
    }
}

void EnemyBulletManagerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Max Bullets", &maxBullets_);
    RegisterProperty("Bullet Model Path", &bulletModelPath_);
}

void EnemyBulletManagerComponent::Initialize() {
    // Editモード中（シーン編集時）の不要なプール生成を防止するため、Initializeではプレウォームを行わない
    RegisterAsSceneInstance();
}

void EnemyBulletManagerComponent::Start() {
    RegisterAsSceneInstance();
    WarmupPool();
}

void EnemyBulletManagerComponent::OnSetScene(Irufemi::BaseScene* scene) {
    if (scene) {
        RegisterAsSceneInstance();
    } else if (auto current = instanceObj_.lock(); current && current.get() == gameObject_) {
        instanceObj_.reset();
    }
}

void EnemyBulletManagerComponent::OnDestroy() {
    if (auto current = instanceObj_.lock(); current && current.get() == gameObject_) {
        instanceObj_.reset();
    }
    if (bulletModelHandle_.IsValid()) {
        if (auto engine = GetEngine()) {
            if (auto mm = engine->GetObjModelManager()) {
                mm->ReleaseModel(bulletModelHandle_);
            }
        }
        bulletModelHandle_ = {};
    }
    bulletPool_.reset();
}

EnemyBulletManagerComponent* EnemyBulletManagerComponent::GetInstance() {
    if (auto obj = instanceObj_.lock(); obj && !obj->IsDestroyed() && obj->GetScene()) {
        return obj->GetComponent<EnemyBulletManagerComponent>();
    }
    return nullptr;
}

EnemyBulletManagerComponent* EnemyBulletManagerComponent::GetOrCreate(Irufemi::BaseScene* scene) {
    if (!scene) {
        return GetInstance();
    }

    if (auto obj = instanceObj_.lock(); obj && !obj->IsDestroyed() && obj->GetScene() == scene) {
        if (auto mgr = obj->GetComponent<EnemyBulletManagerComponent>()) {
            return mgr;
        }
    }

    if (auto obj = scene->FindGameObject("EnemyBulletManager")) {
        if (auto mgr = obj->GetComponent<EnemyBulletManagerComponent>()) {
            instanceObj_ = obj;
            return mgr;
        }
    }

    // シーン上に存在しない場合は自動プロビジョニング
    auto managerObj = std::make_shared<Irufemi::GameObject>("EnemyBulletManager");
    managerObj->SetIsSerializable(false);
    auto mgr = managerObj->AddComponent<EnemyBulletManagerComponent>();
    scene->AddGameObject(managerObj);
    mgr->Initialize();
    mgr->WarmupPool(); // ロード画面中に弾丸モデルと64個のプールを即座に事前確保
    instanceObj_ = managerObj;
    return mgr.get();
}

void EnemyBulletManagerComponent::WarmupPool() {
    if (isWarmedUp_ || !gameObject_) {
        return;
    }

    auto initialScene = gameObject_->GetScene();
    if (!initialScene) {
        return;
    }

    // ObjectPool の遅延生成（initialPrewarm = 0）運用でも、モデルだけはロード画面中に非同期先行ロードしておく
    if (!bulletModelPath_.empty() && !bulletModelHandle_.IsValid()) {
        if (auto engine = GetEngine()) {
            if (auto mm = engine->GetObjModelManager()) {
                bulletModelHandle_ = mm->LoadModel(bulletModelPath_);
            }
        }
    }

    const int32_t safeMaxBullets = (std::max)(1, maxBullets_);
    // ラムダ式内では scene ポインタをキャプチャせず、gameObject_ から最新の有効なシーンを取得する（ダングリング防止）
    bulletPool_ = std::make_unique<Irufemi::ObjectPool<Irufemi::GameObject>>(safeMaxBullets, [this]() {
        auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
        if (!scene) {
            return std::make_shared<Irufemi::GameObject>("EnemyBullet");
        }

        auto bullet = std::make_shared<Irufemi::GameObject>("EnemyBullet");
        bullet->SetIsSerializable(false);
        bullet->SetHideInHierarchy(true); // エディタのヒエラルキーを汚染しないよう非表示設定

        // レンダラー設定
        auto meshRenderer = bullet->AddComponent<Irufemi::MeshRendererComponent>();
        meshRenderer->LoadModel(bulletModelPath_);
        meshRenderer->Initialize();

        // コライダー設定
        auto collider = bullet->AddComponent<Irufemi::SphereColliderComponent>();
        collider->Initialize();
        collider->SetTrigger(true);
        collider->SetLocalRadius(0.4f);

        if (auto engine = GetEngine()) {
            if (auto cm = engine->GetCollisionManager()) {
                collider->SetLayer(cm->GetLayerMask("Enemy"));
                uint32_t maskPlayer = cm->GetLayerMask("Player");
                uint32_t maskDebrisPlayer = cm->GetLayerMask("Debris_Player");
                uint32_t maskEnvironment = cm->GetLayerMask("Environment");
                // 自機シールドおよび建造物との衝突判定を有効化
                collider->SetMask(maskPlayer | maskDebrisPlayer | maskEnvironment);
            }
        }

        // 弾ロジック設定
        auto bulletComp = bullet->AddComponent<EnemyBulletComponent>();
        bulletComp->Initialize();
        bulletComp->SetManager(this);
        if (auto effectGo = scene->FindGameObject("EffectManager")) {
            bulletComp->SetEffectManagerObj(effectGo);
        }

        // マネージャーの子オブジェクトとして登録し、非アクティブにして待機（ルート直置きを解消）
        gameObject_->AddChild(bullet);
        bullet->SetIsActive(false);

        return bullet;
    });

    isWarmedUp_ = true;

    // ロード画面のフレーム予算内（StepPriming）で初回戦闘分の弾丸を1体ずつ時分割プリウォームし、
    // 戦闘中の初回射撃時 Instantiate をゼロ化
    constexpr size_t kInitialBulletPrewarmCount = 16;
    const size_t targetCount = (std::min)(static_cast<size_t>(safeMaxBullets), kInitialBulletPrewarmCount);
    auto remaining = std::make_shared<size_t>(targetCount);
    std::weak_ptr<Irufemi::GameObject> weakSelf = gameObject_->weak_from_this();
    initialScene->EnqueuePrimingTask([weakSelf, remaining]() -> bool {
        auto owner = weakSelf.lock();
        if (!owner || owner->IsDestroyed()) {
            return true;
        }
        auto* mgr = owner->GetComponent<EnemyBulletManagerComponent>();
        if (!mgr || !mgr->bulletPool_ || *remaining == 0) {
            return true;
        }
        size_t generated = mgr->bulletPool_->Prewarm(1);
        if (generated == 0 || *remaining <= generated) {
            *remaining = 0;
            return true;
        }
        *remaining -= generated;
        return false;
    });
}

Irufemi::GameObject* EnemyBulletManagerComponent::FireBullet(const Irufemi::Vector3& origin,
                                                             const Irufemi::Vector3& direction, float speed,
                                                             int32_t damage, float scale) {
    if (!isWarmedUp_) {
        WarmupPool();
    }
    if (!bulletPool_) {
        return nullptr;
    }

    auto handle = bulletPool_->Acquire();
    if (!handle.IsValid()) {
        return nullptr; // プール枯渇時は安全にスキップ
    }

    auto bullet = bulletPool_->Resolve(handle);
    if (!bullet) {
        return nullptr;
    }

    // トランスフォームとコライダーの設定
    if (auto transform = bullet->GetTransform()) {
        transform->SetWorldPosition(origin);
        transform->SetScale({scale, scale, scale});
    }

    if (auto collider = bullet->GetComponent<Irufemi::SphereColliderComponent>()) {
        // Transform のスケールがそのままワールド半径倍率になるため、ローカル半径は 1.0f に固定する
        collider->SetLocalRadius(1.0f);
    }

    if (auto bulletComp = bullet->GetComponent<EnemyBulletComponent>()) {
        bulletComp->SetManager(this);
        bulletComp->SetPoolHandle(handle); // O(1) 返却用ハンドルを弾自身に保持
        bulletComp->Launch(direction, speed, damage);
    }

    bullet->SetIsActive(true);
    return bullet.get();
}

void EnemyBulletManagerComponent::ReturnBullet(EnemyBulletComponent* bulletComp) {
    if (!bulletComp || !bulletPool_) {
        return;
    }

    // ResetForPool() でハンドル状態が変更されても確実に返却できるよう先に退避する
    const auto handle = bulletComp->GetPoolHandle();
    bulletComp->ResetForPool();

    if (auto bulletGo = bulletComp->GetGameObject()) {
        bulletGo->SetIsActive(false);
    }

    // ハッシュマップ検索なしで O(1) 即時返却
    bulletPool_->Release(handle);
}

void EnemyBulletManagerComponent::ReturnBullet(Irufemi::GameObject* bullet) {
    if (!bullet) {
        return;
    }
    ReturnBullet(bullet->GetComponent<EnemyBulletComponent>());
}

void EnemyBulletManagerComponent::AbsorbAndClearAllBullets() {
    if (!bulletPool_) {
        return;
    }
    bulletPool_->ForEach([this](const std::shared_ptr<Irufemi::GameObject>& bullet) {
        if (bullet && bullet->GetIsActive()) {
            ReturnBullet(bullet.get());
        }
    });
}
