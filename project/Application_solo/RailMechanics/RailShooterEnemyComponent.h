#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Combat/IDamageable.h"
#include "Combat/IShieldHolder.h"
#include "Core/Math/Vector2.h"
#include <vector>
#include "Renderer/Data/AOEParams.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include "Renderer/Object/3D/Primitive/Primitive3DObject.h"
#include "RailMechanics/State/IRailShooterEnemyState.h"
#include <functional>
#include <memory>

/**
 * @enum EnemyBehaviorType
 * @brief 敵キャラクターの戦術行動タイプ
 */
enum class EnemyBehaviorType {
    StandardGunner = 0,  //!< 従来の滞空・自機狙い射撃
    DiveBomber = 1,      //!< 特攻急降下（射撃を行わず、高速で自機へ体当たり自爆）
    PredictiveSniper = 2 //!< 偏差射撃（自機の移動ベクトルから未来予測位置を計算して射撃）
};

/**
 * @enum DespawnReason
 * @brief 敵キャラクターがシーンから退場・消滅する理由（ライフサイクル管理）
 */
enum class DespawnReason {
    KilledByPlayer,  //!< プレイヤーの攻撃（ガレキ投擲・衝突）により撃破された
    OutOfBounds,     //!< 画面外（自機後方 -30m 等）へすれ違い離脱した
    Timeout,         //!< シーン遷移やウェーブ強制終了による消滅
    CollisionSuicide //!< プレイヤーへの直接体当たりによる自爆
};

namespace Irufemi {
class GameObject;
class SplineComponent;
} // namespace Irufemi
class EnemyBulletManagerComponent;
class SplineFollowerComponent;
class RailShooterPlayerComponent;
class IEnemyAttackStrategy;
enum class PlayerFlightState;

/// @brief 敵退場通知リスナー（オブジェクト、退場理由）
using EnemyDespawnListener = std::function<void(Irufemi::GameObject*, DespawnReason)>;

/**
 * @class RailShooterEnemyComponent
 * @brief レールシューティング用の敵キャラクター制御コンポーネント（AIステートマシン・自機狙い射撃対応）
 */
