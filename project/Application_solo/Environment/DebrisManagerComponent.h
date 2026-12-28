#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include <memory>
#include <mutex>
#include <vector>
#include <queue>
#include <string>

namespace Irufemi {
class GameObject;
class VirtualEntityManagerComponent;
class EffectMaskComponent;
} // namespace Irufemi
class DebrisComponent;
enum class DebrisState;

/**
 * @struct PullCandidateInfo
 * @brief 引き寄せ対象（SSOT）の選定結果。実引き寄せ・ARガイド・スポットライトで共有する
 */
struct PullCandidateInfo {
    bool isValid = false;
    std::weak_ptr<Irufemi::GameObject> activeObj; ///< 実体化済み Idle ガレキ
    int32_t virtualId = -1;                       ///< 未実体化の仮想インスタンスID
    int32_t variationIndex = -1;                  ///< バリエーション番号
    Irufemi::Vector3 worldPos{0.0f, 0.0f, 0.0f};  ///< ワールド座標
    Irufemi::Vector2 uiPos{0.0f, 0.0f};           ///< 投影済みUI論理座標
    bool isInScreen = false;                      ///< カメラ視野内か
};

/**
 * @class DebrisManagerComponent
 * @brief ガレキの生成・プール管理・検索を行うコンポーネント
 */
class DebrisManagerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    DebrisManagerComponent() = default;
    ~DebrisManagerComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;
    /// @brief 毎フレームのガレキ更新・補充処理を行う
    void Update() override;
    /// @brief 描画状態の同期処理を行う
    void SyncRenderState() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "DebrisManagerComponent";
    }

    /**
     * @brief プールからガレキを1つ取り出す
     * @param[in] variationIndex バリエーションインデックス（デフォルト: 0）
     */
    std::shared_ptr<Irufemi::GameObject> GetDebris(int32_t variationIndex = 0);

    /**
     * @brief プールから特定のバリエーションIDのガレキを1つ取り出す
     * @param[in] variationId バリエーションID文字列
     */
    std::shared_ptr<Irufemi::GameObject> GetDebris(const std::string& variationId);

    /**
     * @brief ガレキをプールに返却する（即時）
     */
    void ReleaseDebris(std::shared_ptr<Irufemi::GameObject> debris);

    /**
     * @brief ガレキをプール返却キューに積む（Update中の安全な削除用）
     */
    void MarkForRelease(std::shared_ptr<Irufemi::GameObject> debris);

    /**
     * @brief 仮想ガレキデータの完全削除をキューに積む（Update中の安全な削除用）
     */
    void MarkForDestroy(int32_t virtualId, int32_t variationIndex);

    /// @brief 指定ステートの管理リストへガレキを登録・解除する
    /// @param debris 対象のガレキコンポーネント
    /// @param state 登録・解除対象のステート
    void RegisterDebris(DebrisComponent* debris, DebrisState state);
    void UnregisterDebris(DebrisComponent* debris, DebrisState state);

    /// @brief プレイヤーからの引き寄せ処理用：指定座標から一番近い未昇格のがれきを実体化して返す
    /// @param pos 検索基準座標
    /// @param radius 最大検索半径
    /// @return 実体化されたガレキGameObject（見つからない場合は nullptr）
    std::shared_ptr<Irufemi::GameObject> ExtractNearestIdleDebris(const Irufemi::Vector3& pos, float radius);

    /// @brief 仮想ガレキの破壊を通知し、管理データを更新する
    /// @param virtualId 仮想インスタンスID
    /// @param variationIndex バリエーションインデックス
    void NotifyDestroyed(int32_t virtualId, int32_t variationIndex);

    /**
     * @brief 開幕直後の初期ガレキクラスターをスプライン沿いに事前配置する
     */
    void EnsureInitialClustersSpawned();

    /**
     * @brief プール枯渇時用：一番遠いIdle状態のがれきを強制降格して枠を空ける
     * @param fromPos 基準となる座標
     * @return 降格に成功した場合は true
     */
    bool DemoteFarthestIdleDebris(const Irufemi::Vector3& fromPos);

    /**
     * @brief カメラ視界内・中央寄り・手前優先で最良の引き寄せ候補1個を選出する（SSOT）
     * @param playerPos プレイヤーのワールド座標
     * @param maxRadius 最大引き寄せ半径
     * @return 選出結果（見つからない場合は isValid = false）
     */
    PullCandidateInfo SelectBestPullCandidate(const Irufemi::Vector3& playerPos, float maxRadius) const;

    /**
     * @brief SelectBestPullCandidate で選出したまさにその1個を抽出（必要時Promote）して返す
     * @param candidate 選出済み候補
     * @param fromPos プレイヤー位置（プール満杯時の最遠Demote基準）
     * @return 抽出された GameObject（失敗時は nullptr）
     */
    std::shared_ptr<Irufemi::GameObject> ExtractCandidate(const PullCandidateInfo& candidate,
                                                          const Irufemi::Vector3& fromPos);

    /**
     * @brief 指定ワールド座標へ有機的姿勢・指定スケール倍率でガレキを1個配置する
     * @param worldPos 配置するワールド座標
     * @param scaleMultiplier 基本スケールに対する倍率（大小揺らぎ演出用）
     * @param specificVariationId 特定バリエーションID（空なら重み付きランダム）
     */
    void SpawnDebrisAt(const Irufemi::Vector3& worldPos, float scaleMultiplier = 1.0f,
                       const std::string& specificVariationId = "");

    /**
     * @brief 指定座標の周辺にガレキ（破片）をまとめてスポーンする（敵撃破時・ボス被弾時用）
     * @param centerPos スポーンの中心座標（ワールド座標）
     * @param count 生成する個数
     * @param spreadRadius 飛び散る半径
     * @param specificVariationId 特定のバリエーションIDを指定して生成する場合（空文字列の場合は通常ランダム）
     */
    void SpawnDebrisCluster(const Irufemi::Vector3& centerPos, int32_t count = 3, float spreadRadius = 4.0f,
                            const std::string& specificVariationId = "");

    /**
     * @brief 敵撃破時用：プレイヤー方向への手前バイアスを持ってガレキを散乱スポーンする
     * @param origin 敵撃破位置（ワールド座標）
     * @param targetPlayerPos プレイヤー機体の現在位置
     * @param count 生成する個数
     * @param spreadRadius 飛び散り半径
     * @param forwardBias プレイヤー方向（手前）へ寄せる最大距離 (m)
     * @param specificVariationId 特定のバリエーションIDを指定して生成する場合（空文字列の場合は通常ランダム）
     */
    void SpawnDebrisBurst(const Irufemi::Vector3& origin, const Irufemi::Vector3& targetPlayerPos, int32_t count = 2,
                          float spreadRadius = 3.5f, float forwardBias = 10.0f,
                          const std::string& specificVariationId = "");

    /**
     * @brief 自機の前方にガレキを一定個数スポーンする
     * @param count 生成する個数
     */
    void SpawnDebrisInFrontOfPlayer(int32_t count);

    /**
     * @brief フィールド上の全てのガレキを回収・消去する（ベンチマークリセット用）
     */
    void ClearAllDebris();

    /**
     * @brief ステージ切替・破棄時に仮想ガレキ用メモリ配列・キュー・エフェクトプールを一括解放＆シュリンクする
     * @param[in] clearVirtualInstances true の場合、VirtualEntityManager 上の未昇格インスタンスも除去する（OnDestroy
     * 時は false）
     */
    void ReleasePooledMemory(bool clearVirtualInstances = true);

    /// @brief ガレキの移動速度・ダメージ・オーラ色・判定距離などの各種パラメータを取得するゲッター群
    float GetDebrisPullSpeed() const {
        return debrisPullSpeed_;
    }
    float GetDebrisThrowSpeed() const {
        return debrisThrowSpeed_;
    }
    float GetDebrisOrbitSpeed() const {
        return debrisOrbitSpeed_;
    }
    float GetDebrisOrbitRadius() const {
        return debrisOrbitRadius_;
    }
    float GetDebrisDamage() const {
        return debrisDamage_;
    }
    float GetDebrisEnemyDamage() const {
        return debrisEnemyDamage_;
    }
    float GetDebrisPullYOffset() const {
        return debrisPullYOffset_;
    }
    float GetCameraShakeIntensity() const {
        return cameraShakeIntensity_;
    }
    int32_t GetCameraShakeDurationFrames() const {
        return cameraShakeDurationFrames_;
    }
    Irufemi::Vector4 GetPlayerAuraColor() const {
        return playerAuraColor_;
    }
    Irufemi::Vector4 GetBossAuraColor() const {
        return bossAuraColor_;
    }
    Irufemi::Vector4 GetIdleAuraColor() const {
        return idleAuraColor_;
    }
    float GetCatchDistanceSq() const {
        return catchDistanceSq_;
    }
    float GetBossShieldRadius() const {
        return bossShieldRadius_;
    }

    /// @brief ガレキ基準スケール・当たり判定半径・オーラスケール・最大投擲距離二乗のゲッター群
    Irufemi::Vector3 GetDebrisBaseScale() const {
        return debrisBaseScale_;
    }
    float GetColliderRadius() const {
        return colliderRadius_;
    }
    Irufemi::Vector3 GetAuraScale() const {
        return auraScale_;
    }
    float GetMaxThrowDistanceSq() const {
        return maxThrowDistance_ * maxThrowDistance_;
    }

    /// @brief 重力圧縮スケーリング・オーラ倍率・楕円軌道係数のパラメータを取得するゲッター群
    float GetOrbitScaleMultiplier() const {
        return orbitScaleMultiplier_;
    }
    float GetThrownScaleMultiplier() const {
        return thrownScaleMultiplier_;
    }
    float GetOrbitAuraScaleRatio() const {
        return orbitAuraScaleRatio_;
    }
    float GetPullAuraScaleRatio() const {
        return pullAuraScaleRatio_;
    }
    float GetThrownAuraScaleRatio() const {
        return thrownAuraScaleRatio_;
    }
    float GetOrbitSideXScale() const {
        return orbitSideXScale_;
    }
    float GetOrbitFrontZScale() const {
        return orbitFrontZScale_;
    }
    float GetOrbitBackZScale() const {
        return orbitBackZScale_;
    }

    /**
     * @brief 前方ガレキ自動補充の有効/無効を設定する
     */
    void SetAutoSupplyEnabled(bool enabled) {
        autoSupplyEnabled_ = enabled;
    }

    /**
     * @brief 前方ガレキ自動補充が有効かどうかを取得する
     */
    bool IsAutoSupplyEnabled() const {
        return autoSupplyEnabled_;
    }

    /**
     * @brief 指定位置から最寄りの未回収（Idle）ガレキのワールド座標を検索する（スポットライト誘導用）
     * @param pos 検索基準座標
     * @param radius 最大検索半径
     * @param outPos 見つかったガレキのワールド座標出力先
     * @param forwardFilter 非nullの場合、この前方ベクトルに対して正の方向にあるガレキを優先検索
     * @return 見つかった場合 true
     */
    bool FindNearestIdleDebrisPosition(const Irufemi::Vector3& pos, float radius, Irufemi::Vector3& outPos,
                                       const Irufemi::Vector3* forwardFilter = nullptr) const;

