#pragma once
#include "Framework/Component/Component.h"
#include <string>

namespace Irufemi {

/**
 * @class SpawnPointComponent
 * @brief オブジェクトの生成位置（起点マーカー）を示す汎用コンポーネント。
 * @details グループ識別子（Group ID）や生成種別（Spawn
 * Type）を保持し、レベルデザインや敵・アイテムスポーン制御に利用します。
 */
class SpawnPointComponent : public Component {
public:
    SpawnPointComponent() = default;
    ~SpawnPointComponent() override = default;

    /// @brief インスペクター編集用プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "SpawnPointComponent";
    }
    /// @brief コンポーネントの初期化処理を行う
    void Initialize() override;

    /// @brief スポーン地点設定を JSON へシリアライズ／JSON からデシリアライズする
    nlohmann::json Serialize() override;
    void Deserialize(const nlohmann::json& json) override;

    // --- 汎用アクセサ ---
    /// @brief グループ識別子（Group ID）を取得・設定する
    const std::string& GetGroupId() const {
        return groupId_;
    }
    void SetGroupId(const std::string& id) {
        groupId_ = id;
    }

    /// @brief 生成対象種別（Spawn Type）を取得・設定する
    const std::string& GetSpawnType() const {
        return spawnType_;
    }
    void SetSpawnType(const std::string& type) {
        spawnType_ = type;
    }

    // --- 後方互換性用エイリアス (Wave/Enemy仕様) ---
    /// @brief ウェーブ ID を取得・設定する（GetGroupId / SetGroupId のエイリアス）
    const std::string& GetWaveId() const {
        return groupId_;
    }
    void SetWaveId(const std::string& id) {
        groupId_ = id;
    }

    /// @brief 敵種別名を取得・設定する（GetSpawnType / SetSpawnType のエイリアス）
    const std::string& GetEnemyType() const {
        return spawnType_;
    }
    void SetEnemyType(const std::string& type) {
        spawnType_ = type;
    }

private:
    std::string groupId_ = "Wave1";          ///< スポーンのグループ・所属識別子（旧 waveId）
    std::string spawnType_ = "DefaultEnemy"; ///< 生成対象の種別・プレハブ名（旧 enemyType）
};

} // namespace Irufemi
