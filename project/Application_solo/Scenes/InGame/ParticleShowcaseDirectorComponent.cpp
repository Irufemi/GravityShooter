#include "Scenes/InGame/ParticleShowcaseDirectorComponent.h"
#include <cstdint>
#include "Core/System/IrufemiEngine.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "RailMechanics/SplineFollowerComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Player/PlayerHealthComponent.h"
#include "Player/PlayerTargetingComponent.h"
#include "Player/PlayerDamageVisualizerComponent.h"
#include "Player/PlayerThrusterVisualizerComponent.h"
#include "Environment/DebrisManagerComponent.h"
#include "Combat/EnemySpawnerComponent.h"
#include "Level/EnemyBuilder.h"
#include "Combat/Boss/BossComponent.h"
#include "RailMechanics/RailShooterEnemyComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Core/AttractDemoManager.h"
#include "Combat/EnemyBulletManagerComponent.h"
#include <algorithm>

namespace {

using Timing = ParticleShowcaseDirectorComponent::Timing;

bool IsAliveOwner(const std::weak_ptr<Irufemi::GameObject>& weakObj) {
    auto obj = weakObj.lock();
    return obj && !obj->IsDestroyed();
}

/**
 * @class ShowcaseStateFinished
 * @brief パーティクル実演デモの全シーケンス完了後の終了待機ステート
 */
class ShowcaseStateFinished final : public IParticleShowcaseState {
public:
    void Enter(ParticleShowcaseDirectorComponent* /*director*/) override {}
    void Update(ParticleShowcaseDirectorComponent* /*director*/, float /*dt*/) override {}
    void Exit(ParticleShowcaseDirectorComponent* /*director*/) override {}
};

// === [Phase 5] クライマックス（クリア周: ボス出現・対峙・連鎖大爆散 / 敗北周: 自機特異点大爆散） ===
class ShowcaseStateClimaxSequence final : public IParticleShowcaseState {
public:
    void Enter(ParticleShowcaseDirectorComponent* director) override {
        bossEncounterTimer_ = 0.0f;
        hasPulledBossDebris_ = false;
        hasThrownBossDebris_ = false;

        if (!director) {
            return;
        }
        if (director->IsClearShowcase()) {
            // 1. ボス威風堂々たる出現・対峙 (ガレキ回収はまだ行わずボスの巨大感をしっかり見せる)
            if (auto boss = director->GetBossObject()) {
                boss->SetActive(true);
            }
        } else {
            // ゲームオーバー実演：被弾フィードバック -> 自機撃破演出
            if (auto* damageVis = director->GetDamageVisualizerComponent()) {
                damageVis->TriggerDamageFlash();
                damageVis->TriggerCameraShake();
                damageVis->TriggerScreenEffect();
            }
            if (auto* health = director->GetHealthComponent()) {
                health->SetGodMode(false);
                health->TakeDamage(99999);
            }
            director->ChangeState(std::make_unique<ShowcaseStateFinished>());
        }
    }

    void Update(ParticleShowcaseDirectorComponent* director, float dt) override {
        if (!director || !director->IsClearShowcase()) {
            return;
        }
        bossEncounterTimer_ += dt;

        // 2. 対峙後、自機が瓦礫を引き寄せ
        if (bossEncounterTimer_ >= Timing::kBossPullDebrisTime && !hasPulledBossDebris_) {
            hasPulledBossDebris_ = true;
            if (auto* debrisMgr = director->GetDebrisManager()) {
                debrisMgr->SpawnDebrisInFrontOfPlayer(4);
            }
            director->PullDebrisToCount(2);
        }

        // 3. ボスコアへ向けて投擲
        if (bossEncounterTimer_ >= Timing::kBossThrowDebrisTime && !hasThrownBossDebris_) {
            hasThrownBossDebris_ = true;
            if (auto boss = director->GetBossObject()) {
                if (auto* targeting = director->GetTargetingComponent()) {
                    targeting->AddExplicitTarget(boss);
                }
                if (auto* gravity = director->GetGravityComponent()) {
                    gravity->ExecuteThrowAction();
                }
            }
        }

        // 4. ボスコア直撃（4段連鎖爆発・4,000ボクセル全方位飛散を発火）
        if (bossEncounterTimer_ >= Timing::kBossCoreDamageTime) {
            if (auto* bossComp = director->GetBossComponent(); bossComp && bossComp->GetHp() > 0.0f) {
                bossComp->ApplyCoreDamage(99999.0f);
                director->ChangeState(std::make_unique<ShowcaseStateFinished>());
            }
        }
    }

