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
    /// @brief コンストラクタ・デストラクタ
    WaveManagerComponent();
    ~WaveManagerComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にレベルデータ読み込みと参照キャッシュを行う
    void Start() override;
    /// @brief 進行距離に応じて発火条件を満たしたウェーブイベントを実行する
    void Update() override;
    /// @brief エディタ用プレビューギズモやモデルを描画する
    void Draw() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;
    /// @brief エディタモード中も更新を許可する
    /// @return 常に true
    bool CanUpdateInEditMode() const override {
        return true;
    }

    /// @brief JSONからコンポーネント設定を復元する
    /// @param j 読み込み元のJSONオブジェクト
    void Deserialize(const nlohmann::json& j) override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "WaveManagerComponent";
    }
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;
    /// @brief オブジェクトID再割り当て時に参照IDを更新する
    /// @param idMap 旧IDから新IDへの対応マップ
    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

    /// @brief 設定されたパスのレベルデータを再読み込みする
    void ReloadLevelData();

    /**
     * @brief Waveデータ内で使用される全BGMおよび敵Prefabをシーン初期化時に完全プリロードする
     */
    void PreloadWaveAssets();

    /// @brief エディタプレビュー用のモデルバッチレンダラーを取得する
    /// @param modelPath プレビュー表示するモデルパス
    /// @return バッチレンダラーの共有ポインタ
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

    /// @brief 全ウェーブイベントのリストを設定・取得する
    void SetAllEvents(const std::vector<WaveEventData>& events) {
        allEvents_ = events;
    }
    const std::vector<WaveEventData>& GetAllEvents() const {
        return allEvents_;
    }
    /// @brief 全イベントをトリガー距離の昇順にソートする
    void SortEventsByDistance();
    /// @brief レベルデータJSONのパスを取得・設定する
    const std::string& GetLevelDataPath() const {
        return levelDataPath_;
    }
    void SetLevelDataPath(const std::string& path) {
        levelDataPath_ = path;
    }

    /// @brief 現在のイベント一覧をJSONファイルへ保存する
    void SaveLevelData();
    void SaveLevelData(const std::string& filePath);

    /// @brief エディタプレビュー用のレール距離を取得・設定する
    float GetEditorPreviewDistance() const {
        return editorPreviewDistance_;
    }
    void SetEditorPreviewDistance(float dist) {
        editorPreviewDistance_ = dist;
    }

    /// @brief エディタ上で選択中のイベントインデックスを取得・設定する
    int32_t GetSelectedEventIndex() const {
        return selectedEventIndex_;
    }
    void SetSelectedEventIndex(int32_t index) {
        selectedEventIndex_ = index;
    }

private:
    /// @brief 指定ファイルパスからレベルデータJSONを読み込みキューを構築する
    /// @param filePath 読み込むJSONファイルのパス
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
