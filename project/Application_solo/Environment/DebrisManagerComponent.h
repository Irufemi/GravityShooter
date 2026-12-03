#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include <memory>
#include <vector>
#include <queue>
#include <string>

namespace Irufemi {
class GameObject;
}
namespace Irufemi {
class VirtualEntityManagerComponent;
}
class DebrisComponent;
enum class DebrisState;

// がれきのアニメーション用並行データ（Data-Oriented Parallel Array）
struct DebrisAnimData {
    float baseIdleY = 0.0f;
    float idleTimeY = 0.0f;
};

/**
 * @struct PullCandidateInfo
 * @brief 引き寄せ対象（SSOT）の選定結果。実引き寄せ・ARガイド・スポットライトで共有する
 */
struct PullCandidateInfo {
    bool isValid = false;
    std::weak_ptr<Irufemi::GameObject> activeObj; ///< 実体化済み Idle ガレキ
    int virtualId = -1;                           ///< 未実体化の仮想インスタンスID
    int variationIndex = -1;                      ///< バリエーション番号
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
    DebrisManagerComponent() = default;
    ~DebrisManagerComponent() override;

    void Initialize() override;
    void Start() override;
    void Update() override;
    void OnDestroy() override;
    void OnRegisterProperties() override;
    std::string GetComponentName() const override {
        return "DebrisManagerComponent";
    }

    /**
     * @brief プールからガレキを1つ取り出す
     * @param[in] variationIndex バリエーションインデックス（デフォルト: 0）
     */
    std::shared_ptr<Irufemi::GameObject> GetDebris(int variationIndex = 0);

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
    void MarkForDestroy(int virtualId, int variationIndex);

    void RegisterDebris(DebrisComponent* debris, DebrisState state);
    void UnregisterDebris(DebrisComponent* debris, DebrisState state);

    // プレイヤーからの引き寄せ処理用：指定座標から一番近い未昇格のがれきを実体化して返す
    std::shared_ptr<Irufemi::GameObject> ExtractNearestIdleDebris(const Irufemi::Vector3& pos, float radius);

    // 破壊通知
    void NotifyDestroyed(int virtualId, int variationIndex);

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
    void SpawnDebrisCluster(const Irufemi::Vector3& centerPos, int count = 3, float spreadRadius = 4.0f,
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
    void SpawnDebrisBurst(const Irufemi::Vector3& origin, const Irufemi::Vector3& targetPlayerPos, int count = 2,
                          float spreadRadius = 3.5f, float forwardBias = 10.0f,
                          const std::string& specificVariationId = "");

    /**
     * @brief 自機の前方にガレキを一定個数スポーンする
     * @param count 生成する個数
     */
    void SpawnDebrisInFrontOfPlayer(int count);

    /**
     * @brief フィールド上の全てのガレキを回収・消去する（ベンチマークリセット用）
     */
    void ClearAllDebris();

    // Debris パラメータのゲッター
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
    int GetCameraShakeDurationFrames() const {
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
    // --- Data-Driven Variations ---
    struct DebrisVariation {
        std::string id;
        std::string modelPath;
        int maxVirtualCount = 0;
        int maxPoolSize = 0;
        int spawnWeight = 1;
        Irufemi::VirtualEntityManagerComponent* virtualManager = nullptr;
        std::vector<DebrisAnimData> animDataList;
        std::queue<int> activeIds;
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
    int cameraShakeDurationFrames_ = 10;
    Irufemi::Vector4 playerAuraColor_ = {0.0f, 0.8f, 1.0f, 0.4f};
    Irufemi::Vector4 bossAuraColor_ = {0.8f, 0.0f, 0.6f, 0.4f};
    Irufemi::Vector4 idleAuraColor_ = {0.6f, 0.2f, 1.0f, 0.4f};
    float catchDistanceSq_ = 25.0f; ///< キャッチ判定の二乗距離 (半径5.0m相当、公転軌道2〜4mを確実に包摂)
    float bossShieldRadius_ = 8.0f;

    Irufemi::Vector3 debrisBaseScale_ = {0.85f, 0.85f, 0.85f};
    float colliderRadius_ = 0.65f;
    Irufemi::Vector3 auraScale_ = {2.2f, 2.2f, 2.2f};
    float maxThrowDistance_ = 1500.0f;

    // --- Auto Supply Settings (スプライン基準・補給クラスター方式) ---
    bool autoSupplyEnabled_ = true;         ///< 前方ガレキの補給クラスター配置を有効にするか
    int targetFieldCount_ = 12;             ///< フィールド上に維持する最大目安ガレキ数
    float supplyCheckInterval_ = 0.5f;      ///< 補充・リサイクルチェック間隔（秒）
    float supplyTimer_ = 0.0f;              ///< チェックタイマー
    float recycleBehindDistance_ = 25.0f;   ///< 自機後方何メートルで回収するか
    float clusterSpawnInterval_ = 150.0f;   ///< 補給クラスターを配置するレール進行距離間隔 (m)
    float nextClusterSpawnDist_ = 0.0f;     ///< 次回クラスター配置トリガー距離 (m)
    bool hasInitialClusterSpawned_ = false; ///< 開幕初期クラスター配置済みフラグ

    std::vector<std::shared_ptr<Irufemi::GameObject>> pendingReleases_;
    std::vector<std::pair<int, int>> pendingDestroys_;

    void UpdatePulledDebris(float deltaTime);
    void UpdateOrbitingDebris(float deltaTime);
    void UpdateBossOrbitingDebris(float deltaTime);
    void UpdateThrownDebris(float deltaTime);
    void TrimExcessVirtualInstances(DebrisVariation& var);
    std::vector<DebrisComponent*>* GetDebrisList(DebrisState state);

    std::vector<DebrisComponent*> pulledDebris_;
    std::vector<DebrisComponent*> orbitingDebris_;
    std::vector<DebrisComponent*> bossOrbitingDebris_;
    std::vector<DebrisComponent*> thrownDebris_;
    std::vector<DebrisComponent*> activeIdleDebris_; ///< 実体化されているIdle状態のがれきリスト
};