    void Exit(ParticleShowcaseDirectorComponent* /*director*/) override {}

private:
    float bossEncounterTimer_ = 0.0f;
    bool hasPulledBossDebris_ = false;
    bool hasThrownBossDebris_ = false;
};

// === [Phase 4] Wave 2: 狙撃メカ出現・敵弾ガレキシールド受け止め防御実演 ===
class ShowcaseStateShieldDefense final : public IParticleShowcaseState {
public:
    void Enter(ParticleShowcaseDirectorComponent* director) override {
        phaseTimer_ = 0.0f;
        enemyDiedTimer_ = 0.0f;
        hasTriggeredCounterThrow_ = false;
        hasEnemyDied_ = false;

        if (!director) {
            return;
        }
        // ガレキを再補充してシールド展開
        if (auto* debrisMgr = director->GetDebrisManager()) {
            debrisMgr->SpawnDebrisInFrontOfPlayer(4);
        }
        director->PullDebrisToCount(2); // シールド防御用ガレキ補充
        director->ClearDemoEnemies();
        // 正面に射撃スナイパーメカをスポーン
        director->SpawnDemonstrationEnemy("resources/prefabs/Enemy_SniperArtillery.json", 28.0f, {0.0f, 0.0f}, true);
    }

    void Update(ParticleShowcaseDirectorComponent* director, float dt) override {
        if (!director) {
            return;
        }
        phaseTimer_ += dt;

        // 敵弾を受け止めさせた後、反撃投擲
        if (phaseTimer_ >= Timing::kShieldDefenseCounterTime && !hasTriggeredCounterThrow_) {
            hasTriggeredCounterThrow_ = true;
            const auto& enemies = director->GetDemoEnemies();
            if (!enemies.empty()) {
                if (auto sniper = enemies[0].lock()) {
                    if (auto* targeting = director->GetTargetingComponent()) {
                        targeting->AddExplicitTarget(sniper);
                    }
                    if (auto* gravity = director->GetGravityComponent()) {
                        gravity->ExecuteThrowAction();
                    }
                }
            }
        }

        // 反撃投擲後、スナイパー撃破を検知してアフターグロー待機時間を計測
        if (hasTriggeredCounterThrow_ && director->AreAllDemoEnemiesDestroyed() && !hasEnemyDied_) {
            hasEnemyDied_ = true;
            enemyDiedTimer_ = 0.0f;
        }
        if (hasEnemyDied_) {
            enemyDiedTimer_ += dt;
        }

        // 撃破からじっくり演出を見せてから、次のクライマックス（ボス出現）へ遷移（フェイルセーフ付き）
        if ((hasEnemyDied_ && enemyDiedTimer_ >= Timing::kShieldAfterglowDuration) ||
            phaseTimer_ >= Timing::kShieldFailsafeTimeout) {
            director->ChangeState(std::make_unique<ShowcaseStateClimaxSequence>());
        }
    }

    void Exit(ParticleShowcaseDirectorComponent* /*director*/) override {}

private:
    float phaseTimer_ = 0.0f;
    float enemyDiedTimer_ = 0.0f;
    bool hasTriggeredCounterThrow_ = false;
    bool hasEnemyDied_ = false;
};

// === [Phase 3] ガレキ連続投擲・重力光条トレイル・2機連続3D Voxel破砕 ===
class ShowcaseStateThrowAndShatter final : public IParticleShowcaseState {
public:
    void Enter(ParticleShowcaseDirectorComponent* director) override {
        phaseTimer_ = 0.0f;
        enemyDiedTimer_ = 0.0f;
        hasEnemyDied_ = false;

        if (director) {
            if (auto* gravity = director->GetGravityComponent()) {
                gravity->ExecuteThrowAction();
            }
        }
    }

