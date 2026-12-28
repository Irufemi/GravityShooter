#include "Framework/Scene/SceneObjectRegistry.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include <algorithm>
#include <regex>

namespace Irufemi {

void SceneObjectRegistry::Register(const std::shared_ptr<GameObject>& obj) {
    if (!obj) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);

    // 指定オブジェクトとその子孫すべてを名前インデックス・ID インデックスへ再帰登録
    auto registerInternal = [this](auto& self, const std::shared_ptr<GameObject>& target) -> void {
        if (!target) {
            return;
        }
        if (!target->GetName().empty()) {
            nameIndex_[target->GetName()].push_back(target);
        }
        idIndex_[target->GetInstanceID()] = target;

        for (const auto& child : target->GetChildren()) {
            self(self, child);
        }
    };
    registerInternal(registerInternal, obj);
}

void SceneObjectRegistry::Unregister(const std::shared_ptr<GameObject>& obj) {
    if (!obj) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);

    // 指定オブジェクトとその子孫を名前・ID インデックスから再帰的に除去（期限切れ weak_ptr も併せて掃除）
    auto unregisterInternal = [this](auto& self, const std::shared_ptr<GameObject>& target) -> void {
        if (!target) {
            return;
        }
        auto nameIt = nameIndex_.find(target->GetName());
        if (nameIt != nameIndex_.end()) {
            auto& list = nameIt->second;
            list.erase(std::remove_if(list.begin(), list.end(),
                                      [&target](const std::weak_ptr<GameObject>& weakPtr) {
                                          auto locked = weakPtr.lock();
                                          return !locked || locked == target;
                                      }),
                       list.end());
            if (list.empty()) {
                nameIndex_.erase(nameIt);
            }
        }
        idIndex_.erase(target->GetInstanceID());

        for (const auto& child : target->GetChildren()) {
            self(self, child);
        }
    };
    unregisterInternal(unregisterInternal, obj);
}

void SceneObjectRegistry::Clear() {
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);
    nameIndex_.clear();
    idIndex_.clear();
}

std::shared_ptr<GameObject> SceneObjectRegistry::FindByName(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);
    // 名前一致リストから生存中の最初のオブジェクトを返し、破棄済み・失効エントリは遅延削除
    auto it = nameIndex_.find(name);
    if (it != nameIndex_.end()) {
        auto& list = it->second;
        for (auto listIt = list.begin(); listIt != list.end();) {
            if (auto obj = listIt->lock()) {
                if (!obj->IsDestroyed()) {
                    return obj;
                } else {
                    listIt = list.erase(listIt);
                }
            } else {
                listIt = list.erase(listIt);
            }
        }
    }
    return nullptr;
}

std::vector<std::shared_ptr<GameObject>> SceneObjectRegistry::FindAllByName(const std::string& name) {
    std::vector<std::shared_ptr<GameObject>> result;
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);
    // 名前一致リスト内の全生存オブジェクトを収集しつつ、失効エントリを除去
    auto it = nameIndex_.find(name);
    if (it != nameIndex_.end()) {
        auto& list = it->second;
        for (auto listIt = list.begin(); listIt != list.end();) {
            if (auto obj = listIt->lock()) {
                if (!obj->IsDestroyed()) {
                    result.push_back(obj);
                    ++listIt;
                } else {
                    listIt = list.erase(listIt);
                }
            } else {
                listIt = list.erase(listIt);
            }
        }
    }
    return result;
}

std::shared_ptr<GameObject> SceneObjectRegistry::FindById(uint64_t instanceId) {
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);
    // InstanceID から O(1) で検索し、破棄済みや期限切れならエントリを削除
    auto it = idIndex_.find(instanceId);
    if (it != idIndex_.end()) {
        if (auto obj = it->second.lock()) {
            if (!obj->IsDestroyed()) {
                return obj;
            } else {
                idIndex_.erase(it);
            }
        } else {
            idIndex_.erase(it);
        }
    }
    return nullptr;
}

