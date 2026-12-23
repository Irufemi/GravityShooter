#pragma once
#include "Framework/Component/Component.h"
#include "Level/WaveEvent.h"
#include <queue>
#include <unordered_map>
#include <memory>
#include <string>

class SplineFollowerComponent;
namespace Irufemi {
class SpawnPointComponent;
}
namespace Irufemi {
class ModelBatchRendererComponent;
}
class EnemySpawnerComponent;

/**
 * @class WaveManagerComponent
 * @brief 外部JSONデータに基づき、レール上の進行距離に応じてイベントをディスパッチする
 */
class WaveManagerComponent : public Irufemi::Component {
public:
    WaveManagerComponent();
    ~WaveManagerComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;
    void Draw() override;
    void OnDestroy() override;
    bool CanUpdateInEditMode() const override {
        return true;
    }

    void Deserialize(const nlohmann::json& j) override;
    std::string GetComponentName() const override {
        return "WaveManagerComponent";
    }
    void OnRegisterProperties() override;
    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

    void ReloadLevelData();

    /**
     * @brief Waveデータ内で使用される全BGMおよび敵Prefabをシーン初期化時に完全プリロードする
     */
    void PreloadWaveAssets();

    std::shared_ptr<Irufemi::ModelBatchRendererComponent> GetPreviewBatchRenderer(const std::string& modelPath);

    /**
     * @brief 特定のイベント種類に対するハンドラを登録する
     */
    void RegisterHandler(const std::string& eventType, std::shared_ptr<IWaveEventHandler> handler);

    /**
     * @brief シーン内の Irufemi::SpawnPointComponent を取得して弱参照キャッシュする
     */
    void CacheSpawnPoints();

    /**
     * @brief 指定した WaveId に対応する有効な SpawnPointComponent 一覧を取得する
     * @param[in] waveId 検索する WaveId
     * @return 生存確認済みの SpawnPointComponent ポインタ配列
     */
    std::vector<Irufemi::SpawnPointComponent*> GetSpawnPoints(const std::string& waveId) const;

    /**
     * @brief 登録済みまたはシーン内の EnemySpawnerComponent を取得する
     */
    EnemySpawnerComponent* GetEnemySpawner() const;

    void SetAllEvents(const std::vector<WaveEventData>& events) {
        allEvents_ = events;
    }
    const std::vector<WaveEventData>& GetAllEvents() const {
        return allEvents_;
    }
    void SortEventsByDistance();
    const std::string& GetLevelDataPath() const {
        return levelDataPath_;
    }
    void SetLevelDataPath(const std::string& path) {
        levelDataPath_ = path;
    }

    void SaveLevelData();
    void SaveLevelData(const std::string& filePath);

    float GetEditorPreviewDistance() const {
        return editorPreviewDistance_;
    }
    void SetEditorPreviewDistance(float dist) {
        editorPreviewDistance_ = dist;
    }

    int32_t GetSelectedEventIndex() const {
        return selectedEventIndex_;
    }
    void SetSelectedEventIndex(int32_t index) {
        selectedEventIndex_ = index;
    }

private:
    void LoadLevelData(const std::string& filePath);

    std::priority_queue<WaveEventData, std::vector<WaveEventData>, std::greater<WaveEventData>> eventQueue_;
    std::vector<WaveEventData> allEvents_; // パース済みの全イベントリスト（エディタのプレビューおよびUI用）
    std::unordered_map<std::string, std::shared_ptr<IWaveEventHandler>> handlers_;

    // キャッシュ（エディタ編集中やオブジェクト破棄時のダングリング防止のため weak_ptr で保持）
    std::unordered_map<std::string, std::vector<std::weak_ptr<Irufemi::GameObject>>> spawnPointsMap_;
    bool hasCachedSpawnPoints_ = false;

    std::weak_ptr<Irufemi::GameObject> cachedPlayerCart_;
    std::string levelDataPath_ = "resources/GameData/WaveData_Stage1.json";

    float editorPreviewDistance_ = 0.0f;
    int32_t selectedEventIndex_ = -1;
    std::string currentPreviewModelPath_ = "";
    std::shared_ptr<Irufemi::ModelBatchRendererComponent> previewBatch_;
    uint64_t targetSplineID_ = 0;
    uint64_t targetEnemySpawnerID_ = 0;
};
