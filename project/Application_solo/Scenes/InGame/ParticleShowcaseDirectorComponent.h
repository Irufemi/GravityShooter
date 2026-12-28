#pragma once

#include "Framework/Component/Component.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace Irufemi {
class GameObject;
class TransformComponent;
class SplineComponent;
} // namespace Irufemi

class SplineFollowerComponent;
class GravityPlayerComponent;
class PlayerHealthComponent;
class PlayerTargetingComponent;
class PlayerDamageVisualizerComponent;
class DebrisManagerComponent;
class EnemySpawnerComponent;
class BossComponent;
class ParticleShowcaseDirectorComponent;

/**
 * @class IParticleShowcaseState
 * @brief パーティクルショーケース演出の各フェーズを表現する State Pattern 抽象基底クラス
 */
class IParticleShowcaseState {
public:
    virtual ~IParticleShowcaseState() = default;

    /**
     * @brief 状態開始時に1回だけ呼ばれる初期化処理
     * @param[in] director オーナーディレクター
     */
    virtual void Enter(ParticleShowcaseDirectorComponent* director) = 0;

    /**
     * @brief 毎フレームの状態更新・次状態への遷移判定処理
     * @param[in] director オーナーディレクター
     * @param[in] dt ゲームデルタタイム
     */
    virtual void Update(ParticleShowcaseDirectorComponent* director, float dt) = 0;

    /**
     * @brief 状態終了時に1回だけ呼ばれる後処理
     * @param[in] director オーナーディレクター
     */
    virtual void Exit(ParticleShowcaseDirectorComponent* director) = 0;
};

/**
 * @class ParticleShowcaseDirectorComponent
 * @brief パーティクル実演専用テストステージの演出シーケンスを完全統括するディレクターコンポーネント
 * @details ゲーム本来の仕様（ガレキ引き寄せ・敵ロックオン・投擲飛翔・直撃3D
 * Voxel破砕・敵弾ガレキシールド防御・ボス連鎖爆散・自機特異点爆散）
 *          を一切の不発なく100%確実に実演し、クリア時とゲームオーバー時の双方を交互にループ展開します。
 */
class ParticleShowcaseDirectorComponent : public Irufemi::Component {
public:
    enum class Phase {
        IntroBoost,      ///< [Phase 0] スラスター推進実演 (0.0s ~ 2.5s)
        PullDebris,      ///< [Phase 1] ガレキ引き寄せ＆エレクトリックシアンオーラ点灯 (2.5s ~ 5.0s)
        LockonEnemy,     ///< [Phase 2] 敵飛来＆ロックオン・サテライトUI展開 (5.0s ~ 7.5s)
        ThrowAndShatter, ///< [Phase 3] ガレキ投擲・重力光条トレイル・直撃3D Voxel破砕 (7.5s ~ 10.5s)
        ShieldDefense,   ///< [Phase 4] 敵弾のガレキシールド受け止め防御実演 (10.5s ~ 14.5s)
        ClimaxSequence,  ///< [Phase 5] クライマックス（クリア周: ボス連鎖爆散 / 敗北周: 自機特異点大爆散）
        Finished         ///< シーケンス完了・リザルト遷移待機
    };

    /**
     * @struct Timing
     * @brief ショーケース各フェーズの演出タイミング設定パラメータ
     */
    struct Timing {
        static constexpr float kIntroBoostDuration = 2.5f;       ///< [Phase 0] スラスター推進時間 (秒)
        static constexpr float kPullDebrisDuration = 2.5f;       ///< [Phase 1] ガレキ引き寄せ時間 (秒)
        static constexpr float kLockonDuration = 2.5f;           ///< [Phase 2] ロックオン展開時間 (秒)
        static constexpr float kMinShatterDetectTime = 0.8f;     ///< [Phase 3] 撃破検知開始最短時間 (秒)
        static constexpr float kShatterAfterglowDuration = 1.8f; ///< [Phase 3] 撃破後アフターグロー鑑賞時間 (秒)
        static constexpr float kShatterFailsafeTimeout = 4.5f;   ///< [Phase 3] フェイルセーフタイムアウト (秒)
        static constexpr float kShieldDefenseCounterTime = 2.0f; ///< [Phase 4] 敵弾受け止め後の反撃投擲タイミング (秒)
        static constexpr float kShieldAfterglowDuration =
            2.0f;                                             ///< [Phase 4] スナイパー撃破後アフターグロー鑑賞時間 (秒)
        static constexpr float kShieldFailsafeTimeout = 5.0f; ///< [Phase 4] フェイルセーフタイムアウト (秒)
        static constexpr float kBossPullDebrisTime = 1.5f;    ///< [Phase 5] ボス対峙後のガレキ引き寄せタイミング (秒)
        static constexpr float kBossThrowDebrisTime = 2.8f;   ///< [Phase 5] ボスコアへの反撃投擲タイミング (秒)
        static constexpr float kBossCoreDamageTime = 3.8f;    ///< [Phase 5] ボスコア直撃・連鎖大爆散発火タイミング (秒)
    };

