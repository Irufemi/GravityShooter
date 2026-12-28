#pragma once
#include <vector>
#include <cstdint>
#include <unordered_set>
#include <memory>
#include <string>
#include <shared_mutex>
#include <future>
#include <utility>
#include "Renderer/Object/Line/LineClass.h"
#include "Core/Math/Vector3.h"
#include "Core/Shape/LinePrimitive.h"
#include "Physics/Collision/DynamicBVH.h"
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"
#include "Core/Utility/Synchronized.h"

namespace Irufemi {
class ColliderComponent;
class GameObject;
} // namespace Irufemi

/**
 * @namespace Irufemi::Collision
 * @brief 空間分割(Dynamic BVH)および衝突検出機能を提供する名前空間
 */
namespace Irufemi::Collision {
struct CollisionResult;
}

namespace Irufemi {

/**
 * @struct RaycastHit
 * @brief レイキャスト衝突判定のヒット結果（衝突オブジェクト・コライダー・交点・距離）
 */
struct RaycastHit {
    bool isHit = false;
    Irufemi::GameObject* hitObject = nullptr;
    Irufemi::ColliderComponent* hitCollider = nullptr;
    Irufemi::Vector3 hitPoint;
    float distance = 0.0f;
};

class ThreadPool;
class DebugPrimitiveRenderer;
class Line3DBatch;
enum class DebugCategory : uint32_t;

/**
 * @class CollisionManager
 * @brief シーン内のすべての当たり判定を管理し、衝突判定を処理するマネージャ
 */
class CollisionManager {
public:
    /// @brief コンストラクタ・デストラクタ
    CollisionManager() = default;
    ~CollisionManager();

    /// @brief 初期化
    /// @param[in] debugRenderer デバッグ描画用のレンダラーポインタ
    void Initialize(Irufemi::DebugPrimitiveRenderer* debugRenderer);

    /// @brief 登録されたコライダーをすべてクリアする（シーン切り替え時などに呼ぶ）
    void Clear();

    /// @brief コライダーを登録する
    void RegisterCollider(Irufemi::ColliderComponent* collider);

    /// @brief コライダーの登録を解除する
    void UnregisterCollider(Irufemi::ColliderComponent* collider);

    /// @brief 溜まった追加・削除キューを処理する
    void FlushPendingCommands();

    /// @brief 毎フレーム呼ばれ、登録された全ペアの判定を行う
    void CheckAllCollisions();

    /**
     * @brief 空間分割ツリー（DynamicBVH）を再構築してバランスを最適化する
     * @details シーンロード完了直後や大量オブジェクト配置後などに明示的に呼び出すことも可能です。
     */
    void RebuildBVH();

    /// @brief 全コライダーのデバッグ線を描画する
    void DrawDebug(Irufemi::GameObject* selectedObject = nullptr);

    /// @brief デバッグ描画フラグのポインタを取得する（ImGui用）
    bool* GetIsDrawDebugLinePtr() {
        return &isDrawDebugLine_;
    }

    // --- 動的レイヤー管理 ---
    /**
     * @brief LoadLayers を実行する。
     */
    void LoadLayers(const std::string& filepath);
    /**
     * @brief SaveLayers を実行する。
     */
    void SaveLayers(const std::string& filepath);
    /**
     * @brief LayerNames を取得する。
     * @return 取得された LayerNames
     */
    const std::vector<std::string>& GetLayerNames() const {
        return layerNames_;
    }
    /**
     * @brief AddLayer を実行する。
     */
    void AddLayer(const std::string& name);
    /**
     * @brief RemoveLayer を実行する。
     */
    void RemoveLayer(int32_t index);
    /**
     * @brief RenameLayer を実行する。
     */
    void RenameLayer(int32_t index, const std::string& name);

    /// @brief レイヤー名からビットマスクを取得する
    uint32_t GetLayerMask(const std::string& name) const;

    // --- レイキャスト ---
    /// @brief シーン内の全コライダーに対してレイを飛ばし、最も近いオブジェクトを返す
    /// @param ray 飛ばすレイ
    /// @param hitInfo 結果が格納される構造体
    /// @param maxDistance 判定する最大距離
    /// @param layerMask 判定対象とするレイヤーのビットマスク
    /// @param ignoreObject 判定から除外するオブジェクト（自分自身を無視するためなど）
    /// @return 何かに当たった場合はtrue
    bool Raycast(const Irufemi::Ray& ray, RaycastHit& hitInfo, float maxDistance = 1000.0f,
                 uint32_t layerMask = 0xFFFFFFFF, Irufemi::GameObject* ignoreObject = nullptr);

    /// @brief BVHに対してAABBのクエリを行い、交差するコライダーを取得する
    void QueryAABB(const Irufemi::AABB& aabb, std::vector<Irufemi::ColliderComponent*>& outHits) const;

    /**
     * @brief スレッドプールを利用した非同期レイキャスト
     * @param pool 使用するエンジンのThreadPool
     * @return 判定結果とHitInfoのペアを返すstd::future
     */
    std::future<std::pair<bool, RaycastHit>> RaycastAsync(Irufemi::ThreadPool* pool, const Irufemi::Ray& ray,
                                                          float maxDistance = 1000.0f, uint32_t layerMask = 0xFFFFFFFF,
                                                          Irufemi::GameObject* ignoreObject = nullptr);

