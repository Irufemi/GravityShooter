#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector4.h"
#include <functional>
#include <string>
#include <vector>

namespace Irufemi {
class ColliderComponent;
class EffectMaskComponent;
} // namespace Irufemi

/**
 * @class PlayerHealthComponent
 * @brief プレイヤーの体力、被弾ダメージ、無敵時間、死亡状態を管理するコンポーネント
 */
class PlayerHealthComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    PlayerHealthComponent() = default;
    ~PlayerHealthComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にステータス読み込みと初期HP通知を行う
    void Start() override;
    /// @brief 毎フレームの無敵タイマーおよび死亡シーケンス経過を更新する
    void Update() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "PlayerHealthComponent";
    }

    using ListenerId = uint32_t;

    /**
     * @brief 死亡演出シーケンス完了時のコールバックを設定する
     * @param[in] callback 呼び出される関数オブジェクト
     */
    void SetOnDeathSequenceFinished(std::function<void()> callback) {
        onDeathSequenceFinished_ = std::move(callback);
    }

    /**
     * @brief プレイヤー死亡を通知する（登録されたすべてのリスナーを実行）
     */
    void NotifyPlayerDied();

    /**
     * @brief 死亡シーケンス完了を通知する
     */
    void NotifyDeathSequenceFinished();

    /**
     * @brief 被弾時に呼ばれるイベントリスナーを登録する
     * @param[in] callback 呼び出される関数オブジェクト
     * @return 登録解除用のリスナーID (ListenerId)
     */
    ListenerId AddOnDamageTakenListener(std::function<void(int32_t damage)> callback) {
        ListenerId id = ++nextDamageTakenListenerId_;
        onDamageTakenListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief 登録済みの被弾リスナーをIDで解除する
     * @param[in] id AddOnDamageTakenListener が返却した ListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnDamageTakenListener(ListenerId id);

    /**
     * @brief 体力変動（現在値/最大値）のイベントリスナーを追加する
     * @param[in] callback 呼び出される関数オブジェクト
     * @return 登録解除用のリスナーID (ListenerId)
     */
    ListenerId AddOnHealthChangedListener(std::function<void(int32_t currentHp, int32_t maxHp)> callback) {
        ListenerId id = ++nextHealthChangedListenerId_;
        onHealthChangedListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief 登録済みの体力変動リスナーをIDで解除する
     * @param[in] id AddOnHealthChangedListener が返却した ListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnHealthChangedListener(ListenerId id);

    /**
     * @brief プレイヤー死亡時のイベントリスナーを追加する（マルチキャスト）
     * @param[in] callback 呼び出される関数オブジェクト
     * @return 登録解除用のリスナーID (ListenerId)
     */
    ListenerId AddOnPlayerDiedListener(std::function<void()> callback) {
        ListenerId id = ++nextPlayerDiedListenerId_;
        onPlayerDiedListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief 登録済みの死亡リスナーをIDで解除する
     * @param[in] id AddOnPlayerDiedListener が返却したListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnPlayerDiedListener(ListenerId id);

    /**
     * @brief すべての死亡リスナーを一括解除する
     */
    void ClearOnPlayerDiedListeners() {
        onPlayerDiedListeners_.clear();
    }

    /// @brief 外部JSONファイルから最大HPや無敵時間等のステータスを読み込む
    void LoadStatusFromJson();

    /// @brief ステータスJSONのファイルパスを取得・設定する
    std::string GetStatusDataPath() const {
        return statusDataPath_;
    }
    void SetStatusDataPath(const std::string& path) {
        statusDataPath_ = path;
    }

    /// @brief プレイヤーにダメージを与え、HP減少・被弾通知・死亡判定を行う
    /// @param damage 与えるダメージ量
    void TakeDamage(int32_t damage);

    /**
     * @brief グラビティ・シフト等の能動回避による短時間無敵を付与する（被弾赤点滅は発生させない）
     * @param[in] duration 付与する回避無敵時間（秒）
     */
    void GrantEvasionInvincibility(float duration);

    /**
     * @brief 被弾無敵・回避無敵のいずれかが有効かどうか（全ダメージ判定共通）
     */
    bool IsInvincible() const {
        return invincibilityTimer_ > 0.0f || evasionInvincibilityTimer_ > 0.0f;
    }

    /**
     * @brief 被弾後の無敵時間中かどうか（赤点滅・発光競合回避用）
     */
    bool IsDamageInvincible() const {
        return invincibilityTimer_ > 0.0f;
    }

    /**
     * @brief 能動回避アクションによる無敵時間中かどうか
     */
    bool IsEvasionInvincible() const {
        return evasionInvincibilityTimer_ > 0.0f;
    }
    /// @brief 残りの被弾無敵時間（秒）を取得する
    float GetInvincibilityTimer() const {
        return invincibilityTimer_;
    }
    /// @brief 最大被弾無敵時間（秒）を取得する
    float GetMaxInvincibilityTime() const {
        return maxInvincibilityTime_;
    }
    /// @brief 無敵デバッグモード（ゴッドモード）を設定する
    /// @param godMode 有効にする場合 true
    void SetGodMode(bool godMode) {
        isGodMode_ = godMode;
    }

    /// @brief 現在のHPを取得する
    int32_t GetHp() const {
        return hp_;
    }
    /// @brief 最大HPを取得する
    int32_t GetMaxHp() const {
        return maxHp_;
    }
    /// @brief 死亡シーケンスの総時間（秒）を取得・設定する
    float GetDeathSequenceDuration() const {
        return deathSequenceDuration_;
    }
    void SetDeathSequenceDuration(float duration) {
        deathSequenceDuration_ = duration;
    }
    /// @brief プレイヤーが死亡状態か判定する
    bool IsDead() const {
        return isDead_;
    }
    /// @brief ゴッドモードが有効か判定する
    bool IsGodMode() const {
        return isGodMode_;
    }

private:
    std::string statusDataPath_ = "resources/GameData/PlayerStatus.json";
    int32_t hp_ = 100;
    int32_t maxHp_ = 100;
    bool isDead_ = false;
    bool isGodMode_ = false;

    static constexpr float kDefaultDeathSequenceDuration =
        3.20f; ///< 自機死亡爆破の余韻実時間（秒: 溜め0.85s + 破砕見せ1.25s + 白光0.60s + 余韻）
    float deathSequenceDuration_ = kDefaultDeathSequenceDuration;
    float deathTimer_ = 0.0f;
    bool hasTriggeredDeathSequenceFinished_ = false;

    // 被弾・無敵時間
    float invincibilityTimer_ = 0.0f;
    float maxInvincibilityTime_ = 1.0f;
    float evasionInvincibilityTimer_ = 0.0f; ///< 能動回避（グラビティ・シフト等）による無敵時間

    /**
     * @struct DamageTakenListenerEntry
     * @brief プレイヤー被弾時コールバックのリスナー登録エントリ
     */
    struct DamageTakenListenerEntry {
        ListenerId id;
        std::function<void(int32_t damage)> callback;
    };

    /**
     * @struct HealthChangedListenerEntry
     * @brief プレイヤーHP変動時コールバックのリスナー登録エントリ
     */
    struct HealthChangedListenerEntry {
        ListenerId id;
        std::function<void(int32_t currentHp, int32_t maxHp)> callback;
    };

    /**
     * @struct PlayerDiedListenerEntry
     * @brief プレイヤー死亡時コールバックのリスナー登録エントリ
     */
    struct PlayerDiedListenerEntry {
        ListenerId id;
        std::function<void()> callback;
    };

    /// @brief 所有オブジェクトのコライダーコンポーネントを取得する
    /// @return コライダーコンポーネントのポインタ（未アタッチ時は nullptr）
    Irufemi::ColliderComponent* GetCollider() const;

    std::vector<DamageTakenListenerEntry> onDamageTakenListeners_;
    ListenerId nextDamageTakenListenerId_ = 0;
    std::vector<HealthChangedListenerEntry> onHealthChangedListeners_;
    ListenerId nextHealthChangedListenerId_ = 0;
    std::vector<PlayerDiedListenerEntry> onPlayerDiedListeners_;
    ListenerId nextPlayerDiedListenerId_ = 0;
    std::function<void()> onDeathSequenceFinished_;

    Irufemi::EffectMaskComponent* effectMask_ = nullptr;

    // 無敵ブリンク演出 (Juice)
    Irufemi::Vector4 normalOutlineColor_ = {0.15f, 0.9f, 1.0f, 1.0f}; //!< 通常時の自機ネオンシアン色
    Irufemi::Vector4 warningOutlineColor_ = {1.0f, 0.1f, 0.1f, 1.0f}; //!< 被弾無敵時の警告レッド色
    bool hasCachedNormalOutline_ = false;                             //!< 通常アウトライン色のキャッシュ完了フラグ
};
