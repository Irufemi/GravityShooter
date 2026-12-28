#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include <vector>
#include <list>
#include <string>
#include <memory>
#include <unordered_map>

#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"

namespace Irufemi {
class GameObject;
}

/**
 * @class EnvironmentManagerComponent
 * @brief ゲーム内の環境オブジェクト（柱、壁、アーチなどの建造物）の動的配置を管理するコンポーネント。
 * @details JSONプレハブを読み込み、シーンの初期化時に指定された座標へ一括でスポーンさせる役割を持つ。
 * 将来的にはデータ駆動による配置や、インスタンシング描画への移行を想定している。
 */
class EnvironmentManagerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    EnvironmentManagerComponent() = default;
    ~EnvironmentManagerComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;
    /// @brief 毎フレームの環境オブジェクト更新処理を行う
    void Update() override;
    /// @brief 環境オブジェクトの描画処理を行う
    void Draw() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "EnvironmentManagerComponent";
    }
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;
    /// @brief エディタモード中にも更新を実行するかどうかを返す
    /// @return 常に true
    bool CanUpdateInEditMode() const override {
        return true;
    }

private:
    /**
     * @struct SpawnedEnvInfo
     * @brief 配置済み環境オブジェクトの参照・プレハブパス・初期位置情報
     */
    struct SpawnedEnvInfo {
        std::weak_ptr<Irufemi::GameObject> obj;
        std::string prefabPath;
        Irufemi::Vector3 originalPos;
        Irufemi::Vector3 originalRot;
        Irufemi::Vector3 originalScale;
    };

    /**
     * @struct BatchCollisionSetting
     * @brief 環境オブジェクト種別ごとの一括当たり判定・破壊設定データ
     */
    struct BatchCollisionSetting {
        std::string prefabPath; // Now effectively 'prefabName' (e.g. Env_Pillar)
        Irufemi::Vector3 collisionSize;
        Irufemi::Vector3 previousSize;
        Irufemi::Vector3 collisionOffset;
        Irufemi::Vector3 previousOffset;
        int32_t placementType = 0; // 0: Building (スナップ), 1: Floating (そのまま)
        int32_t previousPlacementType = 0;
        bool isDestructible = false;
        int32_t debrisSpawnCount = 3;
        Irufemi::Vector3 pushbackMask = {1.0f, 1.0f, 1.0f};
        Irufemi::Vector3 previousPushbackMask = {1.0f, 1.0f, 1.0f};
    };

    std::string targetPrefabNames_ = "Env_Pillar,Env_Arch,Env_Wall";
    std::vector<SpawnedEnvInfo> spawnedObjects_;
    std::list<BatchCollisionSetting> batchCollisionSettings_;

    // モデルごとのバッチレンダラー（GameObjectにアタッチされたコンポーネントの共有参照）
    std::unordered_map<std::string, std::shared_ptr<Irufemi::ModelBatchRendererComponent>> batchRenderers_;

    /**
     * @brief 指定モデルのバッチレンダラーを取得（未生成なら生成して初期化・キャッシュ）
     * @param modelName 3Dモデル名
     * @return バッチレンダラーへのポインタ（生成失敗時は nullptr）
     */
    Irufemi::ModelBatchRendererComponent* GetOrCreateBatchRenderer(const std::string& modelName);
};