class RailShooterEnemyComponent : public Irufemi::Component, public IDamageable, public IShieldHolder {
public:
    /// @brief コンストラクタ・デストラクタ
    RailShooterEnemyComponent();
    ~RailShooterEnemyComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時に弾マネージャー参照・AIステート・シールドを初期化する
    void Start() override;
    /// @brief 毎フレームのAIステート・座標追従・ヒットフラッシュを更新する
    void Update() override;
    /// @brief スナイパー予兆レーザー等の専用描画を行う
    void Draw() override;
    /// @brief 無効化時にシールド解放と予兆リセットを行う
    void OnDisable() override;
    /// @brief プレイヤー等との衝突時にダメージ・自爆処理を行う
    /// @param other 衝突相手のオブジェクト
    void OnCollisionEnter(Irufemi::GameObject* other) override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "RailShooterEnemyComponent";
    }

    /// @brief ダメージを受け耐久力を減少させる（0以下で撃破処理を実行）
    /// @param damage 受けるダメージ量
    void TakeDamage(float damage) override;
    void TakeDamage(int32_t damage);

    /**
     * @brief 指定枚数の瓦礫シールドを自機周囲へ展開する
     * @param count シールド枚数
     * @param radius 公転半径 (m)
     */
    void DeployShields(int32_t count, float radius = 3.5f);

    /**
     * @brief 保持中の全シールドを安全に解放する（死亡・離脱・プール返却時のクリーンアップ）
     */
    void ReleaseAllShields();

    /**
     * @brief 指定されたシールドを保持リストから除去する（強奪・破壊時）
     */
    void RemoveShield(std::shared_ptr<Irufemi::GameObject> shield) override;

    /**
     * @brief 現在有効なシールドが1枚以上残っているか
     */
    bool HasActiveShield() const override;

    /**
     * @brief 現在有効な最初のシールドオブジェクトを取得する（初回遭遇スポットライト演出用）
     */
    std::shared_ptr<Irufemi::GameObject> GetFirstActiveShield() const;

    /**
     * @brief 現在有効な全シールドオブジェクトのリストを取得する（Multi-Spot SDF演出用）
     */
    std::vector<std::shared_ptr<Irufemi::GameObject>> GetActiveShields() const;

    /// @brief ダメージ対象カテゴリ（Enemy）を取得する
    /// @return ダメージ対象種別
    DamageableType GetDamageableType() const override {
        return DamageableType::Enemy;
    }

    /// @brief 敵が生存しているか判定する
    /// @return HPが1以上の場合 true
    bool IsAlive() const {
        return hp_ > 0;
    }

    /**
     * @brief 敵撃破・消滅時のコールバックを設定する（レガシー互換用）
     */
    void SetOnDeathCallback(std::function<void(Irufemi::GameObject*)> callback) {
        onDeathCallback_ = std::move(callback);
    }

    /**
     * @brief 退場理由付きのライフサイクルリスナーを登録する（推奨）
     */
    void SetOnDespawnListener(EnemyDespawnListener listener) {
        onDespawnListener_ = std::move(listener);
    }

    /**
     * @brief 退場イベントを通知する
     */
    void NotifyDespawn(DespawnReason reason);

    /**
     * @brief 敵のサイズ倍率を設定する（Lootドロップ量等の算出基準）
     * @param scale スケール倍率
     */
    void SetScaleMultiplier(float scale) {
        scaleMultiplier_ = scale;
    }

    /**
     * @brief 敵のサイズ倍率を取得する
     * @return スケール倍率
     */
    float GetScaleMultiplier() const {
        return scaleMultiplier_;
    }

    /**
     * @brief レール追従パラメータを一括設定する（WaveEventHandlers等から呼び出し）
     * @param spline レールスプライン
     * @param follower プレイヤーのスプライン追従コンポーネント
     * @param initialDistOffset 出現時のレール前方距離オフセット (m)
     * @param targetDistOffset 交戦時に維持する目標レール距離 (m)
     * @param formationOffset フォーメーションによるローカルXYオフセット
     */
    void SetRailTrackingParams(Irufemi::SplineComponent* spline, SplineFollowerComponent* follower,
                               float initialDistOffset, float targetDistOffset,
                               const Irufemi::Vector2& formationOffset);

    /**
     * @brief フォーメーション基準のローカルXYオフセットを設定する
     * @param offset ローカルXYオフセット (m)
     */
    void SetFormationOffset(const Irufemi::Vector2& offset) {
        baseFormationOffset_ = offset;
        currentLocalOffset_ = offset;
    }

    /**
     * @brief レール上の自機からの現在相対距離オフセットを設定する
     * @param offset 距離オフセット (m)
     */
    void SetDistanceOffset(float offset) {
        currentDistanceOffset_ = offset;
    }

    /**
     * @brief 進入・離脱の移動速度を設定する
     * @param speed 移動速度 (m/s)
     */
    void SetSpeed(float speed) {
        speed_ = speed;
    }

    /**
     * @brief 滞空交戦の制限時間を設定する
     * @param duration 交戦継続時間（秒）
     */
    void SetCombatDuration(float duration) {
        combatDuration_ = duration;
    }

    /**
     * @brief 射撃インターバルを設定する
     * @param interval 射撃間隔（秒）
     */
    void SetShootInterval(float interval) {
        shootInterval_ = interval;
    }

    /**
     * @brief 自機前方との目標維持距離を設定する
     * @param dist 目標維持距離 (m)
     */
    void SetTargetDistance(float dist) {
        targetDistance_ = dist;
    }

    /**
     * @brief 敵弾のスケール・コライダー半径を設定する
     * @param scale 弾スケール
     */
    void SetBulletScale(float scale) {
        bulletScale_ = scale;
    }

    /**
     * @brief 敵弾の飛翔速度を設定する
     * @param speed 弾速 (m/s)
     */
    void SetBulletSpeed(float speed) {
        bulletSpeed_ = speed;
    }

    /**
     * @brief 戦術行動タイプを設定する（Strategy Pattern による攻撃戦略の動的差し替え）
     * @param type 行動タイプ（通常/急降下/スナイパー）
     */
    void SetBehaviorType(EnemyBehaviorType type);

    /**
     * @brief 戦術行動タイプを取得する
     * @return 行動タイプ（通常/急降下/スナイパー）
     */
    EnemyBehaviorType GetBehaviorType() const {
        return static_cast<EnemyBehaviorType>(behaviorType_);
    }

    /**
     * @brief 攻撃戦略（Strategy Pattern）を設定する
     * @param strategy 適用する攻撃戦略インスタンス
     */
    void SetAttackStrategy(std::unique_ptr<IEnemyAttackStrategy> strategy);

    /**
     * @brief 現在の攻撃戦略（Strategy Pattern）を取得する
     * @return 攻撃戦略インタフェース
     */
    IEnemyAttackStrategy* GetAttackStrategy() const {
        return attackStrategy_.get();
    }

    /**
     * @brief AI行動ステートを変更する
     * @param[in] newState 新しいステートインスタンス
     */
    void ChangeState(std::unique_ptr<IRailShooterEnemyState> newState);

    /**
     * @brief 現在のAIステートタイプを取得する
     * @return 状態タイプ
     */
    EnemyAIState GetStateType() const;

    // --- State Pattern 用アクセサ群 (カプセル化準拠) ---
    /// @brief レール上の自機からの現在相対距離オフセット（m）を取得・設定する
    float GetCurrentDistanceOffset() const {
        return currentDistanceOffset_;
    }
    void SetCurrentDistanceOffset(float offset) {
        currentDistanceOffset_ = offset;
    }
    /// @brief 自機との目標維持距離（m）を取得する
    float GetTargetDistance() const {
        return targetDistance_;
    }
    /// @brief 進入・離脱速度（m/s）を取得する
    float GetSpeed() const {
        return speed_;
    }
    /// @brief フォーメーション基準のローカルXYオフセットを取得する
    const Irufemi::Vector2& GetBaseFormationOffset() const {
        return baseFormationOffset_;
    }
    /// @brief 浮遊変動を含む現在のローカルXYオフセットを取得・設定する
    const Irufemi::Vector2& GetCurrentLocalOffset() const {
        return currentLocalOffset_;
    }
    void SetCurrentLocalOffset(const Irufemi::Vector2& offset) {
        currentLocalOffset_ = offset;
    }
    /// @brief 交戦滞空の制限時間（秒）を取得する
    float GetCombatDuration() const {
        return combatDuration_;
    }
    /// @brief 射撃インターバル（秒）を取得する
    float GetShootInterval() const {
        return shootInterval_;
    }
    /// @brief 射撃タイマー（秒）を取得・設定する
    float GetShootTimer() const {
        return shootTimer_;
    }
    void SetShootTimer(float timer) {
        shootTimer_ = timer;
    }
    /// @brief スナイパー予兆レーザーの照射時間（秒）を取得する
    float GetSniperTelegraphDuration() const {
        return sniperTelegraphDuration_;
    }
    /// @brief スナイパー射撃前の射線固定時間（秒）を取得する
    float GetSniperLockLeadTime() const {
        return sniperLockLeadTime_;
    }
    /// @brief 敵弾の飛翔速度（m/s）を取得する
    float GetBulletSpeed() const {
        return bulletSpeed_;
    }
    /// @brief スナイパー射線がロック済みかを取得・設定する
    bool IsAimLocked() const {
        return isAimLocked_;
    }
    void SetAimLocked(bool locked) {
        isAimLocked_ = locked;
    }
    /// @brief ロックされた射撃方向ベクトルを取得・設定する
    const Irufemi::Vector3& GetLockedAimDir() const {
        return lockedAimDir_;
    }
    void SetLockedAimDir(const Irufemi::Vector3& dir) {
        lockedAimDir_ = dir;
    }
    /// @brief ロックされた予測目標座標を取得・設定する
    const Irufemi::Vector3& GetLockedTargetPos() const {
        return lockedTargetPos_;
    }
    void SetLockedTargetPos(const Irufemi::Vector3& pos) {
        lockedTargetPos_ = pos;
    }
    /// @brief 特攻急降下時のロール角（ラジアン）を取得・設定する
    float GetDiveRollAngle() const {
        return diveRollAngle_;
    }
    void SetDiveRollAngle(float angle) {
        diveRollAngle_ = angle;
    }
    /// @brief 推定されたプレイヤーのワールド速度ベクトルを取得する
    const Irufemi::Vector3& GetPlayerVelocity() const {
        return playerVelocity_;
    }

    /**
     * @brief 弾速適応（反復収束）およびスロットル状態・加速度傾向を加味した未来予測目標座標を算出する
     * @param[in] myPos 敵の現在ワールド座標
     * @param[in] playerPos プレイヤーの現在ワールド座標
     * @param[in] playerVel プレイヤーの現在推定速度
     * @return 予測目標ワールド座標
     */
    Irufemi::Vector3 ComputePredictiveTargetPos(const Irufemi::Vector3& myPos, const Irufemi::Vector3& playerPos,
                                                const Irufemi::Vector3& playerVel) const;

    /**
     * @brief プレイヤー現在位置へ向けて通常射撃を行う
     * @param playerPos プレイヤー座標
     */
    void ShootAtPlayer(const Irufemi::Vector3& playerPos);

    /**
     * @brief プレイヤーの移動ベクトルから偏差射撃を行う
     * @param playerPos プレイヤー座標
     * @param playerVel プレイヤー推定速度
     */
    void ShootPredictiveAtPlayer(const Irufemi::Vector3& playerPos, const Irufemi::Vector3& playerVel);

    /**
     * @brief シーン上のプレイヤーオブジェクトを取得する
     * @return プレイヤーのGameObjectポインタ（存在しない場合nullptr）
     */
    Irufemi::GameObject* GetPlayerObject();

    /**
     * @brief 予兆（Telegraphing）描画用リソースの初期化を保証する
     */
    void EnsureTelegraphResources();

    /**
     * @brief 予兆ステートをリセットする
     */
    void ResetTelegraph();

