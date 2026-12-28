#pragma once
#include "Level/WaveEvent.h"

class EnemySpawnerComponent;
namespace Irufemi {
class GameObject;
}

// 敵スポーン用のハンドラ
class SpawnEnemyHandler : public IWaveEventHandler {
public:
    /// @brief 敵スポーンイベントを実行する
    /// @param manager 呼び出し元のウェーブマネージャー
    /// @param data イベント定義データ
    /// @param railPos 発火時点のレール座標
    /// @param railForward 発火時点のレール進行方向
    /// @param railRight 発火時点のレール右方向
    void Execute(WaveManagerComponent* manager, const WaveEventData& data, const Irufemi::Vector3& railPos,
                 const Irufemi::Vector3& railForward, const Irufemi::Vector3& railRight) override;

#if defined(_DEBUG) || defined(EditorMode) || defined(DEVELOPMENT)
    /// @brief エディタ上で敵スポーン位置のプレビューを描画する
    /// @param manager 呼び出し元のウェーブマネージャー
    /// @param data イベント定義データ
    /// @param railPos プレビュー時点のレール座標
    /// @param railForward プレビュー時点のレール進行方向
    /// @param railRight プレビュー時点のレール右方向
    void DrawEditorPreview(WaveManagerComponent* manager, const WaveEventData& data, const Irufemi::Vector3& railPos,
                           const Irufemi::Vector3& railForward, const Irufemi::Vector3& railRight) override;
#endif

private:
    /// @brief イベントパラメータから敵のスポーン座標リストを算出する
    /// @param manager 呼び出し元のウェーブマネージャー
    /// @param data イベント定義データ
    /// @param railPos 基準レール座標
    /// @param railForward 基準レール進行方向
    /// @param railRight 基準レール右方向
    /// @return 算出されたワールドスポーン座標の配列
    std::vector<Irufemi::Vector3> CalculateSpawnPositions(WaveManagerComponent* manager, const WaveEventData& data,
                                                          const Irufemi::Vector3& railPos,
                                                          const Irufemi::Vector3& railForward,
                                                          const Irufemi::Vector3& railRight);

    /// @brief ウェーブマネージャーまたはシーンからエネミースポーナーを取得する
    /// @param manager 呼び出し元のウェーブマネージャー
    /// @return 見つかった EnemySpawnerComponent のポインタ
    EnemySpawnerComponent* GetOrFindSpawner(WaveManagerComponent* manager);
};

/// @brief ウェーブイベントによるBGM変更ハンドラ
class PlayBGMHandler : public IWaveEventHandler {
public:
    /// @brief BGM再生・切り替えイベントを実行する
    /// @param manager 呼び出し元のウェーブマネージャー
    /// @param data イベント定義データ
    /// @param railPos 発火時点のレール座標
    /// @param railForward 発火時点のレール進行方向
    /// @param railRight 発火時点のレール右方向
    void Execute(WaveManagerComponent* manager, const WaveEventData& data, const Irufemi::Vector3& railPos,
                 const Irufemi::Vector3& railForward, const Irufemi::Vector3& railRight) override;
};

/// @brief ウェーブイベントによるボス遅延起動ハンドラ
class SpawnBossHandler : public IWaveEventHandler {
public:
    /// @brief ボス出現・起動イベントを実行する
    /// @param manager 呼び出し元のウェーブマネージャー
    /// @param data イベント定義データ
    /// @param railPos 発火時点のレール座標
    /// @param railForward 発火時点のレール進行方向
    /// @param railRight 発火時点のレール右方向
    void Execute(WaveManagerComponent* manager, const WaveEventData& data, const Irufemi::Vector3& railPos,
                 const Irufemi::Vector3& railForward, const Irufemi::Vector3& railRight) override;
};
