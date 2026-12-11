#include "Combat/Boss/BossComponent.h"
#include <cstdint>
#include "Combat/Boss/BossStateIdle.h"
#include "Combat/Boss/BossStateDestroyed.h"
#include "Core/Math/MathFunction.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Collider/SphereColliderComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Environment/DebrisComponent.h"
#include "Combat/EnemyBeamComponent.h"
#include "Combat/DroneManagerComponent.h"
#include "Combat/BossBulletManagerComponent.h"
#include "Combat/Boss/BossDamageVisualizerComponent.h"
#include "Combat/ScoreManagerComponent.h"
#include "Audio/SoundHelper.h"
#include "Player/TargetableComponent.h"
#include "Combat/ScoreManagerComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Pipeline/PSOManager.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include <algorithm>
#include <iostream>
#include "Core/Utility/JsonUtility.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/ContainerUtility.h"

void BossComponent::LoadStatusFromJson() {
    if (statusDataPath_.empty()) {
        return;
    }

    nlohmann::json j;
    if (!Irufemi::JsonUtility::LoadFromFile(statusDataPath_, j)) {
        Irufemi::Log::OutPutLog(std::cout, "[BossComponent] Failed to load status: " + statusDataPath_ + "\n");
        return;
    }

    if (j.contains("maxHp")) {
        maxHp_ = j["maxHp"].get<float>();
        hp_ = maxHp_;
    }
    if (j.contains("maxShieldCount")) {
        maxShieldCount_ = j["maxShieldCount"].get<int32_t>();
    }
    if (j.contains("shieldRadius")) {
        shieldRadius_ = j["shieldRadius"].get<float>();
    }
    if (j.contains("beamInterval")) {
        beamInterval_ = j["beamInterval"].get<float>();
    }
    if (j.contains("beamRange")) {
        beamRange_ = j["beamRange"].get<float>();
    }
}

BossComponent::BossComponent() {}

void BossComponent::Initialize() {
    // ボス本体は「シールド全剥離でコアが露出した状態（IsCoreExposed）」のみロックオン可能にする述語を登録
    auto targetable = gameObject_->GetComponent<TargetableComponent>();
    if (!targetable) {
        auto comp = gameObject_->AddComponent<TargetableComponent>();
        targetable = comp.get();
    }
    if (targetable) {
        targetable->SetTargetablePredicate([this]() { return IsCoreExposed(); });
    }

    LoadStatusFromJson();
    hp_ = maxHp_;
    isShieldsInitialized_ = false;

    if (gameObject_) {
        auto collider = gameObject_->GetComponent<Irufemi::SphereColliderComponent>();
        if (!collider) {
            collider = gameObject_->AddComponent<Irufemi::SphereColliderComponent>().get();
        }
        if (collider) {
            collider->SetTrigger(true);
        }
    }

    if (gameObject_) {
        beamComponent_ = gameObject_->GetComponent<EnemyBeamComponent>();
        if (!beamComponent_) {
            auto comp = gameObject_->AddComponent<EnemyBeamComponent>();
            beamComponent_ = comp.get();
            beamComponent_->Initialize();
        }

        if (!gameObject_->GetComponent<BossDamageVisualizerComponent>()) {
            gameObject_->AddComponent<BossDamageVisualizerComponent>();
        }
    }
    beamTimer_ = 0.0f;

    // ボスは単体かつフェーズごとの振る舞いが複雑なため、GoF State パターン（IBossState）で状態管理する
    ChangeState(std::make_unique<BossStateIdle>());
}

void BossComponent::Start() {
    if (!gameObject_) {
        return;
    }

    if (auto col = gameObject_->GetComponent<Irufemi::SphereColliderComponent>()) {
        col->SetDebugCategory(Irufemi::DebugCategory::Combat);
        col->SetDebugCustomColor(Irufemi::Vector4{1.0f, 0.0f, 1.0f, 1.0f});
    }

    auto scene = gameObject_->GetScene();
    if (scene) {
        // ボス撃破演出用高密度Voxelシステムの事前確保（ロード画面中に完了同期）
        if (auto engine = scene->GetEngine()) {
            if (auto voxelMgr = engine->GetVoxelParticleManager()) {
                voxelMgr->ReservePool("resources/model/BossRing/BossRing.obj", Irufemi::Vector3Int{20, 20, 20}, 4000);
            }
            if (auto dxCommon = engine->GetDirectXCommon()) {
                if (!lightningBuffer_.IsInitialized()) {
                    lightningBuffer_.Initialize(dxCommon);
                }
            }
            if (auto psoMgr = engine->GetPSOManager()) {
                psoMgr->GetPSO("BossLightning", Irufemi::BlendMode::kBlendModeNormal,
                               Irufemi::PSOManager::DepthWrite::Enable, Irufemi::PSOManager::CullMode::Back);
            }
        }

        auto container = scene->FindGameObject("BossContainer");
        if (container) {
            bossContainer_ = container;
            auto droneObj = scene->FindGameObject("BossDroneManager");
            if (droneObj) {
                droneManager_ = droneObj->GetComponent<DroneManagerComponent>();
            }
            auto bulletObj = scene->FindGameObject("BossBulletManager");
            if (bulletObj) {
                bulletManager_ = bulletObj->GetComponent<BossBulletManagerComponent>();
            }
        }

        auto managerObj = scene->FindGameObject("DebrisManager");
        if (managerObj) {
            debrisManager_ = managerObj->GetComponent<DebrisManagerComponent>();
        }
    }

    if (autoActivateOnStart_) {
        ActivateBossCombat();
    } else {
        // Waveイベント（SpawnBoss）で呼び出されるまで休眠・非表示で待機
        isCombatActive_ = false;
        gameObject_->SetActive(false);
    }
}

