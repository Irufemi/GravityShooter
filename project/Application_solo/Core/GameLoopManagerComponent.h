#pragma once
#include "Framework/Component/Component.h"
#include <string>
#include <memory>
#include <vector>

namespace Irufemi {
class GameObject;
}
class PlayerHealthComponent;
class BossComponent;
class SplineFollowerComponent;

/**
 * @class GameLoopManagerComponent
 * @brief ゲームの進行状態（ゲームオーバー・ステージクリア・リザルト遷移）を一元管理するコンポーネント
 * @details
 * プレイヤーおよびボスの死亡イベントを購読し、演出用のタイムスケール変更およびリザルトシーンの呼び出しを制御する。
 */
class GameLoopManagerComponent : public Irufemi::Component {
public:
    /**
     * @enum State
     * @brief ゲームループの進行状態
     */
    enum class State {
        Playing, ///< 通常プレイ中
        Finished ///< クリアまたはゲームオーバー演出終了後
    };

    /// @brief コンストラクタ・デストラクタ
    GameLoopManagerComponent() = default;
    ~GameLoopManagerComponent() override;

    /**
     * @brief コンポーネントの初期化
     */
    void Initialize() override;

    /**
     * @brief 初回更新直前の開始処理（対象オブジェクトの先行バインドを行う）
     */
    void Start() override;

    /**
     * @brief 毎フレーム更新
     */
    void Update() override;

    /**
     * @brief コンポーネント破棄時の後始末（リスナー解除・TimeScale復元）
     */
    void OnDestroy() override;

    /**
     * @brief 時間停止中（TimeScale == 0.0f）もポーズ画面呼び出し等を受け付ける
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    /**
     * @brief
     * 本編初回のシールド持ち敵遭遇時にインタラクティブ・ポーズ＋Multi-Spotスポットライト強奪案内を発火する（1回限定）
     * @param[in] enemyObj 文脈対象（Secondary）となる敵本体オブジェクト
     * @param[in] shieldObjs 主要強調対象（Primary）となる展開中の全シールドオブジェクト
     */
    void TryTriggerFirstShieldEncounter(const std::shared_ptr<Irufemi::GameObject>& enemyObj,
                                        const std::vector<std::shared_ptr<Irufemi::GameObject>>& shieldObjs);

    /**
     * @brief インスペクター用プロパティの登録
     */
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "GameLoopManagerComponent";
    }

private:
    /**
     * @brief 対象となるプレイヤーおよびボスの Irufemi::GameObject を検索してイベントをバインドする
     * @return 必要な対象がすべてバインドされた場合は true
     */
    bool BindTargets();

    /**
     * @brief ボス撃破時のコールバック
     */
    void OnBossDied();

    /**
     * @brief プレイヤー死亡時のコールバック
     */
    void OnPlayerDied();

    /**
     * @brief ボス逃げ切り（タイムアップ敗北）時の処理
     */
    void OnBossEscaped();

    /**
     * @brief ボス戦の残り距離に応じた警告バナーと逃げ切り判定を更新する
     */
    void UpdateBossEscapeCheck();

    /**
     * @brief 死亡演出終了時のコールバック（リザルトシーンへ遷移）
     */
    void OnDeathSequenceFinished();

    /**
     * @brief リスナー解除・TimeScale復元を冪等に実行する
     */
    void CleanupResources();

    State state_ = State::Playing;
    float timeScaleAtResult_ = 0.05f; ///< 撃破・決着瞬間の超スローモーション (0.05倍速)
    bool isClear_ = false;

    std::string targetPlayerName_ = "Player";
    std::string targetBossName_ = "Boss";

    // 生ポインタを排除し、安全な参照追跡のために weak_ptr で管理
    std::weak_ptr<Irufemi::GameObject> playerObj_;
    std::weak_ptr<Irufemi::GameObject> bossObj_;
    std::weak_ptr<Irufemi::GameObject> playerCartObj_;
    std::weak_ptr<Irufemi::GameObject> stageIntroDirectorObj_;

    uint32_t playerDiedListenerId_ = 0;
    uint32_t bossDiedListenerId_ = 0;

    float bindRetryTimer_ = 0.0f;
    static constexpr float kBindRetryInterval_ = 0.5f; ///< ターゲット未解決時の再検索インターバル (秒)

    // ボス逃げ切り（タイムアップ敗北）監視パラメータ（走行速度 15.0 m/s 基準：ボス出現 1150m → 2500m = 90秒）
    float warning30SecDist_ = 2050.0f; ///< 残り30秒警告を発火するレール距離 (m)
    float warning10SecDist_ = 2350.0f; ///< 残り10秒警告を発火するレール距離 (m)
    float bossEscapeDist_ = 2500.0f;   ///< ボス逃げ切り敗北を発火するレール距離 (m)
    bool hasWarned30Sec_ = false;
    bool hasWarned10Sec_ = false;
    bool isWaitingEscapeResult_ = false;
    float escapeResultTimer_ = 0.0f;
    static constexpr float kEscapeResultDelaySec_ = 1.6f; ///< 逃げ切りバナー表示からリザルト遷移までの実時間 (秒)

    // 本編初回シールド敵遭遇・戦術スポットライト演出（1回限定）
    bool hasTriggeredShieldHint_ = false;
    bool isShieldHintPaused_ = false;
    bool hasShownShieldHintPrompt_ = false;
    float shieldHintPauseTimer_ = 0.0f;
    static constexpr float kShieldHintMinDisplaySec_ = 0.6f;
};