    void Update(ParticleShowcaseDirectorComponent* director, float dt) override {
        if (!director) {
            return;
        }
        phaseTimer_ += dt;

        // 敵全滅を検知後、Voxel破砕・電磁紫煙・残骸ガレキ飛翔を邪魔なく鑑賞させるアフターグロー待機時間を計測
        if (phaseTimer_ >= Timing::kMinShatterDetectTime && director->AreAllDemoEnemiesDestroyed() && !hasEnemyDied_) {
            hasEnemyDied_ = true;
            enemyDiedTimer_ = 0.0f;
        }
        if (hasEnemyDied_) {
            enemyDiedTimer_ += dt;
        }

        // 撃破からじっくり演出を見せてから、次のシールド防御フェーズへ遷移（フェイルセーフ付き）
        if ((hasEnemyDied_ && enemyDiedTimer_ >= Timing::kShatterAfterglowDuration) ||
            phaseTimer_ >= Timing::kShatterFailsafeTimeout) {
            director->ChangeState(std::make_unique<ShowcaseStateShieldDefense>());
        }
    }

    void Exit(ParticleShowcaseDirectorComponent* /*director*/) override {}

private:
    float phaseTimer_ = 0.0f;
    float enemyDiedTimer_ = 0.0f;
    bool hasEnemyDied_ = false;
};

// === [Phase 2] Wave 1: 通常雑魚敵（重力ゴーレム）2機編隊アプローチ＆マルチロックオン ===
class ShowcaseStateLockonEnemy final : public IParticleShowcaseState {
public:
    void Enter(ParticleShowcaseDirectorComponent* director) override {
        phaseTimer_ = 0.0f;
        if (!director) {
            return;
        }
        director->ClearDemoEnemies();
        // 左右にオフセットした重力ゴーレム2機をスポーン（本編標準雑魚敵・迫力ある大型ボクセル破砕実演）
        director->SpawnDemonstrationEnemy("resources/prefabs/Enemy_GravityGolem.json", 30.0f, {-6.5f, 1.5f}, false);
        director->SpawnDemonstrationEnemy("resources/prefabs/Enemy_GravityGolem.json", 30.0f, {6.5f, 1.5f}, false);

        if (auto* targeting = director->GetTargetingComponent()) {
            for (const auto& w : director->GetDemoEnemies()) {
                if (auto enemy = w.lock()) {
                    targeting->AddExplicitTarget(enemy);
                }
            }
        }
    }

    void Update(ParticleShowcaseDirectorComponent* director, float dt) override {
        phaseTimer_ += dt;
        if (phaseTimer_ >= Timing::kLockonDuration) {
            director->ChangeState(std::make_unique<ShowcaseStateThrowAndShatter>());
        }
    }

    void Exit(ParticleShowcaseDirectorComponent* /*director*/) override {}

private:
    float phaseTimer_ = 0.0f;
};

// === [Phase 1] ガレキ引き寄せ＆エレクトリックシアンオーラ点灯 ===
class ShowcaseStatePullDebris final : public IParticleShowcaseState {
public:
    void Enter(ParticleShowcaseDirectorComponent* director) override {
        phaseTimer_ = 0.0f;
        if (!director) {
            return;
        }
        if (auto* debrisMgr = director->GetDebrisManager()) {
            debrisMgr->SpawnDebrisInFrontOfPlayer(4);
        }
        director->PullDebrisToCount(2); // 敵2機分（2個）確実に引き寄せてオービット保持
    }

    void Update(ParticleShowcaseDirectorComponent* director, float dt) override {
        phaseTimer_ += dt;
        if (phaseTimer_ >= Timing::kPullDebrisDuration) {
            director->ChangeState(std::make_unique<ShowcaseStateLockonEnemy>());
        }
    }

    void Exit(ParticleShowcaseDirectorComponent* /*director*/) override {}

private:
    float phaseTimer_ = 0.0f;
};

// === [Phase 0] スラスター推進実演 ===
class ShowcaseStateIntroBoost final : public IParticleShowcaseState {
public:
    void Enter(ParticleShowcaseDirectorComponent* /*director*/) override {
        phaseTimer_ = 0.0f;
    }