    ParticleShowcaseDirectorComponent() = default;
    ~ParticleShowcaseDirectorComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;

    std::string GetComponentName() const override {
        return "ParticleShowcaseDirectorComponent";
    }

    /**
     * @brief 現在の演出フェーズ状態を切り替える（State Pattern 遷移口）
     * @param[in] newState 遷移先の具象状態インスタンス
     */
    void ChangeState(std::unique_ptr<IParticleShowcaseState> newState);

    /**
     * @brief デモンストレーション用の敵をスポーンして管理リストへ登録する
     */
    void SpawnDemonstrationEnemy(const std::string& prefabPath, float initialDistOffset,
                                 const Irufemi::Vector2& formationOffset, bool shootAtPlayer);

    /**
     * @brief 指定個数に達するまでガレキを引き寄せる
     */
    void PullDebrisToCount(int32_t desiredCount);

    /**
     * @brief 管理中のデモ敵がすべて撃破されたかを判定する
     */
    bool AreAllDemoEnemiesDestroyed() const;

    /**
     * @brief 管理中のデモ敵リストをクリアする
     */
    void ClearDemoEnemies() {
        demoEnemies_.clear();
    }

    const std::vector<std::weak_ptr<Irufemi::GameObject>>& GetDemoEnemies() const {
        return demoEnemies_;
    }

    bool IsClearShowcase() const {
        return isClearShowcase_;
    }

    std::shared_ptr<Irufemi::GameObject> GetBossObject() const {
        return bossObj_.lock();
    }

    GravityPlayerComponent* GetGravityComponent() const;
    PlayerHealthComponent* GetHealthComponent() const;
    PlayerTargetingComponent* GetTargetingComponent() const;
    PlayerDamageVisualizerComponent* GetDamageVisualizerComponent() const;
    DebrisManagerComponent* GetDebrisManager() const;
    BossComponent* GetBossComponent() const;

private:
    void CacheReferences();
    void ValidateCachedReferences();

private:
    std::unique_ptr<IParticleShowcaseState> currentState_;
    float timeline_ = 0.0f;
    bool isClearShowcase_ = true; ///< 今回の周回がボス撃破クリア周か自機撃墜敗北周か

    // キャッシュされた各種参照
    std::weak_ptr<Irufemi::GameObject> playerObj_;
    std::weak_ptr<Irufemi::GameObject> bossObj_;
    std::weak_ptr<Irufemi::GameObject> pathMgrObj_;
    std::weak_ptr<Irufemi::GameObject> playerCartObj_;
    std::weak_ptr<Irufemi::GameObject> debrisMgrObj_;
    std::weak_ptr<Irufemi::GameObject> enemySpawnerObj_;
    Irufemi::SplineComponent* splineComp_ = nullptr;
    SplineFollowerComponent* playerFollowerComp_ = nullptr;
    GravityPlayerComponent* gravityComp_ = nullptr;
    PlayerHealthComponent* healthComp_ = nullptr;
    PlayerTargetingComponent* targetingComp_ = nullptr;
    PlayerDamageVisualizerComponent* damageVisComp_ = nullptr;
    DebrisManagerComponent* debrisMgr_ = nullptr;
    EnemySpawnerComponent* enemySpawner_ = nullptr;
    BossComponent* bossComp_ = nullptr;

    std::vector<std::weak_ptr<Irufemi::GameObject>> demoEnemies_;
};