void BossComponent::ActivateBossCombat() {
    // ボス戦闘の開始処理（Wave終盤の遅延登場に対応）:
    // 本体の有効化、DebrisManager からのシールド展開、ドローン配備、警告バナー演出を一括起動する。
    if (isCombatActive_ || !gameObject_) {
        return;
    }
    isCombatActive_ = true;
    gameObject_->SetActive(true);

    if (auto scene = gameObject_->GetScene()) {
        if (!debrisManager_) {
            if (auto managerObj = scene->FindGameObject("DebrisManager")) {
                debrisManager_ = managerObj->GetComponent<DebrisManagerComponent>();
            }
        }
        if (!droneManager_) {
            if (auto droneObj = scene->FindGameObject("BossDroneManager")) {
                droneManager_ = droneObj->GetComponent<DroneManagerComponent>();
            }
        }
        if (!bulletManager_) {
            if (auto bulletObj = scene->FindGameObject("BossBulletManager")) {
                bulletManager_ = bulletObj->GetComponent<BossBulletManagerComponent>();
            }
        }
    }

    if (debrisManager_ && !isShieldsInitialized_) {
        auto setupDebris = [this](std::shared_ptr<Irufemi::GameObject> debrisObj) {
            auto debrisComp = debrisObj->GetComponent<DebrisComponent>();
            if (debrisComp) {
                debrisComp->SetTarget(gameObject_->shared_from_this());
                debrisComp->SetState(DebrisState::BossOrbiting);
            }
            shields_.push_back(debrisObj);
        };

        for (int32_t i = 0; i < maxShieldCount_; ++i) {
            auto debrisObj = debrisManager_->GetDebris();
            if (debrisObj) {
                setupDebris(debrisObj);
                initialShieldsSpawned_++;
            }
        }
        isShieldsInitialized_ = true;
    }

    if (droneManager_ && bulletManager_) {
        droneManager_->DeployDrones(gameObject_->shared_from_this(), initialDroneCount_, bulletManager_);
    }

    // 遅延出現（Wave終盤登場）時は警告バナーで決戦開始を演出
    if (!autoActivateOnStart_) {
        if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
            scoreMgr->TriggerCenterBanner(L"WARNING // BOSS APPROACHING",
                                          L"GRAVITY SINGULARITY DETECTED — STRIP ITS SHIELD!",
                                          {1.0f, 0.25f, 0.25f, 1.0f}, 2.4f);
        }
        // TODO: ボス出現警告専用のSEアセット（se_boss_warning.mp3 等）を用意して接続する
    }
}

void BossComponent::Update() {
    if (!gameObject_ || !isAIEnabled_) {
        return;
    }

    if (currentState_) {
        currentState_->Update(this);
    }
}

void BossComponent::OnRegisterProperties() {
    RegisterProperty("Status Data Path", &statusDataPath_);
    RegisterProperty("Beam Offset Z", &beamOffsetZ_);
    RegisterProperty("Beam Offset Y", &beamOffsetY_);
    RegisterProperty("Initial Drone Count", &initialDroneCount_);
    RegisterProperty("Auto Activate On Start", &autoActivateOnStart_);
}

std::shared_ptr<Irufemi::GameObject> BossComponent::ExtractDebris() {
    while (!shields_.empty()) {
        auto debrisWeak = shields_.back();
        shields_.pop_back();

        if (auto debris = debrisWeak.lock()) {
            auto debrisComp = debris->GetComponent<DebrisComponent>();
            if (debrisComp) {
                debrisComp->SetState(DebrisState::Idle);
                debrisComp->SetTarget(std::weak_ptr<Irufemi::GameObject>());
            }
            return debris;
        }
    }
    return nullptr;
}

void BossComponent::RemoveShield(std::shared_ptr<Irufemi::GameObject> shield) {
    // IShieldHolder 実装: プレイヤーによるシールド強奪・破壊時に管理配列から該当ガレキを除外する
    // （expired になった弱参照も同時に掃除する）
    if (!shield) {
        return;
    }
    auto it = std::remove_if(shields_.begin(), shields_.end(), [&shield](const std::weak_ptr<Irufemi::GameObject>& w) {
        auto s = w.lock();
        return !s || s == shield;
    });
    shields_.erase(it, shields_.end());
}

