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
class RailShooterPlayerComponent;
class SplineFollowerComponent;
class DebrisManagerComponent;
class EnemySpawnerComponent;
class BossComponent;
class EnemyBeamComponent;
class StageIntroDirectorComponent;
class TutorialHUDComponent;
class SpotlightFocusUIComponent;

/**
 * @class TutorialDirectorComponent
 * @brief 「瓦礫を回収して撃つ＋重力スライド回避」基本ループに特化した4ステップ・チュートリアル進行ディレクター
 * @details Step 1（瓦礫3個回収＋SDFスポットライト誘導）→ Step 2（標的1機撃破＆ドロップ循環）
 *          → Step 3（V字3機マルチロック一斉掃射）→ Step 4（ボス高出力ビーム発射直前のグラビティ・シフト回避）
 *          → 本編 InGame へのシームレス遷移を制御します。
 */
class TutorialDirectorComponent : public Irufemi::Component {
public:
    enum class TutorialStep {
        WaitingIntro,    ///< ステージ突入イントロ完了待ち
        Step1_Pull,      ///< Step 1: 瓦礫を3個引き寄せる（初回1個目をスポットライト誘導）
        Step1_GaugeTip,  ///< Step 1達成直後: 左上 DEBRIS ゲージを一瞬角丸ハイライト
        Step2_Single,    ///< Step 2: 標的1機を狙って撃破（撃破ドロップ循環を体験）
        Step2_ClearWait, ///< Step 2達成余韻
        Step3_MultiLock, ///< Step 3: V字3機編隊をマルチロックで一斉撃破
        Step4_BeamEvade, ///< Step 4: ボス高出力ビーム発射直前に時間停止し、グラビティ・シフトで回避
        Step4_ShiftTip,  ///< Step 4達成直後: 左上 SHIFT クールダウンゲージを角丸ハイライト
        Completed        ///< 完了余韻 → InGame 遷移
    };

    TutorialDirectorComponent() = default;
    ~TutorialDirectorComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;
    void OnDestroy() override;

    /**
     * @brief ポーズ中（TimeScale == 0.0f）もチュートリアル進行・入力待機を実時間で処理する
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    std::string GetComponentName() const override {
        return "TutorialDirectorComponent";
    }

private:
    void CacheReferences();
    void EnterStep(TutorialStep nextStep);
    void SetTutorialTimePaused(bool paused);
    bool IsPullInputPressed() const;
    bool IsShiftInputPressed() const;
    Irufemi::Vector3 ResolveEvadeShiftDirection() const;
    bool IsContinueInputPressed() const;
    void UpdateSkipInput(float dt);
    void TransitionToInGame();

    void SpawnTutorialEnemy(const Irufemi::Vector2& formationOffset, float targetDist);
    void SpawnTutorialAnomalyCluster(float forwardOffsetDist = 23.0f);
    bool AreAllTutorialEnemiesDefeated() const;
    int32_t CountAliveTutorialEnemies() const;
    void EnsureDebrisAvailable(int32_t minStockPlusField);

    std::weak_ptr<Irufemi::GameObject> playerObj_;
    std::weak_ptr<Irufemi::GameObject> bossObj_;

    GravityPlayerComponent* gravityPlayer_ = nullptr;
    PlayerTargetingComponent* targetingComp_ = nullptr;
    PlayerHealthComponent* healthComp_ = nullptr;
    void ValidateCachedReferences();

    std::weak_ptr<Irufemi::GameObject> playerCartObj_;
    std::weak_ptr<Irufemi::GameObject> pathMgrObj_;
    std::weak_ptr<Irufemi::GameObject> debrisMgrObj_;
    std::weak_ptr<Irufemi::GameObject> enemySpawnerObj_;
    std::weak_ptr<Irufemi::GameObject> introDirectorObj_;
    std::weak_ptr<Irufemi::GameObject> tutorialHudObj_;
    std::weak_ptr<Irufemi::GameObject> spotlightObj_;

    RailShooterPlayerComponent* railPlayerComp_ = nullptr;
    SplineFollowerComponent* playerFollower_ = nullptr;
    Irufemi::SplineComponent* splineComp_ = nullptr;
    DebrisManagerComponent* debrisMgr_ = nullptr;
    EnemySpawnerComponent* enemySpawner_ = nullptr;
    BossComponent* bossComp_ = nullptr;
    EnemyBeamComponent* bossBeam_ = nullptr;
    StageIntroDirectorComponent* introDirector_ = nullptr;

    TutorialHUDComponent* tutorialHud_ = nullptr;
    SpotlightFocusUIComponent* spotlight_ = nullptr;

    std::vector<std::shared_ptr<Irufemi::GameObject>> stepEnemies_;

    TutorialStep step_ = TutorialStep::WaitingIntro;
    float stepTimer_ = 0.0f;
    float pauseElapsedTimer_ = 0.0f;
    float debrisRefillTimer_ = 0.0f;
    float skipHoldTimer_ = 0.0f;
    bool isTransitioning_ = false;
    bool isTimePausedByTutorial_ = false;
    bool hasShownContinuePrompt_ = false;

    bool hasClearedFirstDebrisFocus_ = false;
    bool hasSpawnedInitialCluster_ = false;
    bool isSpotlightFocusedOnDebris_ = false;
    bool achievedMultiLockThrow_ = false;
    int32_t maxLockObservedInStep3_ = 0;

    // Step 4（ボスビーム回避チュートリアル）進行フラグ
    bool hasFiredTutorialBeam_ = false;
    bool hasPausedForBeamEvade_ = false;
    bool hasEvadedTutorialBeam_ = false;
    float postEvadeTimer_ = 0.0f;

    static constexpr int32_t kStep1TargetDebrisCount = 3;
    static constexpr float kStep1FocusDelaySec_ = 0.55f;
    static constexpr float kMinPromptDisplaySec_ = 0.6f;
    static constexpr float kStep4BeamDelaySec_ = 0.40f;
    static constexpr float kStep4BeamPauseLeadSec_ = 0.10f; ///< ダメージ判定（発射）の何秒前で時間停止するか
    static constexpr float kStep4EvadeMinPauseSec_ = 0.25f;
    static constexpr float kStep4PostEvadeWaitSec_ = 0.55f;
    static constexpr float kCompletedMinDisplaySec_ = 0.8f;
    static constexpr float kCompletedAutoAdvanceSec_ = 3.0f;
    static constexpr float kSkipHoldDuration_ = 0.8f;
    static constexpr float kStep1SpeedMultiplier_ = 0.35f;
    static constexpr float kStep2SpeedMultiplier_ = 0.45f;
    static constexpr float kStep3SpeedMultiplier_ = 0.50f;
    static constexpr float kStep4SpeedMultiplier_ = 0.45f;
};
