#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include "Core/Shape/Sphere.h"
#include "Core/Math/Geometry/AABB.h"
#include <memory>
#include <vector>

namespace Irufemi {
class GameObject;
}
namespace Irufemi {
class VirtualEntityManagerComponent;
}
namespace Irufemi {
class ColliderComponent;
}
class PlayerHealthComponent;
class DestructibleEnvironmentComponent;
class DebrisComponent;

/**
 * @class BossBulletManagerComponent
 * @brief ボス弾幕の仮想エンティティ管理・一括更新・衝突判定を担うコンポーネント
 */
class BossBulletManagerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    BossBulletManagerComponent();
    ~BossBulletManagerComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;
    /// @brief 毎フレームの更新処理を行う
    void Update() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;

    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "BossBulletManagerComponent";
    }

    static constexpr int32_t kDefaultMaxBullets = 2000;
    static constexpr float kDefaultLifeTime = 5.0f;
    static constexpr float kDefaultHitRadius = 0.5f;

    /// @brief 攻撃対象となるプレイヤーのGameObject IDを設定する
    /// @param id プレイヤーのGameObject ID
    void SetTargetPlayerID(uint64_t id) {
        targetPlayerID_ = id;
    }

    /**
     * @brief シーン読み込み時等にIDの付け替えが発生した際のコールバック
     * @param idMap 旧IDと新IDの対応マップ
     */
    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

    /**
     * @brief 指定した座標と速度で弾を発射する
     */
    void SpawnBullet(const Irufemi::Vector3& position, const Irufemi::Vector3& velocity);

    /**
     * @brief 弾の回収（寿命や被弾など）
     */
    void ReleaseBullet(int32_t virtualId);

    /**
     * @brief 自機撃破時、アクティブな全ボス弾を一括回収・消滅させる
     */
    void ClearAllBullets();

private:
    /**
     * @struct BossBulletData
     * @brief 個々のボス弾の速度と生存タイマーを保持するデータ構造体
     */
    struct BossBulletData {
        Irufemi::Vector3 velocity = {0.0f, 0.0f, 0.0f};
        float lifeTimer = 0.0f;
    };

    int32_t maxBullets_ = kDefaultMaxBullets;
    int32_t bulletDamage_ = 8; ///< プレイヤー命中時のダメージ量
    float defaultLifeTime_ = kDefaultLifeTime;
    Irufemi::Vector3 bulletScale_ = {0.5f, 0.5f, 0.5f};
    float hitRadius_ = kDefaultHitRadius;
    std::string hitEffectKey_ = "Dust";
    std::string bulletPrefabPath_ = "resources/prefabs/BossBullet.json";
    std::string bulletModelPath_ = "resources/model/BossDroneBullet/BossDroneBullet.obj";
    Irufemi::Vector4 bulletColor_ = {0.85f, 0.15f, 1.0f, 1.0f}; ///< ボス弾のカラー（鮮やかな紫色）
    /// @brief 攻撃対象となるプレイヤーのGameObject ID
    uint64_t targetPlayerID_ = 0;

    std::weak_ptr<Irufemi::VirtualEntityManagerComponent> virtualManager_;
    std::vector<BossBulletData> bulletDataList_;
    std::vector<int32_t> activeVirtualIds_;
    std::vector<Irufemi::ColliderComponent*> prefetchedColliders_;
    std::weak_ptr<Irufemi::GameObject> effectManagerObj_;

    /**
     * @struct CachedTargetProxy
     * @brief 衝突判定用にキャッシュされたプレイヤー対象コンポーネント参照群
     */
    struct CachedTargetProxy {
        Irufemi::ColliderComponent* collider = nullptr;
        Irufemi::GameObject* gameObject = nullptr;
        PlayerHealthComponent* playerHealth = nullptr;
        DestructibleEnvironmentComponent* destructible = nullptr;
        DebrisComponent* debris = nullptr;
        bool isEnvironment = false;
        bool isSphere = false;
        Irufemi::Sphere sphere{};
        Irufemi::AABB broadAABB{};
    };

    std::vector<CachedTargetProxy> targetProxies_;
};
