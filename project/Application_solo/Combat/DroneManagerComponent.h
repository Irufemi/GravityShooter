#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Utility/ObjectPool.h"
#include <memory>
#include <vector>

namespace Irufemi {
class GameObject;
}
class BossBulletManagerComponent;
namespace Irufemi {
class EffectMaskComponent;
}
namespace Irufemi {
class ModelBatchRendererComponent;
}

/**
 * @class DroneManagerComponent
 * @brief ボス随伴ドローンの生成・周回制御・オブジェクトプール管理を担うコンポーネント
 */
class DroneManagerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    DroneManagerComponent();
    ~DroneManagerComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;
    /// @brief 毎フレームの更新処理を行う
    void Update() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "DroneManagerComponent";
    }
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;

    /**
     * @brief ドローンプールを事前構築する（ロード時ウォームアップ）
     */
    void WarmupPool();

    /**
     * @brief ボスの周囲にドローンを一斉展開する
     */
    void DeployDrones(std::weak_ptr<Irufemi::GameObject> boss, int32_t count, BossBulletManagerComponent* bulletMgr);

    /**
     * @brief ドローンを全回収する
     */
    void RecallAllDrones();

private:
    int32_t maxDrones_ = 50;
    std::unique_ptr<Irufemi::ObjectPool<Irufemi::GameObject>> dronePool_;

    /**
     * @struct DroneAnimData
     * @brief ドローンの周回角度と射撃クールダウンを保持するアニメーション状態構造体
     */
    struct DroneAnimData {
        float orbitAngle = 0.0f;
        float fireTimer = 0.0f;
    };

    /**
     * @struct ActiveDrone
     * @brief アクティブなドローンのプールハンドルとGameObject参照の組
     */
    struct ActiveDrone {
        Irufemi::ObjectPool<Irufemi::GameObject>::Handle handle;
        std::shared_ptr<Irufemi::GameObject> gameObject;
    };

    std::vector<ActiveDrone> activeDrones_;
    std::vector<DroneAnimData> animDataList_;

    std::weak_ptr<Irufemi::ModelBatchRendererComponent> batchRenderer_;
    std::weak_ptr<Irufemi::EffectMaskComponent> effectMask_;
    int32_t activeDroneCount_ = 0;

    // 定数パラメーター（インスペクターで調整可能にすることも可）
    float orbitRadius_ = 15.0f;
    float orbitSpeed_ = 1.0f;
    float fireInterval_ = 3.0f;
    float bulletSpeed_ = 45.0f;
    std::string dronePrefabPath_ = "resources/prefabs/BossDrone.json";

    std::weak_ptr<Irufemi::GameObject> boss_;
    std::weak_ptr<Irufemi::GameObject> player_;
    std::weak_ptr<Irufemi::GameObject> bulletManagerObj_;
};