private:
    /// @brief がれきのアニメーション用並行データ（Data-Oriented Parallel Array）
    struct DebrisAnimData {
        float baseIdleY = 0.0f;
        float idleTimeY = 0.0f;
    };

    // --- Data-Driven Variations ---
    struct DebrisVariation {
        std::string id;
        std::string modelPath;
        int32_t maxVirtualCount = 0;
        int32_t maxPoolSize = 0;
        int32_t spawnWeight = 1;
        Irufemi::VirtualEntityManagerComponent* virtualManager = nullptr;
        std::vector<DebrisAnimData> animDataList;
        std::queue<int32_t> activeIds;
        std::shared_ptr<Irufemi::GameObject> poolObject;
    };
    std::vector<DebrisVariation> variations_;

    // --- Debris Settings ---
    float debrisPullSpeed_ = 10.0f;
    float debrisThrowSpeed_ = 50.0f;
    float debrisOrbitSpeed_ = 2.0f;
    float debrisOrbitRadius_ = 2.0f;
    float debrisDamage_ = 10.0f;
    float debrisEnemyDamage_ = 100.0f;
    float debrisPullYOffset_ = 2.0f;
    float cameraShakeIntensity_ = 0.5f;
    int32_t cameraShakeDurationFrames_ = 10;
    Irufemi::Vector4 playerAuraColor_ = {0.0f, 0.8f, 1.0f, 0.4f};
    Irufemi::Vector4 bossAuraColor_ = {0.8f, 0.0f, 0.6f, 0.4f};
    Irufemi::Vector4 idleAuraColor_ = {0.6f, 0.2f, 1.0f, 0.4f};
    float idleDebrisSaturation_ = 1.0f;   ///< 未回収ガレキの彩度乗数 (0.0: 白黒, 1.0: 元テクスチャそのまま, >1.0: 強調)
    float activeDebrisSaturation_ = 1.0f; ///< 回収・周回・投擲中ガレキの彩度乗数 (0.0: 白黒, 1.0: 元テクスチャそのまま)
    float catchDistanceSq_ = 25.0f;       ///< キャッチ判定の二乗距離 (半径5.0m相当、公転軌道2〜4mを確実に包摂)
    float bossShieldRadius_ = 8.0f;

    Irufemi::Vector3 debrisBaseScale_ = {0.85f, 0.85f, 0.85f};
    float colliderRadius_ = 0.65f;
    Irufemi::Vector3 auraScale_ = {2.2f, 2.2f, 2.2f};
    float maxThrowDistance_ = 1500.0f;

    // --- Gravitational Compression & 3C Orbit Framing Settings ---
    float orbitScaleMultiplier_ = 0.45f;  ///< 自機周回時の重力圧縮スケール倍率（Idle=1.0x維持）
    float thrownScaleMultiplier_ = 1.05f; ///< 投擲射出時のエネルギー解放スケール倍率
    float orbitAuraScaleRatio_ = 0.58f;   ///< 自機周回時のオーラ球タイト化倍率
    float pullAuraScaleRatio_ = 0.62f;    ///< 引き寄せ中のオーラ球倍率
    float thrownAuraScaleRatio_ = 0.72f;  ///< 投擲中のオーラ球倍率
    float orbitSideXScale_ = 1.08f;       ///< 周回楕円の左右（X）拡張係数
    float orbitFrontZScale_ = 0.85f;      ///< 周回楕円の前方（+Z）係数
    float orbitBackZScale_ = 0.55f;       ///< 周回楕円のカメラ側背面（-Z）扁平圧縮係数

    // --- Capture Ripple (3D Billboard Plane + EffectMask) Pool ---
    struct CaptureRippleInstance {
        std::shared_ptr<Irufemi::GameObject> obj;
        Irufemi::EffectMaskComponent* maskComp = nullptr;
        Irufemi::Vector3 worldPos{0.0f, 0.0f, 0.0f};
        bool isActive = false;
        float elapsed = 0.0f;
        float duration = 0.34f;
    };
    std::vector<CaptureRippleInstance> captureRipplePool_;
    float captureRippleWorldRadius_ = 1.8f; ///< 局所重力波紋Planeのワールド半径 (m)
    float captureRippleDuration_ = 0.34f;   ///< 局所重力波紋の再生時間 (秒)
    float captureRippleIntensity_ = 0.095f; ///< 局所重力波紋の歪曲強度
    float captureRippleChromatic_ = 0.028f; ///< 局所重力波紋の色収差強度

    /**
     * @brief 引き寄せ中のガレキへ空いている最適な周回Haloスロット（相対位相・段）を割り当てる
     * @param debris 割り当て対象のガレキコンポーネント
     */
    void AssignHaloSlotForPull(DebrisComponent* debris);

    /**
     * @brief 共有公転基準位相を取得する
     */
    float GetSharedOrbitPhase() const {
        return sharedOrbitPhase_;
    }

    // --- Auto Supply Settings (スプライン基準・補給クラスター方式) ---
    bool autoSupplyEnabled_ = true;         ///< 前方ガレキの補給クラスター配置を有効にするか
    int32_t targetFieldCount_ = 12;         ///< フィールド上に維持する最大目安ガレキ数
    float supplyCheckInterval_ = 0.5f;      ///< 補充・リサイクルチェック間隔（秒）
    float supplyTimer_ = 0.0f;              ///< チェックタイマー
    float recycleBehindDistance_ = 25.0f;   ///< 自機後方何メートルで回収するか
    float clusterSpawnInterval_ = 150.0f;   ///< 補給クラスターを配置するレール進行距離間隔 (m)
    float nextClusterSpawnDist_ = 0.0f;     ///< 次回クラスター配置トリガー距離 (m)
    bool hasInitialClusterSpawned_ = false; ///< 開幕初期クラスター配置済みフラグ

    // --- Shared Halo Orbit State (GRAVITY DAZE 風 動的等間隔リング管理) ---
    float sharedOrbitPhase_ = 0.0f;                          ///< 自機周囲Haloリングの共通公転位相（ラジアン）
    Irufemi::Vector3 prevCartWorldPos_ = {0.0f, 0.0f, 0.0f}; ///< PlayerCart前フレームワールド座標（レール前進同期用）
    bool hasPrevCartWorldPos_ = false;                       ///< PlayerCart前フレーム座標の有効フラグ

    std::vector<std::shared_ptr<Irufemi::GameObject>> pendingReleases_;
    std::vector<std::pair<int32_t, int32_t>> pendingDestroys_;

    /// @brief 引き寄せ中ガレキの一括移動更新を行う
    /// @param deltaTime 経過時間（秒）
    void UpdatePulledDebris(float deltaTime);
    /// @brief プレイヤー周回中ガレキの一括軌道更新を行う
    /// @param deltaTime 経過時間（秒）
    /// @param cartDelta レール移動による前フレームからの差分ベクトル
    void UpdateOrbitingDebris(float deltaTime, const Irufemi::Vector3& cartDelta);
    /// @brief ボス周回シールドガレキの一括軌道更新を行う
    /// @param deltaTime 経過時間（秒）
    void UpdateBossOrbitingDebris(float deltaTime);
    /// @brief 投擲飛翔中ガレキの一括移動・寿命更新を行う
    /// @param deltaTime 経過時間（秒）
    void UpdateThrownDebris(float deltaTime);
    /// @brief 捕縛時の局所重力波紋エフェクトプールを初期化する
    void InitializeCaptureRipplePool();
    /// @brief 指定ワールド座標に捕縛波紋エフェクトを発生させる
    /// @param worldPos 発生ワールド座標
    void SpawnCaptureRipple(const Irufemi::Vector3& worldPos);
    /// @brief 再生中の捕縛波紋エフェクト群を更新する
    /// @param deltaTime 経過時間（秒）
    /// @param cartDelta レール移動差分ベクトル
    void UpdateCaptureRipples(float deltaTime, const Irufemi::Vector3& cartDelta);
    /// @brief 全ての捕縛波紋エフェクトをリセット・非アクティブ化する
    void ResetAllCaptureRipples();
    /// @brief 破砕ボクセルプールを初回のみ事前確保する
    void ReserveVoxelPoolsOnce();
    /// @brief 上限を超過した仮想ガレキインスタンスを整理・間引きする
    /// @param var 対象のバリエーションデータ
    void TrimExcessVirtualInstances(DebrisVariation& var);
    /// @brief 出現重みに基づきガレキのバリエーションインデックスを抽選する
    /// @return 選択されたバリエーションインデックス
    int32_t SelectWeightedVariationIndex() const;
    /// @brief 指定ステートに対応する管理リストを取得する
    /// @param state ガレキステート
    /// @return 対応リストへのポインタ（該当なしの場合は nullptr）
    std::vector<std::weak_ptr<Irufemi::GameObject>>* GetDebrisList(DebrisState state);

    bool hasReservedVoxelPools_ = false; ///< ボクセルプール事前確保済みフラグ（Initialize/Start間の重複防止）

    mutable std::mutex debrisListsMutex_; ///< BaseSceneの並列Update下でのリスト競合防止用ミューテックス
    std::vector<std::weak_ptr<Irufemi::GameObject>> pulledDebris_;
    std::vector<std::weak_ptr<Irufemi::GameObject>> orbitingDebris_;
    std::vector<std::weak_ptr<Irufemi::GameObject>> bossOrbitingDebris_;
    std::vector<std::weak_ptr<Irufemi::GameObject>> thrownDebris_;
    std::vector<std::weak_ptr<Irufemi::GameObject>> activeIdleDebris_; ///< 実体化されているIdle状態のがれきリスト
};