    void Update(ParticleShowcaseDirectorComponent* director, float dt) override {
        phaseTimer_ += dt;
        if (phaseTimer_ >= Timing::kIntroBoostDuration) {
            director->ChangeState(std::make_unique<ShowcaseStatePullDebris>());
        }
    }

    void Exit(ParticleShowcaseDirectorComponent* /*director*/) override {}

private:
    float phaseTimer_ = 0.0f;
};

} // namespace

void ParticleShowcaseDirectorComponent::Initialize() {
    isClearShowcase_ = AttractDemoManager::IsParticleShowcaseTargetClear();
    timeline_ = 0.0f;
    currentState_.reset();
    demoEnemies_.clear();
}

void ParticleShowcaseDirectorComponent::Start() {
    CacheReferences();

    // ボス本体およびドローン群をシーン開始時に完全休眠（雑魚敵演出の邪魔を一切排除）
    if (auto boss = bossObj_.lock()) {
        if (bossComp_) {
            bossComp_->CleanupSubEntities();
        }
        boss->SetActive(false);
    }

    // クリア周の場合は道中での不慮の撃墜を避けるためゴッドモード保護
    if (healthComp_) {
        healthComp_->SetGodMode(isClearShowcase_);
    }

    // デモ開始時に自機スラスターを全開にしてダイナミックな推進を演出
    if (auto player = playerObj_.lock()) {
        if (auto thruster = player->GetComponent<PlayerThrusterVisualizerComponent>()) {
            thruster->SetThrusterActive(true);
            thruster->SetTargetScaleZ(1.5f);
        }
    }

    ChangeState(std::make_unique<ShowcaseStateIntroBoost>());
}

void ParticleShowcaseDirectorComponent::ChangeState(std::unique_ptr<IParticleShowcaseState> newState) {
    if (currentState_) {
        currentState_->Exit(this);
    }
    currentState_ = std::move(newState);
    if (currentState_) {
        currentState_->Enter(this);
    }
}

GravityPlayerComponent* ParticleShowcaseDirectorComponent::GetGravityComponent() const {
    return IsAliveOwner(playerObj_) ? gravityComp_ : nullptr;
}

PlayerHealthComponent* ParticleShowcaseDirectorComponent::GetHealthComponent() const {
    return IsAliveOwner(playerObj_) ? healthComp_ : nullptr;
}

PlayerTargetingComponent* ParticleShowcaseDirectorComponent::GetTargetingComponent() const {
    return IsAliveOwner(playerObj_) ? targetingComp_ : nullptr;
}

PlayerDamageVisualizerComponent* ParticleShowcaseDirectorComponent::GetDamageVisualizerComponent() const {
    return IsAliveOwner(playerObj_) ? damageVisComp_ : nullptr;
}

DebrisManagerComponent* ParticleShowcaseDirectorComponent::GetDebrisManager() const {
    return IsAliveOwner(debrisMgrObj_) ? debrisMgr_ : nullptr;
}

BossComponent* ParticleShowcaseDirectorComponent::GetBossComponent() const {
    return IsAliveOwner(bossObj_) ? bossComp_ : nullptr;
}

void ParticleShowcaseDirectorComponent::CacheReferences() {
    auto scene = gameObject_ ? gameObject_->GetScene() : nullptr;
    if (!scene) {
        return;
    }

    if (auto player = scene->FindGameObject("Player")) {
        playerObj_ = player;
        gravityComp_ = player->GetComponent<GravityPlayerComponent>();
        healthComp_ = player->GetComponent<PlayerHealthComponent>();
        targetingComp_ = player->GetComponent<PlayerTargetingComponent>();
        damageVisComp_ = player->GetComponent<PlayerDamageVisualizerComponent>();
    }

    if (auto pathObj = scene->FindGameObject("PathManager")) {
        pathMgrObj_ = pathObj;
        splineComp_ = pathObj->GetComponent<Irufemi::SplineComponent>();
    }

    if (auto cartObj = scene->FindGameObject("PlayerCart")) {
        playerCartObj_ = cartObj;
        playerFollowerComp_ = cartObj->GetComponent<SplineFollowerComponent>();
    }

    if (auto debrisObj = scene->FindGameObject("DebrisManager")) {
        debrisMgrObj_ = debrisObj;
        debrisMgr_ = debrisObj->GetComponent<DebrisManagerComponent>();
    }

    if (auto spawnerObj = scene->FindGameObject("EnemySpawner")) {
        enemySpawnerObj_ = spawnerObj;
        enemySpawner_ = spawnerObj->GetComponent<EnemySpawnerComponent>();
    }

    if (auto bossObj = scene->FindGameObject("Boss")) {
        bossObj_ = bossObj;
        bossComp_ = bossObj->GetComponent<BossComponent>();
    }
}

