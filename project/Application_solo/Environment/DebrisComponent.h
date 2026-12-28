#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector3.h"

class DebrisManagerComponent;

namespace Irufemi {
class GameObject;
class ParticleEmitterComponent;
} // namespace Irufemi

enum class DebrisState {
    Idle,         ///< 漂流中（自然な浮遊）
    Pulled,       ///< プレイヤーに引き寄せられている
    Orbiting,     ///< プレイヤーの周囲を回転浮遊中
    BossOrbiting, ///< ボスの周囲を回転浮遊中
    Thrown        ///< 敵へ向かってホーミング中
};

/**
 * @class DebrisComponent
 * @brief ガレキの振る舞い（状態遷移と位置の補間）を制御するコンポーネント
 */
class DebrisComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    DebrisComponent() = default;
    ~DebrisComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 有効化時の処理を行う
    void OnEnable() override;
    /// @brief 無効化時の処理を行う
    void OnDisable() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;
    /// @brief 他オブジェクトとの衝突開始時処理を行う
    /// @param hitObject 衝突相手のGameObject
    void OnCollisionEnter(Irufemi::GameObject* hitObject) override;

    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "DebrisComponent";
    }

    /**
     * @brief クローンを作成する
     */
    std::shared_ptr<Irufemi::Component> Clone() override;

    /**
     * @brief ガレキの状態を設定する
     * @param newState 遷移先のステート
     * @param forceVisualUpdate オーラ演出を強制更新するかどうか
     */
    void SetState(DebrisState newState, bool forceVisualUpdate = false);

    /**
     * @brief 現在のガレキ状態を取得する
     * @return ガレキステート
     */
    DebrisState GetState() const {
        return state_;
    }

    /**
     * @brief プールへの返却時または再利用時に状態・オーラを初期化する
     */
    void ResetForPool();

    /**
     * @brief 接触権限をアトミックに消費し、同一フレーム内の多重ダメージを防止する
     * @return 権限消費に成功した場合は true（初回のみ）、既にヒット済みの場合は false
     */
    bool ConsumeHitAuthority() {
        if (hasConsumedHit_) {
            return false;
        }
        hasConsumedHit_ = true;
        return true;
    }

    /**
     * @brief 接触権限をリセットする
     */
    void ResetHitAuthority() {
        hasConsumedHit_ = false;
    }

    /**
     * @brief 既に接触済みかどうかを取得する
     */
    bool HasConsumedHit() const {
        return hasConsumedHit_;
    }

    /**
     * @brief 現在のステートに基づいてオーラの表示状態および色を更新する
     */
    void UpdateAuraVisuals();

    /**
     * @brief 追従対象のゲームオブジェクトを設定する
     * @param target 目標オブジェクトの弱参照
     */
    void SetTarget(std::weak_ptr<Irufemi::GameObject> target) {
        targetObject_ = target;
    }

    /**
     * @brief 追従対象のゲームオブジェクトを取得する
     * @return 目標オブジェクトの弱参照
     */
    std::weak_ptr<Irufemi::GameObject> GetTarget() const {
        return targetObject_;
    }

    /**
     * @brief 投擲元（オーナー/Instigator）のゲームオブジェクトを設定する
     * @param owner 発射元オブジェクトの弱参照
     */
    void SetOwnerObject(std::weak_ptr<Irufemi::GameObject> owner) {
        ownerObject_ = owner;
    }

    /**
     * @brief 投擲元（オーナー/Instigator）のゲームオブジェクトを取得する
     * @return 発射元オブジェクトの弱参照
     */
    std::weak_ptr<Irufemi::GameObject> GetOwnerObject() const {
        return ownerObject_;
    }

    /**
     * @brief 周回軌道パラメータを設定する
     * @param angle 周回角度（ラジアン）
     * @param radius 周回半径 (m)
     */
    void SetOrbitParams(float angle, float radius) {
        orbitAngle_ = angle;
        orbitRadius_ = radius;
        currentOrbitRadius_ = radius;
    }

    /**
     * @brief 投擲方向ベクトルを設定する
     * @param dir 正規化された投擲方向ベクトル
     */
    void SetThrowDirection(const Irufemi::Vector3& dir) {
        throwDirection_ = dir;
    }

    /**
     * @brief ボスシールドとして破壊された際の解除・消滅処理を行う
     */
    void DestroyAsShield();

    /**
     * @brief 仮想管理IDを設定する
     * @param id ガレキ固有のID
     */
    void SetVirtualId(int32_t id) {
        virtualId_ = id;
    }

    /**
     * @brief 仮想管理IDを取得する
     * @return ガレキ固有のID
     */
    int32_t GetVirtualId() const {
        return virtualId_;
    }

    /**
     * @brief 親マネージャーの参照を設定する
     * @param manager DebrisManagerComponentへのポインタ
     */
    void SetManager(DebrisManagerComponent* manager) {
        manager_ = manager;
    }

    /**
     * @brief バリエーションモデルのインデックスを設定する
     * @param index バリエーションインデックス
     */
    void SetVariationIndex(int32_t index) {
        variationIndex_ = index;
    }

    /**
     * @brief バリエーションモデルのインデックスを取得する
     * @return バリエーションインデックス
     */
    int32_t GetVariationIndex() const {
        return variationIndex_;
    }

    /**
     * @brief ボスに対する衝突ダメージ量を取得する
     * @return ダメージ値
     */
    float GetBossDamage() const;

    /**
     * @brief 通常敵に対する衝突ダメージ量を取得する
     * @return ダメージ値
     */
    float GetEnemyDamage() const;

    /**
     * @brief 引き寄せ完了時に自機の現在相対位置から初期公転角度と半径を滑らかに接続する（ワープ防止）
     * @param targetTransform 自機のTransformコンポーネント
     */
    void InitializeOrbitTransition(const Irufemi::TransformComponent* targetTransform);

    /**
     * @brief Halo周回スロットの予約パラメータを設定する（引き寄せ着地〜周回接続用）
     * @param phaseOffset 共通公転位相からの相対角度オフセット（ラジアン）
     * @param tier 段インデックス（0: 下段/胸高さ, 1: 上段/肩〜頭上高さ）
     */
    void SetHaloSlot(float phaseOffset, int32_t tier) {
        orbitSlotPhaseOffset_ = phaseOffset;
        orbitTier_ = tier;
        hasHaloSlot_ = true;
    }

    /// @brief Halo周回スロットの予約状態・位相オフセット・段番号・現在公転角を取得する
    bool HasHaloSlot() const {
        return hasHaloSlot_;
    }
    float GetOrbitSlotPhaseOffset() const {
        return orbitSlotPhaseOffset_;
    }
    int32_t GetOrbitTier() const {
        return orbitTier_;
    }
    float GetOrbitAngle() const {
        return orbitAngle_;
    }
    /// @brief 再整列時の目標公転角を設定・解除する
    void SetTargetOrbitAngle(float targetAngle) {
        targetOrbitAngle_ = targetAngle;
        hasTargetOrbitAngle_ = true;
    }
    void ClearTargetOrbitAngle() {
        hasTargetOrbitAngle_ = false;
    }

    /**
     * @brief プレイヤーへの引き寄せ移動を更新する（予約Haloスロットへ直接カーブ吸引）
     * @param targetTransform 自機のTransformコンポーネント
     * @param sharedOrbitPhase Haloリングの現在共通公転位相
     * @param pullSpeed 引き寄せ速度
     * @param catchDistSq キャッチ判定の二乗距離
     * @param deltaTime フレーム経過時間
     * @return キャッチ完了（オービットへ遷移すべき）なら true
     */
    bool UpdatePullMovement(const Irufemi::TransformComponent* targetTransform, float sharedOrbitPhase, float pullSpeed,
                            float catchDistSq, float deltaTime);

    /**
     * @brief プレイヤー周辺での公転位置・姿勢を無重力慣性ラグ付きで更新する
     * @param targetTransform 自機のTransformコンポーネント（位置・向き）
     * @param cartDelta レール前進（PlayerCart）による今フレームのワールド移動量
     * @param orbitSpeed 公転角速度
     * @param deltaTime フレーム経過時間
     */
    void UpdatePlayerOrbit(const Irufemi::TransformComponent* targetTransform, const Irufemi::Vector3& cartDelta,
                           float orbitSpeed, float deltaTime);

    /**
     * @brief ボス周辺でのシールド公転位置・姿勢を更新する
     * @param targetPos 公転中心位置
     * @param currentRadiusBase 基準公転半径
     * @param shieldRotationSpeed 回転速度倍率
     * @param deltaTime フレーム経過時間
     */
    void UpdateBossShieldOrbit(const Irufemi::Vector3& targetPos, float currentRadiusBase, float shieldRotationSpeed,
                               float deltaTime);

    /**
     * @brief 中堅敵など非ボス用シールド公転半径の個別オーバーライドを設定する（0以下でデフォルトボス半径を使用）
     * @param radius 個別公転半径
     */
    void SetBossOrbitRadiusOverride(float radius) {
        bossOrbitRadiusOverride_ = radius;
    }

    /**
     * @brief 投擲移動を更新し、最大飛翔距離を超過したかを判定する
     * @param throwSpeed 投擲速度
     * @param maxDistSq 最大飛翔距離の二乗
     * @param deltaTime フレーム経過時間
     * @param[out] outPos 更新後のワールド座標
     * @return 最大飛翔距離を超過した（消滅すべき）なら true
     */
    bool UpdateThrownMovement(float throwSpeed, float maxDistSq, float deltaTime, Irufemi::Vector3& outPos);

    /**
     * @brief ガレキ破壊時の演出（パーティクルエフェクト＋Voxel破砕爆発）を再生する
     * @param hitPos 破壊・着弾中心のワールド座標
     */
    void PlayBreakEffect(const Irufemi::Vector3& hitPos);

    /// @brief 着弾エフェクトキーを取得する
    const std::string& GetHitEffectKey() const {
        return hitEffectKey_;
    }
    /// @brief 破砕爆発用モデルパスの取得・設定を行う
    const std::string& GetExplosionModelPath() const {
        return explosionModelPath_;
    }
    void SetExplosionModelPath(const std::string& path) {
        explosionModelPath_ = path;
    }
    /// @brief 投擲起点座標・投擲方向の取得および設定を行う
    const Irufemi::Vector3& GetThrowOrigin() const {
        return throwOrigin_;
    }
    const Irufemi::Vector3& GetThrowDirection() const {
        return throwDirection_;
    }
    void SetThrowOrigin(const Irufemi::Vector3& origin) {
        throwOrigin_ = origin;
    }
    /// @brief ボス周囲シールド公転の3軸初期角度・角速度・半径オフセットを設定する
    /// @param angleX 初期X軸回転角
    /// @param angleY 初期Y軸回転角
    /// @param angleZ 初期Z軸回転角
    /// @param speedX X軸角速度
    /// @param speedY Y軸角速度
    /// @param speedZ Z軸角速度
    /// @param radiusOffset 基準半径からのオフセット
    void SetBossOrbitParams(float angleX, float angleY, float angleZ, float speedX, float speedY, float speedZ,
                            float radiusOffset);

