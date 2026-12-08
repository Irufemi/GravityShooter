#pragma once
#include <string>
#include <memory>
#include <unordered_map>
#include "Core/Utility/JsonUtility.h"

namespace Irufemi {

class IScene;
class GameObject;
class PrefabManager;

/**
 * @class SceneSerializer
 * @brief シーン内の GameObject 群を JSON 形式で保存・読み込みするクラス
 */
class SceneSerializer {
public:
    /**
     * @brief PrefabManager を設定する（エンジン初期化時にバインド）
     */
    static void SetPrefabManager(PrefabManager* prefabManager) {
        prefabManager_ = prefabManager;
    }

    /**
     * @brief シーンの状態をファイルに保存する
     * @param scene 保存対象のシーン
     * @param sceneName シーン名（ファイル名として使用）
     * @return 成功すれば true
     */
    static bool Save(IScene* scene, const std::string& sceneName);

    /**
     * @brief ファイルからシーンの状態を読み込む
     * @param scene 展開先のシーン
     * @param sceneName シーン名
     * @return 成功すれば true
     */
    static bool Load(IScene* scene, const std::string& sceneName);

    /**
     * @brief 指定したシーン名の JSON ファイルが存在するか確認する
     */
    static bool Exists(IScene* scene, const std::string& sceneName);

    /**
     * @brief 特定の GameObject をプレハブとして保存する
     * @param obj 保存対象の GameObject
     * @param filepath 保存先のパス (例: resources/prefabs/MyObject.json)
     * @param saveNestedPrefabs true の場合、配下に Nested Prefab（sourcePrefabPath_ を持つ子孫）があれば
     *                          それぞれの元ファイルにも再帰的に保存する
     */
    static bool SavePrefab(const std::shared_ptr<GameObject>& obj, const std::string& filepath,
                           bool saveNestedPrefabs = false);

    /**
     * @brief プレハブファイルから GameObject を復元・生成する
     * @param filepath 読み込むファイルのパス
     * @param scene 展開先のシーン（任意。指定時はシーンからPrefabManagerを取得）
     * @return 生成された GameObject の共有ポインタ
     */
    static std::shared_ptr<GameObject> LoadPrefab(const std::string& filepath, IScene* scene = nullptr);

    /**
     * @brief プレハブのJSON・テンプレートおよび依存アセット（モデル・テクスチャ等）を事前ロードする
     * @details ObjectPool の遅延生成（initialPrewarm = 0）運用時に、ロード画面中でアセットの非同期読み込みだけを
     *          完了させておくための汎用プリロードAPIです。シーンのオブジェクトリストは汚染しません。
     * @param filepath プレハブファイルのパス
     * @param scene 展開先のシーン（任意。指定時はシーンからPrefabManagerを取得）
     * @return プリロードに成功（テンプレート準備完了）していれば true
     */
    static bool PreloadPrefab(const std::string& filepath, IScene* scene = nullptr);

    /**
     * @brief キャッシュされているプレハブのJSONデータをクリアする
     */
    static void ClearCache();

    /**
     * @brief プレハブのJSONデータを取得する（キャッシュ対応）
     * @param filepath 読み込むファイルのパス
     * @param scene 展開先のシーン（任意。指定時はシーンからPrefabManagerを取得）
     */
    static nlohmann::json GetPrefabJson(const std::string& filepath, IScene* scene = nullptr);

private:
    /**
     * @brief 有効な PrefabManager を取得する（シーン経由優先、フォールバックで静的ポインタ）
     */
    static PrefabManager* GetEffectivePrefabManager(IScene* scene = nullptr);

    /**
     * @brief シーン名からファイルパスを生成する(設定されたパス/[Name].json)
     */
    static std::string GetSceneFilePath(IScene* scene, const std::string& sceneName);

    static inline PrefabManager* prefabManager_ = nullptr;
};

} // namespace Irufemi