    /// @brief デバッグ用のレイを描画キューに追加する
    void DrawDebugRay(const Irufemi::Ray& ray, float distance, const Irufemi::Vector4& color = {1, 0, 0, 1});

    /// @brief デバッグ用のAABBを描画キューに追加する
    void DrawDebugAABB(const Irufemi::AABB& aabb, const Irufemi::Vector4& color = {1, 0, 0, 1},
                       Irufemi::DebugCategory category = Irufemi::DebugCategory::Collision);

private:
    CollisionManager(const CollisionManager&) = delete;
    CollisionManager& operator=(const CollisionManager&) = delete;

    /** @brief マルチスレッドからの物理クエリを安全に行うためのRead-Writeロック */
    mutable std::shared_mutex collidersMutex_;
    std::vector<Irufemi::ColliderComponent*> colliders_;

    // --- 遅延登録用キュー ---
    struct PendingRemove {
        Irufemi::ColliderComponent* collider;
        int32_t bvhNodeId;
    };
    /**
     * @struct PendingCommands
     * @brief スレッドセーフな遅延追加・遅延削除コライダーコマンドのキュー構造体
     */
    struct PendingCommands {
        std::vector<Irufemi::ColliderComponent*> adds;
        std::vector<PendingRemove> removes;
    };
    Irufemi::Synchronized<PendingCommands, std::mutex> pendingCommands_; ///< 遅延コマンド操作用（スレッドセーフ）

    std::unique_ptr<Irufemi::Line3DBatch> debugLine_ = nullptr;
    Irufemi::DebugPrimitiveRenderer* debugPrimitiveRenderer_ = nullptr;
    bool isInitialized_ = false; ///< 初期化済みフラグ（多重初期化・多重ディスクI/O防止用）

    // --- デバッグ・クエリ用キャッシュ ---
    std::vector<Irufemi::ColliderComponent*> debugRemoveList_;     ///< DrawDebug時の削除リスト（ヒープ割当回避用）
    std::vector<Irufemi::ColliderComponent*> potentialHitsBuffer_; ///< CheckAllCollisions用再利用バッファ

    // レイヤー名（最大32個）
    std::vector<std::string> layerNames_;
    std::string layerConfigFilePath_ = "resources/Config/layers.json";

    bool isDrawDebugLine_ = true;

    // Raycast描画キャッシュ
    struct DebugRayInfo {
        Irufemi::Ray ray;
        float distance;
        Irufemi::Vector4 color;
    };
    std::mutex debugRaysMutex_;
    std::vector<DebugRayInfo> debugRays_;

    // 前フレームの衝突ペアを保持（Enter / Stay / Exit 用）
    struct ColliderPairHash {
        /// @brief コライダーポインタペアのハッシュ値を算出する
        /// @param[in] pair ハッシュ対象のコライダーペア
        /// @return 算出されたハッシュ値
        size_t
        operator()(const std::pair<Irufemi::ColliderComponent*, Irufemi::ColliderComponent*>& pair) const noexcept {
            uint64_t a = reinterpret_cast<uintptr_t>(pair.first);
            uint64_t b = reinterpret_cast<uintptr_t>(pair.second);
            // 64-bit 整数ミックスハッシュ (SplitMix64)
            uint64_t h = a ^ (b + 0x517cc1b727220a95ULL + (a << 6) + (a >> 2));
            return static_cast<size_t>(h);
        }
    };
    using CollisionPairSet =
        std::unordered_set<std::pair<Irufemi::ColliderComponent*, Irufemi::ColliderComponent*>, ColliderPairHash>;

    CollisionPairSet previousCollisions_;
    CollisionPairSet currentCollisions_;

    Irufemi::DynamicBVH dynamicBVH_;

    /**
     * @brief 2つのコライダー間の Narrow Phase（形状別詳細交差判定）を実行する
     * @param colA コライダーA
     * @param colB コライダーB
     * @param outResult 判定結果を出力する構造体
     */
    void CheckNarrowPhase(Irufemi::ColliderComponent* colA, Irufemi::ColliderComponent* colB,
                          Irufemi::Collision::CollisionResult& outResult) const;

    /**
     * @brief 衝突イベント（Enter / Stay）をコールバックおよびGameObjectへ通知する
     * @param colA コライダーA
     * @param colB コライダーB
     * @param result 衝突結果
     * @param isNewHit 新規衝突(Enter)か継続衝突(Stay)か
     */
    void DispatchCollisionEvents(Irufemi::ColliderComponent* colA, Irufemi::ColliderComponent* colB,
                                 const Irufemi::Collision::CollisionResult& result, bool isNewHit);

    /**
     * @brief 非トリガーコライダー同士のキネマティック押し戻し処理を実行する
     * @param colA コライダーA
     * @param colB コライダーB
     * @param result 衝突結果
     */
    void ResolveKinematicCollision(Irufemi::ColliderComponent* colA, Irufemi::ColliderComponent* colB,
                                   const Irufemi::Collision::CollisionResult& result);
};

} // namespace Irufemi