std::vector<std::shared_ptr<GameObject>>
SceneObjectRegistry::FindByTag(const std::string& tag, const std::vector<std::shared_ptr<GameObject>>& allObjects) {
    std::vector<std::shared_ptr<GameObject>> result;
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);
    for (const auto& obj : allObjects) {
        if (obj && !obj->IsDestroyed() && obj->GetTag() == tag) {
            result.push_back(obj);
        }
    }
    return result;
}

void SceneObjectRegistry::OnNameChanged(const std::shared_ptr<GameObject>& obj, const std::string& oldName,
                                        const std::string& newName) {
    if (!obj) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);
    // 旧名のインデックスから対象を外し、空になったエントリを削除
    auto itOld = nameIndex_.find(oldName);
    if (itOld != nameIndex_.end()) {
        auto& list = itOld->second;
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&obj](const std::weak_ptr<GameObject>& weakPtr) {
                                      auto locked = weakPtr.lock();
                                      return !locked || locked == obj;
                                  }),
                   list.end());
        if (list.empty()) {
            nameIndex_.erase(itOld);
        }
    }
    // 新名が空でなければ新しいキーへ再登録
    if (!newName.empty()) {
        nameIndex_[newName].push_back(obj);
    }
}

std::string SceneObjectRegistry::GenerateUniqueName(const std::string& baseName,
                                                    const std::vector<std::shared_ptr<GameObject>>& pendingAdds) {
    std::lock_guard<std::recursive_mutex> lock(registryMutex_);

    // 既存レジストリおよび追加待ちキューの両方で名前の重複有無を判定
    auto NameExists = [&](const std::string& name) {
        auto it = nameIndex_.find(name);
        if (it != nameIndex_.end()) {
            for (const auto& weakObj : it->second) {
                if (auto obj = weakObj.lock()) {
                    if (!obj->IsDestroyed()) {
                        return true;
                    }
                }
            }
        }
        for (const auto& obj : pendingAdds) {
            if (obj && !obj->IsDestroyed() && obj->GetName() == name) {
                return true;
            }
        }
        return false;
    };

    if (!NameExists(baseName)) {
        return baseName;
    }

    std::string prefix = baseName;
    int32_t nextIndex = 1;

    // 末尾が " (数値)" 形式であればプレフィックスと連番開始位置を抽出
    static const std::regex re(R"(^(.*) \((\d+)\)$)");
    std::smatch match;
    if (std::regex_match(baseName, match, re)) {
        try {
            int32_t parsed = std::stoi(match[2].str());
            prefix = match[1].str();
            nextIndex = (parsed < (std::numeric_limits<int32_t>::max)()) ? (parsed + 1) : parsed;
        } catch (...) {
            // 極端に大きい数値等で stoi が失敗した場合はフォールバック（baseName 全体をプレフィックス扱い）
        }
    }

    // 同一プレフィックスの最大インデックスを走査して試行回数を最小化
    int32_t maxIndex = nextIndex - 1;
    std::string prefixTag = prefix + " (";
    auto ScanMaxIndex = [&](const std::string& name) {
        if (name.rfind(prefixTag, 0) == 0 && name.back() == ')') {
            size_t start = prefixTag.length();
            size_t len = name.length() - start - 1;
            if (len > 0) {
                try {
                    int32_t val = std::stoi(name.substr(start, len));
                    if (val > maxIndex) {
                        maxIndex = val;
                    }
                } catch (...) {
                }
            }
        }
    };

    for (const auto& [name, objList] : nameIndex_) {
        ScanMaxIndex(name);
    }
    for (const auto& obj : pendingAdds) {
        if (obj && !obj->IsDestroyed()) {
            ScanMaxIndex(obj->GetName());
        }
    }

    nextIndex = maxIndex + 1;

    std::string candidate;
    do {
        candidate = prefix + " (" + std::to_string(nextIndex) + ")";
        nextIndex++;
    } while (NameExists(candidate));

    return candidate;
}

} // namespace Irufemi
