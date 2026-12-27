#include "Framework/Scene/SceneSerializer.h"
#include "Framework/Scene/IScene.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Prefab/PrefabManager.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/FileSystem.h"
#include "Core/Utility/JsonUtility.h"
#include <iostream>
#include <filesystem>
#include <functional>

namespace fs = std::filesystem;

namespace Irufemi {

bool SceneSerializer::Save(IScene* scene, const std::string& sceneName) {
    if (!scene) {
        return false;
    }

    // シーン自身にシリアライズを委譲する
    nlohmann::json root = scene->Serialize();
    std::string pathStr = GetSceneFilePath(scene, sceneName);
    return Irufemi::JsonUtility::SaveToFile(pathStr, root, 2);
}

bool SceneSerializer::Load(IScene* scene, const std::string& sceneName) {
    if (!scene) {
        return false;
    }

    std::string pathStr = GetSceneFilePath(scene, sceneName);
    nlohmann::json root;
    if (!Irufemi::JsonUtility::LoadFromFile(pathStr, root)) {
        return false;
    }

    // デシリアライズをシーンに委譲
    scene->Deserialize(root);
    return true;
}

bool SceneSerializer::Exists(IScene* scene, const std::string& sceneName) {
    return fs::exists(GetSceneFilePath(scene, sceneName));
}

bool SceneSerializer::SavePrefab(const std::shared_ptr<GameObject>& obj, const std::string& filepath,
                                 bool saveNestedPrefabs) {
    // Prefab 分離編集モードからの書き出し処理:
    // ネストされた子 Prefab を先に元ファイルへ保存し、ルート自身は差分保存ではなく完全定義として書き出す。
    if (!obj) {
        return false;
    }

    // 配下の Nested Prefab（sourcePrefabPath_ を持つ子孫）をボトムアップでそれぞれの元ファイルへ先に保存する
    bool allNestedSucceeded = true;
    if (saveNestedPrefabs) {
        std::function<void(const std::shared_ptr<GameObject>&)> saveNestedRecursive =
            [&](const std::shared_ptr<GameObject>& node) {
                for (const auto& child : node->GetChildren()) {
                    if (!child || !child->IsSerializable()) {
                        continue;
                    }
                    const std::string& childPrefabPath = child->GetSourcePrefabPath();
                    if (!childPrefabPath.empty() && childPrefabPath != filepath) {
                        if (!SavePrefab(child, childPrefabPath, true)) {
                            allNestedSucceeded = false;
                        }
                    } else {
                        saveNestedRecursive(child);
                    }
                }
            };
        saveNestedRecursive(obj);
        if (auto* pm = GetEffectivePrefabManager(obj->GetScene())) {
            pm->ClearCache();
        }
    }

    // Prefab定義ファイルの書き出し時は、対象ルート自身の sourcePrefabPath_ を一時退避して
    // 差分保存モード（未変更コンポーネント欠落・自己参照 prefabPath 出力）を防ぐ
    const std::string savedSourcePrefabPath = obj->GetSourcePrefabPath();
    obj->SetSourcePrefabPath("");
    nlohmann::json root = obj->Serialize();
    obj->SetSourcePrefabPath(savedSourcePrefabPath);

    return Irufemi::JsonUtility::SaveToFile(filepath, root, 2) && allNestedSucceeded;
}

PrefabManager* SceneSerializer::GetEffectivePrefabManager(IScene* scene) {
    if (scene && scene->GetEngine()) {
        if (auto* pm = scene->GetEngine()->GetPrefabManager()) {
            return pm;
        }
    }
    return prefabManager_;
}

nlohmann::json SceneSerializer::GetPrefabJson(const std::string& filepath, IScene* scene) {
    auto* pm = GetEffectivePrefabManager(scene);
    if (!pm) {
        Log::OutPutLog(std::cerr, "[SceneSerializer] PrefabManager is null! Cannot get prefab JSON: " + filepath);
        return nlohmann::json::object();
    }
    auto jsonPtr = pm->GetPrefabJson(filepath);
    return jsonPtr ? *jsonPtr : nlohmann::json::object();
}

std::shared_ptr<GameObject> SceneSerializer::LoadPrefab(const std::string& filepath, IScene* scene) {
    auto* pm = GetEffectivePrefabManager(scene);
    if (!pm) {
        Log::OutPutLog(std::cerr, "[SceneSerializer] PrefabManager is null! Cannot load prefab: " + filepath);
        return nullptr;
    }
    return pm->Instantiate(filepath);
}

bool SceneSerializer::PreloadPrefab(const std::string& filepath, IScene* scene) {
    if (filepath.empty()) {
        return false;
    }
    auto* pm = GetEffectivePrefabManager(scene);
    if (!pm) {
        return false;
    }
    return pm->GetTemplate(filepath) != nullptr;
}

void SceneSerializer::ClearCache() {
    if (prefabManager_) {
        prefabManager_->ClearCache();
    }
}

std::string SceneSerializer::GetSceneFilePath(IScene* scene, const std::string& sceneName) {
    fs::path dir = FileSystem::GetResourcePath("scenes");
    if (scene && scene->GetEngine()) {
        dir = scene->GetEngine()->GetSceneDirectory();
    }
    fs::path filePath = dir / (sceneName + ".json");
    return filePath.generic_string();
}

} // namespace Irufemi
