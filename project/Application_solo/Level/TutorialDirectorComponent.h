#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include <memory>
#include <string>
#include <vector>

namespace Irufemi {
class GameObject;
class SplineComponent;
} // namespace Irufemi

class GravityPlayerComponent;
class PlayerTargetingComponent;
class PlayerHealthComponent;
class SplineFollowerComponent;
class DebrisManagerComponent;
class EnemySpawnerComponent;
class BossComponent;
class StageIntroDirectorComponent;
class TutorialHUDComponent;
class SpotlightFocusUIComponent;

/**
 * @class TutorialDirectorComponent
 * @brief 「瓦礫を回収して撃つ」基本ループに特化した3ステップ・チュートリアル進行ディレクター
 * @details Step 1（瓦礫3個回収＋SDFスポットライト誘導）→ Step 2（標的1機撃破＆ドロップ循環）
 *          → Step 3（V字3機マルチロック一斉掃射）→ 本編 InGame へのシームレス遷移を制御します。
 */
class TutorialDirectorComponent : public Irufemi::Component {
public:
    enum class TutorialStep {
        WaitingIntro,   ///< ステージ突入イントロ完了待ち
        Step1_Pull,     ///< Step 1: 瓦礫を3個引き寄せる（初回1個目をスポットライト誘導）
        Step1_GaugeTip, ///< Step 1達成直後: 左上 DEBRIS ゲージを一瞬角丸ハイライト
        Step2_Single,   ///< Step 2: 標的1機を狙って撃破（撃破ドロップ循環を体験）
        Step2_ClearWait,///< Step 2達成余韻
        Step3_MultiLock,///< Step 3: V字3機編隊をマルチロックで一斉撃破
        Completed       ///< 完了余韻 → InGame 遷移
    };

    TutorialDirectorComponent() = default;
    ~TutorialDirectorComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;
    void OnDestroy() override;

    std::string GetComponentName() const override {
        return "TutorialDirectorComponent";
    }

private:
    void CacheReferences();
    void EnterStep(TutorialStep nextStep);
    void UpdateSkipInput(float dt);
    void TransitionToInGame();

    void SpawnTutorialEnemy(const Irufemi::Vector2& formationOffset, float targetDist);
    void SpawnTutorialAnomalyCluster(float forwardOffsetDist = 23.0f);
    bool AreAllTutorialEnemiesDefeated() const;
    int CountAliveTutorialEnemies() const;
    void EnsureDebrisAvailable(int minStockPlusField);

    std::weak_ptr<Irufemi::GameObject> playerObj_;
    std::weak_ptr<Irufemi::GameObject> bossObj_;

    GravityPlayerComponent* gravityPlayer_ = nullptr;
    PlayerTargetingComponent* targetingComp_ = nullptr;
    PlayerHealthComponent* healthComp_ = nullptr;
    SplineFollowerComponent* playerFollower_ = nullptr;
    Irufemi::SplineComponent* splineComp_ = nullptr;
    DebrisManagerComponent* debrisMgr_ = nullptr;
    EnemySpawnerComponent* enemySpawner_ = nullptr;
    BossComponent* bossComp_ = nullptr;
    StageIntroDirectorComponent* introDirector_ = nullptr;

    TutorialHUDComponent* tutorialHud_ = nullptr;
    SpotlightFocusUIComponent* spotlight_ = nullptr;

    std::vector<std::shared_ptr<Irufemi::GameObject>> stepEnemies_;

    TutorialStep step_ = TutorialStep::WaitingIntro;
    float stepTimer_ = 0.0f;
    float debrisRefillTimer_ = 0.0f;
    float skipHoldTimer_ = 0.0f;
    bool isTransitioning_ = false;

    bool hasClearedFirstDebrisFocus_ = false;
    bool isSpotlightFocusedOnDebris_ = false;
    bool achievedMultiLockThrow_ = false;
    int maxLockObservedInStep3_ = 0;

    static constexpr int kStep1TargetDebrisCount_ = 3;
    static constexpr float kSkipHoldDuration_ = 0.8f;
    static constexpr float kCruiseSpeedMultiplier_ = 0.45f;
};