void BossComponent::CleanupSubEntities() {
    // ボス撃破・リセット時にドローン・シールド・弾をすべて安全回収し、シーンへの残留を防ぐ
    if (droneManager_) {
        droneManager_->RecallAllDrones();
    }
    for (auto& w : shields_) {
        if (auto debris = w.lock()) {
            if (auto debrisComp = debris->GetComponent<DebrisComponent>()) {
                debrisComp->SetState(DebrisState::Idle);
            }
        }
    }
    shields_.clear();
    if (bulletManager_) {
        bulletManager_->ClearAllBullets();
    }
}

void BossComponent::TakeDamage(float damage) {
    if (currentState_) {
        currentState_->OnTakeDamage(this, damage);
    }
}

void BossComponent::ChangeState(std::unique_ptr<IBossState> newState) {
    // GoF State パターンの状態遷移（旧ステートの Exit -> 新ステートへ差し替え -> Enter の順を保証）
    if (currentState_) {
        currentState_->Exit(this);
    }
    currentState_ = std::move(newState);
    if (currentState_) {
        currentState_->Enter(this);
    }
}

void BossComponent::NotifyDamageTaken(float damage) {
    // コールバック実行中にリスナー自身が解除（Remove）されてもイテレータ破壊しないようコピーしてから通知する
    auto listenersCopy = onDamageTakenListeners_;
    for (const auto& entry : listenersCopy) {
        if (entry.callback) {
            entry.callback(damage);
        }
    }
}

bool BossComponent::RemoveOnDamageTakenListener(ListenerId id) {
    auto it = std::remove_if(onDamageTakenListeners_.begin(), onDamageTakenListeners_.end(),
                             [id](const DamageTakenListenerEntry& entry) { return entry.id == id; });
    if (it != onDamageTakenListeners_.end()) {
        onDamageTakenListeners_.erase(it, onDamageTakenListeners_.end());
        return true;
    }
    return false;
}

void BossComponent::NotifyBossDied() {
    // 通知中のリスナー登録解除によるイテレータ破壊を防ぐためコピーに対して発火する
    auto listenersCopy = onBossDiedListeners_;
    for (const auto& entry : listenersCopy) {
        if (entry.callback) {
            entry.callback();
        }
    }
}

bool BossComponent::RemoveOnBossDiedListener(ListenerId id) {
    auto it = std::remove_if(onBossDiedListeners_.begin(), onBossDiedListeners_.end(),
                             [id](const BossDiedListenerEntry& entry) { return entry.id == id; });
    if (it != onBossDiedListeners_.end()) {
        onBossDiedListeners_.erase(it, onBossDiedListeners_.end());
        return true;
    }
    return false;
}

void BossComponent::NotifyDeathSequenceFinished() {
    if (onDeathSequenceFinished_) {
        onDeathSequenceFinished_();
    }
}

void BossComponent::UpdateBeamAttack(float deltaTime) {
    if (!beamComponent_ || !gameObject_) {
        return;
    }

    if (!beamComponent_->IsActive()) {
        beamTimer_ += deltaTime;
        if (beamTimer_ >= beamInterval_) {
            beamTimer_ = 0.0f;

            if (auto myTrans = GetTransform()) {
                // ボスの前面（プレイヤー側＝ローカル -Z方向）および口元（ローカルY）のオフセット
                Irufemi::Vector3 localMuzzle = {0.0f, beamOffsetY_, -beamOffsetZ_};
                Irufemi::Vector3 startPos = Irufemi::Math::Transform(localMuzzle, myTrans->GetWorldMatrix());

                Irufemi::Vector3 forward = -myTrans->GetWorldForward();
                Irufemi::Vector3 targetPos = Irufemi::Math::Add(startPos, Irufemi::Math::Multiply(beamRange_, forward));
                beamComponent_->Fire(startPos, targetPos);
            }
        }
    }
}

void BossComponent::ApplyCoreDamage(float damage) {
    hp_ -= damage;

    std::string dmgLog = "Boss took damage! HP: " + std::to_string(hp_) + "\n";
    Irufemi::Log::OutPutLog(std::cout, dmgLog);

    NotifyDamageTaken(damage);

    if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
        scoreMgr->NotifyBossCoreDamaged(damage);
    }

    if (hp_ <= 0.0f) {
        hp_ = 0.0f;
        ChangeState(std::make_unique<BossStateDestroyed>());
    }
}

void BossComponent::SpawnDebrisCluster(int32_t count, float radius) {
    if (debrisManager_ && gameObject_) {
        Irufemi::Vector3 bossPos = gameObject_->GetTransform()->GetWorldPosition();
        debrisManager_->SpawnDebrisCluster(bossPos, count, radius);
    }
}