private:
    EnemyBulletManagerComponent* bulletManager_ = nullptr;   //!< キャッシュされた弾マネージャー
    std::weak_ptr<Irufemi::GameObject> cachedSplineObj_;     //!< レールスプライン所有GameObjectの弱参照キャッシュ
    Irufemi::SplineComponent* cachedSpline_ = nullptr;       //!< キャッシュされたレールスプライン
    SplineFollowerComponent* playerFollower_ = nullptr;      //!< プレイヤーのスプライン追従情報
    std::weak_ptr<Irufemi::GameObject> cachedPlayerObj_;     //!< プレイヤーGameObjectの弱参照キャッシュ
    RailShooterPlayerComponent* cachedPlayerComp_ = nullptr; //!< プレイヤーコンポーネントのキャッシュ
    float currentDistanceOffset_ = 85.0f;                    //!< レール上の自機からの現在相対距離 (m)
    Irufemi::Vector2 baseFormationOffset_ = {0.0f, 0.0f};    //!< フォーメーションによる基本XYオフセット
    Irufemi::Vector2 currentLocalOffset_ = {0.0f, 0.0f};     //!< 浮遊サイン波が付加された現在XYオフセット

    // スナイパー用AOE予兆（Telegraphing）パラメータ
    float sniperTelegraphDuration_ = 1.0f;                            //!< 射撃前の予兆レーザー照射時間（秒）
    float sniperLockLeadTime_ = 0.25f;                                //!< 射撃前の射線固定（ロック）時間（秒）
    float sniperLaserRadius_ = 0.12f;                                 //!< 予兆レーザーの半径（細いレーザーサイト）
    float sniperLaserLength_ = 200.0f;                                //!< 予兆レーザーの最大到達長
    Irufemi::Vector4 sniperLaserColor_ = {1.0f, 0.15f, 0.15f, 0.85f}; //!< レーザー基本色

    // 内部予兆ステート
    bool isAimLocked_ = false;                              //!< 射線が固定されているか
    Irufemi::Vector3 lockedAimDir_ = {0.0f, 0.0f, -1.0f};   //!< 固定された射撃ベクトル
    Irufemi::Vector3 lockedTargetPos_ = {0.0f, 0.0f, 0.0f}; //!< 固定された目標座標

    // 描画リソース（スナイパー時のみ遅延初期化）
    std::unique_ptr<Irufemi::Primitive3DObject> telegraphCylinder_ = nullptr;
    Irufemi::ConstantBuffer<Irufemi::AOEParams> aoeParamsBuffer_;
    Irufemi::AOEParams aoeParamsData_{};

    int32_t behaviorType_ = 0; //!< 戦術行動タイプ (0: Standard, 1: DiveBomber, 2: PredictiveSniper)
    std::unique_ptr<IEnemyAttackStrategy> attackStrategy_ = nullptr; //!< 攻撃戦略（Strategy Pattern）
    std::unique_ptr<IRailShooterEnemyState> currentState_ = nullptr; //!< 現在のAIステート（State Pattern）
    float combatDuration_ = 7.5f;                                    //!< 滞空交戦の制限時間（秒）
    float shootInterval_ = 1.8f;                                     //!< 射撃インターバル（秒）
    float shootTimer_ = 0.6f;                                        //!< 射撃タイマー
    float targetDistance_ = 65.0f;                                   //!< 自機前方との維持距離
    int32_t bodyDamage_ = 20;                                        //!< 体当たり衝突ダメージ
    float bulletScale_ = 0.3f;                                       //!< 敵弾のスケール・コライダー半径
    float bulletSpeed_ = 32.0f;                                      //!< 敵弾の飛翔速度

    Irufemi::Vector3 lastPlayerPos_ = {0.0f, 0.0f, 0.0f};      //!< 前フレームのプレイヤー座標
    Irufemi::Vector3 playerVelocity_ = {0.0f, 0.0f, 0.0f};     //!< プレイヤーの推定実効移動速度
    Irufemi::Vector3 lastPlayerVelocity_ = {0.0f, 0.0f, 0.0f}; //!< 前フレームのプレイヤー推定速度
    Irufemi::Vector3 playerAcceleration_ = {0.0f, 0.0f, 0.0f}; //!< プレイヤーの平滑化推定加速度
    bool hasLastPlayerPos_ = false;                            //!< 前フレーム座標の有効フラグ
    bool hasLastPlayerVelocity_ = false;                       //!< 前フレーム速度の有効フラグ
    int32_t cachedPlayerFlightState_ = 2;                      //!< キャッシュされたプレイヤー飛行ステート (Cruise=2)
    float diveRollAngle_ = 0.0f;                               //!< 特攻急降下時のロール角

    float spawnProgress_ = 0.5f; //!< プレイヤーがどの進行度に達したらアクティブになるか (0.0 ~ 1.0)
    bool isActive_ = false;      //!< 現在活動中かどうか
    float speed_ = 15.0f;        //!< 敵の進入・離脱速度
    int32_t maxHp_ = 100;        //!< 最大耐久力（プレハブ/インスペクター設定値）
    int32_t hp_ = 100;           //!< 現在の耐久力

    std::function<void(Irufemi::GameObject*)> onDeathCallback_;
    EnemyDespawnListener onDespawnListener_; //!< 退場理由付きライフサイクルリスナー
    float scaleMultiplier_ = 1.0f;           //!< 敵のサイズ倍率（Lootドロップ量等の算出基準）

    // 被弾ヒットフラッシュ演出 (Juice)
    float hitFlashTimer_ = 0.0f;                                       //!< ヒットフラッシュの残り時間（秒）
    Irufemi::Vector4 originalOutlineColor_ = {1.0f, 0.2f, 0.1f, 1.0f}; //!< 通常時のアウトライン色
    bool hasCachedOriginalOutline_ = false;                            //!< 初期アウトライン色のキャッシュ完了フラグ

    // 周囲瓦礫シールド（IShieldHolder）
    int32_t shieldCount_ = 0;                                 //!< 展開予定シールド枚数
    float shieldRadius_ = 3.5f;                               //!< シールド公転半径 (m)
    std::vector<std::weak_ptr<Irufemi::GameObject>> shields_; //!< 展開中シールドの弱参照リスト
    bool hasNotifiedShieldEncounter_ = false;                 //!< 初回シールド遭遇演出の通知済みフラグ
};