private:
    DebrisState state_ = DebrisState::Idle;
    bool hasConsumedHit_ = false; ///< ヒット判定の消費フラグ (多重ダメージ防止用)

    int32_t virtualId_ = -1;
    int32_t variationIndex_ = -1;
    DebrisManagerComponent* manager_ = nullptr;

    // 追従・目標用の対象
    std::weak_ptr<Irufemi::GameObject> targetObject_;
    // 投擲元（オーナー/Instigator）
    std::weak_ptr<Irufemi::GameObject> ownerObject_;

    /// @brief 親マネージャーから各種ガレキ挙動・演出・スケールパラメータを取得するヘルパー群
    float GetPullSpeed() const;
    float GetThrowSpeed() const;
    float GetOrbitSpeed() const;
    float GetCameraShakeIntensity() const;
    int32_t GetCameraShakeDurationFrames() const;
    Irufemi::Vector4 GetPlayerAuraColor() const;
    Irufemi::Vector4 GetBossAuraColor() const;
    float GetCatchDistanceSq() const;
    float GetBossShieldRadius() const;
    float GetPullYOffset() const;
    float GetOrbitScaleMultiplier() const;
    float GetThrownScaleMultiplier() const;
    float GetOrbitAuraScaleRatio() const;
    float GetPullAuraScaleRatio() const;
    float GetThrownAuraScaleRatio() const;
    float GetOrbitSideXScale() const;
    float GetOrbitFrontZScale() const;
    float GetOrbitBackZScale() const;

    /**
     * @brief フィールド配置時の個体ベーススケールを未記録なら記録する
     */
    void CaptureBaseScaleIfNeeded();

    /**
     * @brief 個体ベーススケールに倍率を掛けて Transform へ反映する
     * @param multiplier ベーススケールに対する倍率
     */
    void ApplyScaleMultiplier(float multiplier);

    /**
     * @brief 指定角度・半径・段に対する自機基準Haloスロットのワールドオフセットを算出する（引き寄せ着地・周回共通）
     */
    Irufemi::Vector3 ComputeHaloWorldOffset(const Irufemi::TransformComponent* targetTransform, float angle,
                                            float radius, int32_t tier, float bobPhase) const;

    // Orbit Radiusは動的に設定されるためローカルに保持
    float orbitRadius_ = 2.0f;
    float currentOrbitRadius_ = 2.0f; ///< 遷移スムージング用の現在公転半径 (ワープ防止)

    // Halo スロット整列 ＆ 無重力慣性追従（GRAVITY DAZE 風）
    float orbitSlotPhaseOffset_ = 0.0f;                    ///< 共有公転位相からの予約角度オフセット
    int32_t orbitTier_ = 0;                                ///< 2段Haloの段番号（0: 胸高さ, 1: 肩〜頭上）
    bool hasHaloSlot_ = false;                             ///< Haloスロット予約済みフラグ
    float targetOrbitAngle_ = 0.0f;                        ///< 再整列時の目標公転角
    bool hasTargetOrbitAngle_ = false;                     ///< 再整列目標角の有効フラグ
    Irufemi::Vector3 orbitAnchorPos_ = {0.0f, 0.0f, 0.0f}; ///< 無重力慣性ラグ付き追従アンカー
    bool hasOrbitAnchor_ = false;                          ///< 追従アンカー初期化済みフラグ

    // 重力圧縮スケーリング（Idle 1.0x 維持 → Orbiting 圧縮 → Thrown 高速復元）
    Irufemi::Vector3 baseScale_ = {0.85f, 0.85f, 0.85f}; ///< フィールド配置時の元の個体スケール
    bool hasBaseScale_ = false;                          ///< 個体ベーススケール記録済みフラグ
    float currentScaleMultiplier_ = 1.0f;                ///< 現在のスケール倍率
    float orbitBounceTimer_ = 0.0f;                      ///< 回収完了時の弾性スナップバウンス経過時間
    bool isOrbitBounceActive_ = false;                   ///< 回収バウンス再生中フラグ
    float thrownScaleTimer_ = 0.0f;                      ///< 投擲射出時の解放膨張経過時間
    float thrownStartScaleMultiplier_ = 0.45f;           ///< 投擲開始時点のスケール倍率

    // 内部状態
    float baseIdleY_ = 0.0f;
    float idleTimeY_ = 0.0f;
    float orbitAngle_ = 0.0f;
    float pullTimer_ = 0.0f;                                ///< 引き寄せ経過時間（3段階重力捕縛カーブ用）
    Irufemi::Vector3 pullStartOffset_ = {0.0f, 0.0f, 0.0f}; ///< 引き寄せ開始時の自機基準相対オフセット
    bool hasPullStartOffset_ = false;                       ///< 引き寄せ開始オフセット確定フラグ
    float pullArcSign_ = 1.0f;                              ///< 吸引カーブの横弧方向符号 (+1 / -1)
    Irufemi::Vector3 lastTargetPos_ = {0.0f, 0.0f, 0.0f};   ///< 自機移動量の結合用
    bool hasLastTargetPos_ = false;                         ///< 前フレーム自機位置キャッシュの有効フラグ
    Irufemi::Vector3 throwDirection_ = {0, 0, 0};
    Irufemi::Vector3 throwOrigin_ = {0, 0, 0};

    // ボス用Orbitパラメータ
    float bossOrbitAngleX_ = 0.0f;
    float bossOrbitAngleY_ = 0.0f;
    float bossOrbitAngleZ_ = 0.0f;
    float bossOrbitSpeedX_ = 0.0f;
    float bossOrbitSpeedY_ = 0.0f;
    float bossOrbitSpeedZ_ = 0.0f;
    float bossOrbitRadiusOffset_ = 0.0f;
    float bossOrbitRadiusOverride_ = -1.0f; ///< 非ボス（中堅シールド敵等）向けの個別公転半径（0以下で無効）

    std::string hitEffectKey_ = "Dust";
    std::string explosionModelPath_ = "resources/model/Debris/Generic/Debris_Generic.obj";
    std::weak_ptr<Irufemi::GameObject> effectManagerObj_;

    // 投擲時の重力光条トレイルオブジェクト（Niagara SpawnAttached方式）
    std::weak_ptr<Irufemi::GameObject> trailObj_;
};
