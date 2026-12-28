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

    /// @brief コンストラクタ・デストラクタ
    TutorialDirectorComponent() = default;
    ~TutorialDirectorComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時に各コンポーネント参照のキャッシュと初期ステップ設定を行う
    void Start() override;
    /// @brief 毎フレームのチュートリアル進行・入力判定を更新する
    void Update() override;
    /// @brief 破棄時に一時停止状態やコールバックを安全に解除する
    void OnDestroy() override;

    /**
     * @brief ポーズ中（TimeScale == 0.0f）もチュートリアル進行・入力待機を実時間で処理する
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "TutorialDirectorComponent";
    }

private:
    /// @brief シーン内の自機・ボス・HUD・各マネージャーの参照をキャッシュする
    void CacheReferences();
    /// @brief 指定したチュートリアルステップへ遷移し初期設定を行う
    /// @param nextStep 遷移先のステップ
    void EnterStep(TutorialStep nextStep);
    /// @brief チュートリアル演出用のゲーム時間一時停止を切り替える
    /// @param paused 一時停止する場合 true
    void SetTutorialTimePaused(bool paused);
    /// @brief 瓦礫引き寄せ入力が押されたか判定する
    /// @return 入力された場合 true
    bool IsPullInputPressed() const;
    /// @brief グラビティ・シフト回避入力が押されたか判定する
    /// @return 入力された場合 true
    bool IsShiftInputPressed() const;
    /// @brief ビーム回避時のグラビティ・シフト移動方向を決定する
    /// @return 正規化された回避方向ベクトル
    Irufemi::Vector3 ResolveEvadeShiftDirection() const;
    /// @brief 次へ進む（確認）入力が押されたか判定する
    /// @return 入力された場合 true
    bool IsContinueInputPressed() const;
    /// @brief チュートリアルスキップの長押し入力を更新する
    /// @param dt 実時間デルタタイム（秒）
    void UpdateSkipInput(float dt);
    /// @brief 本編インゲームシーンへ遷移する
    void TransitionToInGame();

    /// @brief チュートリアル用の標的エネミーを1体スポーンする
    /// @param formationOffset レール上の編隊オフセット座標
    /// @param targetDist 自機との目標交戦距離
    void SpawnTutorialEnemy(const Irufemi::Vector2& formationOffset, float targetDist);
    /// @brief チュートリアル用の瓦礫クラスターを前方にスポーンする
    /// @param forwardOffsetDist 自機前方のスポーン距離オフセット
    void SpawnTutorialAnomalyCluster(float forwardOffsetDist = 23.0f);
    /// @brief 現在ステップのチュートリアル敵がすべて撃破されたか判定する
    /// @return 全滅している場合 true
    bool AreAllTutorialEnemiesDefeated() const;
    /// @brief 生存中のチュートリアル敵の数を数える
    /// @return 生存中の敵数
    int32_t CountAliveTutorialEnemies() const;
    /// @brief 保持数とフィールド上の瓦礫合計が下限を下回らないよう補充する
    /// @param minStockPlusField 最低限確保する瓦礫総数
    void EnsureDebrisAvailable(int32_t minStockPlusField);

    std::weak_ptr<Irufemi::GameObject> playerObj_;
    std::weak_ptr<Irufemi::GameObject> bossObj_;

    GravityPlayerComponent* gravityPlayer_ = nullptr;
    PlayerTargetingComponent* targetingComp_ = nullptr;
    PlayerHealthComponent* healthComp_ = nullptr;
    /// @brief キャッシュ済みオブジェクト参照の生存状態を確認し無効なポインタをクリアする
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