void ParticleShowcaseDirectorComponent::ValidateCachedReferences() {
    if (!IsAliveOwner(playerObj_)) {
        gravityComp_ = nullptr;
        healthComp_ = nullptr;
        targetingComp_ = nullptr;
        damageVisComp_ = nullptr;
    }
    if (!IsAliveOwner(pathMgrObj_)) {
        splineComp_ = nullptr;
    }
    if (!IsAliveOwner(playerCartObj_)) {
        playerFollowerComp_ = nullptr;
    }
    if (!IsAliveOwner(debrisMgrObj_)) {
        debrisMgr_ = nullptr;
    }
    if (!IsAliveOwner(enemySpawnerObj_)) {
        enemySpawner_ = nullptr;
    }
    if (!IsAliveOwner(bossObj_)) {
        bossComp_ = nullptr;
    }
}

void ParticleShowcaseDirectorComponent::Update() {
    ValidateCachedReferences();

    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    float dt = engine->GetGameDeltaTime();
    timeline_ += dt;

    if (!gravityComp_ || !healthComp_ || !targetingComp_ || !debrisMgr_ || !enemySpawner_) {
        CacheReferences();
    }

    if (!currentState_) {
        ChangeState(std::make_unique<ShowcaseStateIntroBoost>());
    }

    if (currentState_) {
        currentState_->Update(this, dt);
    }
}

void ParticleShowcaseDirectorComponent::SpawnDemonstrationEnemy(const std::string& prefabPath, float initialDistOffset,
                                                                const Irufemi::Vector2& formationOffset,
                                                                bool shootAtPlayer) {
    if (!IsAliveOwner(enemySpawnerObj_) || !enemySpawner_) {
        return;
    }

    EnemyBuilder builder(enemySpawner_);
    builder.WithPrefab(prefabPath)
        .WithTargetDistance(initialDistOffset)
        .WithCombatDuration(12.0f)
        .WithShootInterval(shootAtPlayer ? 0.9f : 999.0f)
        .WithBulletSpeed(35.0f)
        .WithSpeed(5.0f);

    // 自機との相対レール追従を設定し、指定オフセット位置に対峙・同期追従させる
    if (IsAliveOwner(pathMgrObj_) && splineComp_ && IsAliveOwner(playerCartObj_) && playerFollowerComp_) {
        builder.WithRailTrackingParams(splineComp_, playerFollowerComp_, initialDistOffset, initialDistOffset,
                                       formationOffset);
    }

    Irufemi::GameObject* enemyObj = builder.Build({0.0f, 0.0f, 0.0f}, {0.0f, 3.14159f, 0.0f}, 1.0f);
    if (enemyObj) {
        demoEnemies_.push_back(enemyObj->shared_from_this());
    }
}

void ParticleShowcaseDirectorComponent::PullDebrisToCount(int32_t desiredCount) {
    auto* gravity = GetGravityComponent();
    if (!gravity) {
        return;
    }
    int32_t current = gravity->GetOrbitingDebrisCount();
    for (int32_t i = current; i < desiredCount; ++i) {
        gravity->ExecutePullAction();
    }
}

bool ParticleShowcaseDirectorComponent::AreAllDemoEnemiesDestroyed() const {
    if (demoEnemies_.empty()) {
        return true;
    }
    for (const auto& w : demoEnemies_) {
        if (auto enemy = w.lock()) {
            if (enemy->GetIsActive()) {
                if (auto enemyComp = enemy->GetComponent<RailShooterEnemyComponent>()) {
                    if (enemyComp->IsAlive()) {
                        return false; // 生存中の敵が存在する
                    }
                }
            }
        }
    }
    return true; // 全滅
}
