#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include "Core/Utility/ObjectPool.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include <memory>
#include <unordered_map>
#include <vector>

namespace Irufemi {
class TransformComponent;
}
namespace Irufemi {
class EffectMaskComponent;
}

/**
 * @class EnemySpawnerComponent
 * @brief 敵キャラクターのオブジェクトプール管理およびインスタンシング一括描画制御を行うスポナー
 * @details 複数の敵プレハブ（通常敵、急降下ドローン、偏差スナイパー等）ごとに ObjectPool と
 *          Irufemi::ModelBatchRendererComponent を保持し、ゼロアロケーションでの生成とドローコール削減を実現します。
 */
class EnemySpawnerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    EnemySpawnerComponent() = default;
    ~EnemySpawnerComponent() override;

    /**
     * @brief 初期化処理
     */
    void Initialize() override;

    /**
     * @brief 各プレハブプールの事前生成および事前確保を実行
     */
    void Start() override;

    /**
     * @brief 毎フレーム、アクティブな敵のワールド行列をバッチレンダラーへ一括収集
     */
    void Update() override;

    /**
     * @brief インスペクター向けプロパティの登録
     */
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "EnemySpawnerComponent";
    }

    /**
     * @brief 指定した座標・回転・スケール倍率でエネミーをスポーンする（デフォルトプレハブ）
     * @param[in] position スポーンワールド座標
     * @param[in] rotation スポーン回転角度
     * @param[in] scaleMultiplier スケール倍率
     * @return 生成またはプールから再利用された Irufemi::GameObject
     */
    Irufemi::GameObject* SpawnEnemy(const Irufemi::Vector3& position, const Irufemi::Vector3& rotation,
                                    float scaleMultiplier = 1.0f);

    /**
     * @brief 指定したプレハブ（JSON）に基づきエネミーをスポーンする（マルチモデルInstancing対応）
     * @param[in] prefabPath プレハブファイルのパス（例: resources/prefabs/Enemy_DiveDrone.json）
     * @param[in] position スポーンワールド座標
     * @param[in] rotation スポーン回転角度
     * @param[in] scaleMultiplier スケール倍率
     * @return 生成またはプールから再利用された Irufemi::GameObject
     */
    Irufemi::GameObject* SpawnEnemyByPrefab(const std::string& prefabPath, const Irufemi::Vector3& position,
                                            const Irufemi::Vector3& rotation, float scaleMultiplier = 1.0f);

    /**
     * @brief エネミーのモデルパスを取得する
     * @return モデルファイルパス
     */
    const std::string& GetEnemyModelPath() const {
        return enemyModelPath_;
    }
    /**
     * @brief エネミーのモデルパスを設定する
     * @param[in] path モデルファイルパス
     */
    void SetEnemyModelPath(const std::string& path) {
        enemyModelPath_ = path;
    }

    /**
     * @brief 基本エネミースケールを取得する
     * @return 基本スケール
     */
    const Irufemi::Vector3& GetBaseEnemyScale() const {
        return baseEnemyScale_;
    }
    /**
     * @brief 基本エネミースケールを設定する
     * @param[in] scale 基本スケール
     */
    void SetBaseEnemyScale(const Irufemi::Vector3& scale) {
        baseEnemyScale_ = scale;
    }

    /**
     * @brief 基本コライダー半径を取得する
     * @return 基本コライダー半径
     */
    float GetBaseColliderRadius() const {
        return baseColliderRadius_;
    }
    /**
     * @brief 基本コライダー半径を設定する
     * @param[in] radius 基本コライダー半径
     */
    void SetBaseColliderRadius(float radius) {
        baseColliderRadius_ = radius;
    }

    /**
     * @brief 指定したプレハブ（JSON）のオブジェクトプールおよびGPU Instancingバッチを事前確保する
     * @param[in] prefabPath プレハブパス
     * @param[in] poolSize プール最大数（0の場合はデフォルト値）
     */
    void PreloadPrefab(const std::string& prefabPath, uint32_t poolSize = 0);

    /**
     * @brief プレイヤー（自機カート）GameObjectを取得する（キャッシュ付き）
     */
    std::shared_ptr<Irufemi::GameObject> GetPlayerCartObject();

    /**
     * @brief ガレキマネージャーGameObjectを取得する（キャッシュ付き）
     */
    std::shared_ptr<Irufemi::GameObject> GetDebrisManagerObject();

private:
    /**
     * @struct PrefabPoolData
     * @brief 敵プレハブ種別ごとのモデルパスと基本スケール定義
     */
    struct PrefabPoolData {
        std::string prefabPath;
        std::string modelPath;
        Irufemi::Vector3 baseScale = {1.2f, 1.2f, 1.2f};
        float baseColliderRadius = 1.8f;
        Irufemi::Vector3 baseOBBSize = {1.0f, 1.0f, 1.0f};
        bool hasOBBCollider = false;
        std::shared_ptr<Irufemi::ModelBatchRendererComponent> batchRenderer;
        std::unique_ptr<Irufemi::ObjectPool<Irufemi::GameObject>> pool;
    };

    /// @brief 指定プレハブのプールデータを取得または新規作成する
    /// @param prefabPath プレハブファイルパス
    /// @param poolSize プール最大数（0の場合はデフォルト値）
    /// @return プレハブプールデータへのポインタ
    PrefabPoolData* GetOrCreatePrefabPool(const std::string& prefabPath, uint32_t poolSize = 0);

private:
    int32_t maxEnemies_ = 50;
    std::string enemyModelPath_ = "Enemy_GravityGolem_A/SM_Enemy_GravityGolem_A.obj";
    std::string enemyPrefabPath_ = "resources/prefabs/Enemy_GravityGolem.json";
    Irufemi::Vector3 baseEnemyScale_ = {1.2f, 1.2f, 1.2f};
    float baseColliderRadius_ = 2.0f;

    std::unordered_map<std::string, std::unique_ptr<PrefabPoolData>> prefabPools_;
    std::weak_ptr<Irufemi::GameObject> playerCartObj_;
    std::weak_ptr<Irufemi::GameObject> debrisManagerObj_;
    /**
     * @struct ActiveEnemyInfo
     * @brief スポーン済み敵の主要コンポーネント参照をキャッシュする構造体
     */
    struct ActiveEnemyInfo {
        Irufemi::GameObject* enemyObj = nullptr;
        Irufemi::TransformComponent* transform = nullptr;
        Irufemi::EffectMaskComponent* effectMask = nullptr;
        Irufemi::ModelBatchRendererComponent* batchRenderer = nullptr;
        std::string prefabPath;
        Irufemi::ObjectPool<Irufemi::GameObject>::Handle handle;
    };
    std::unordered_map<uint64_t, ActiveEnemyInfo> activeEnemyHandles_;
};
