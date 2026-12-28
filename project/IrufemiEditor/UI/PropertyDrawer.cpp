#include "UI/PropertyDrawer.h"
#include <cstdint>

#ifdef EditorMode
#include "UI/ComponentUIHelpers.h"
#include "Commands/EditorActionManager.h"
#include "Commands/EditorCommands.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Resource/Model/ModelManager.h"
#include "Resource/Model/AnimationManager.h"
#include "Resource/Texture/TextureManager.h"
#include "Core/Utility/FileSystem.h"
#include "Core/Utility/JsonUtility.h"
#include "Core/System/DirectoryWatcher.h"
#include "Core/EditorManager.h"
#include "EngineResources/FontAwesome/IconsFontAwesome6.h"
#include "imgui/imgui.h"
#include <filesystem>
#include <algorithm>
#include <atomic>
#include <memory>
#include <unordered_map>
#include <vector>

using namespace Irufemi;

namespace {

/**
 * @class PrefabIndexCache
 * @brief DirectoryWatcher を用いたイベント駆動の Prefab パス＆コンポーネント種別キャッシュ
 * @details ファイル追加・削除・変更をバックグラウンド監視で検知し、通常フレームの UI スレッド IO 負荷をゼロにします。
 */
class PrefabIndexCache {
public:
    static PrefabIndexCache& GetInstance() {
        static PrefabIndexCache instance;
        return instance;
    }

    const std::vector<std::string>& GetPrefabs() {
        EnsureInitializedAndRefresh();
        return cachedPrefabs_;
    }

    bool HasComponent(const std::string& path, const std::string& requiredComp) {
        if (requiredComp.empty()) {
            return true;
        }
        EnsureInitializedAndRefresh();
        auto it = componentCache_.find(path);
        if (it == componentCache_.end()) {
            std::vector<std::string> compNames;
            nlohmann::json j;
            if (Irufemi::JsonUtility::LoadFromFile(path, j)) {
                if (j.contains("components") && j["components"].is_array()) {
                    for (const auto& compObj : j["components"]) {
                        if (compObj.contains("type") && compObj["type"].is_string()) {
                            compNames.push_back(compObj["type"].get<std::string>());
                        }
                    }
                }
            }
            it = componentCache_.emplace(path, std::move(compNames)).first;
        }
        return std::find(it->second.begin(), it->second.end(), requiredComp) != it->second.end();
    }

private:
    PrefabIndexCache() = default;

    void EnsureInitializedAndRefresh() {
        if (!watcherInitialized_) {
            watcherInitialized_ = true;
            prefabDir_ = FileSystem::GetResourcePath("prefabs");
            if (!std::filesystem::exists(prefabDir_)) {
                prefabDir_ = "resources/prefabs";
            }
            if (std::filesystem::exists(prefabDir_)) {
                watcher_ = std::make_unique<Irufemi::DirectoryWatcher>(prefabDir_, [this]() {
                    // ワーカースレッドからは atomic フラグのみ立ててロック競合を回避
                    isDirty_.store(true, std::memory_order_release);
                });
            }
            isDirty_.store(true, std::memory_order_release);
        }

        if (!isDirty_.exchange(false, std::memory_order_acq_rel)) {
            return;
        }

        cachedPrefabs_.clear();
        componentCache_.clear();

        if (!prefabDir_.empty() && std::filesystem::exists(prefabDir_)) {
            std::error_code ec;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(prefabDir_, ec)) {
                if (ec) {
                    break;
                }
                if (entry.is_regular_file()) {
                    const auto ext = entry.path().extension().string();
                    if (ext == ".json" || ext == ".prefab") {
                        auto relPath = std::filesystem::relative(entry.path(), prefabDir_, ec);
                        if (!ec) {
                            cachedPrefabs_.push_back("resources/prefabs/" + relPath.generic_string());
                        } else {
                            cachedPrefabs_.push_back("resources/prefabs/" + entry.path().filename().generic_string());
                        }
                    }
                }
            }
        }
        std::sort(cachedPrefabs_.begin(), cachedPrefabs_.end());
    }

    bool watcherInitialized_ = false;
    std::string prefabDir_;
    std::unique_ptr<Irufemi::DirectoryWatcher> watcher_;
    std::atomic<bool> isDirty_{true};
    std::vector<std::string> cachedPrefabs_;
    std::unordered_map<std::string, std::vector<std::string>> componentCache_;
};

template <typename T> T* GetPropertyPtr(const ComponentProperty& prop) {
    T* ptr = prop.GetData<T>();
    if (!ptr) {
        ptr = static_cast<T*>(prop.GetRawData());
    }
    return ptr;
}

template <typename T>
bool FinishDragEdit(EditorActionManager* actionManager, T* ptr, const ComponentProperty& prop, bool changed) {
    if (changed && prop.onChanged) {
        prop.onChanged();
    }
    ComponentUIHelpers::CheckUndoRedoDrag(actionManager, ptr, prop.onChanged);
    return changed;
}

// ============================================================================
// FloatPropertyDrawer
// ============================================================================
class FloatPropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* /*component*/,
              EditorActionManager* actionManager) override {
        float* ptr = GetPropertyPtr<float>(prop);
        if (!ptr) {
            return false;
        }

        const bool changed = (prop.minVal != prop.maxVal)
                                 ? ImGui::SliderFloat(hiddenName.c_str(), ptr, prop.minVal, prop.maxVal)
                                 : ImGui::DragFloat(hiddenName.c_str(), ptr, 0.1f);
        return FinishDragEdit(actionManager, ptr, prop, changed);
    }
};

// ============================================================================
// IntPropertyDrawer
// ============================================================================
class IntPropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* /*component*/,
              EditorActionManager* actionManager) override {
        int32_t* ptr = GetPropertyPtr<int32_t>(prop);
        if (!ptr) {
            return false;
        }

        const bool changed = (prop.minVal != prop.maxVal)
                                 ? ImGui::SliderInt(hiddenName.c_str(), ptr, static_cast<int32_t>(prop.minVal),
                                                    static_cast<int32_t>(prop.maxVal))
                                 : ImGui::DragInt(hiddenName.c_str(), ptr, 1);
        return FinishDragEdit(actionManager, ptr, prop, changed);
    }
};

// ============================================================================
// BoolPropertyDrawer
// ============================================================================
class BoolPropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* /*component*/,
              EditorActionManager* actionManager) override {
        bool* ptr = GetPropertyPtr<bool>(prop);
        if (!ptr) {
            return false;
        }

        bool oldVal = *ptr;
        if (ImGui::Checkbox(hiddenName.c_str(), ptr)) {
            if (prop.onChanged) {
                prop.onChanged();
            }
            ComponentUIHelpers::PushInstantUndo(actionManager, oldVal, *ptr, ptr, prop.onChanged);
            return true;
        }
        return false;
    }
};

// ============================================================================
// Float2PropertyDrawer
// ============================================================================
class Float2PropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* /*component*/,
              EditorActionManager* actionManager) override {
        auto* ptr = GetPropertyPtr<Irufemi::Vector2>(prop);
        if (!ptr) {
            return false;
        }

        const bool changed = ImGui::DragFloat2(hiddenName.c_str(), &ptr->x, 0.1f);
        return FinishDragEdit(actionManager, ptr, prop, changed);
    }
};

// ============================================================================
// Float3PropertyDrawer
// ============================================================================
class Float3PropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* /*component*/,
              EditorActionManager* actionManager) override {
        auto* ptr = GetPropertyPtr<Irufemi::Vector3>(prop);
        if (!ptr) {
            return false;
        }

        const bool isColor =
            (prop.name.find("Color") != std::string::npos || prop.name.find("color") != std::string::npos);
        const bool changed = isColor ? ImGui::ColorEdit3(hiddenName.c_str(), &ptr->x)
                                     : ImGui::DragFloat3(hiddenName.c_str(), &ptr->x, 0.1f);
        return FinishDragEdit(actionManager, ptr, prop, changed);
    }
};

// ============================================================================
// Float4PropertyDrawer
// ============================================================================
class Float4PropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* /*component*/,
              EditorActionManager* actionManager) override {
        auto* ptr = GetPropertyPtr<Irufemi::Vector4>(prop);
        if (!ptr) {
            return false;
        }

        const bool isColor =
            (prop.name.find("Color") != std::string::npos || prop.name.find("color") != std::string::npos);
        const bool changed = isColor ? ImGui::ColorEdit4(hiddenName.c_str(), &ptr->x)
                                     : ImGui::DragFloat4(hiddenName.c_str(), &ptr->x, 0.1f);
        return FinishDragEdit(actionManager, ptr, prop, changed);
    }
};

// ============================================================================
// EnumPropertyDrawer
// ============================================================================
class EnumPropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* /*component*/,
              EditorActionManager* actionManager) override {
        int32_t* ptr = prop.GetData<int32_t>();
        if (!ptr) {
            ptr = static_cast<int32_t*>(prop.GetRawData());
        }
        if (!ptr || prop.enumNames.empty()) {
            return false;
        }

        std::vector<const char*> cStrs;
        for (const auto& s : prop.enumNames) {
            cStrs.push_back(s.c_str());
        }
        int32_t oldVal = *ptr;
        if (ImGui::Combo(hiddenName.c_str(), ptr, cStrs.data(), static_cast<int32_t>(cStrs.size()))) {
            if (prop.onChanged) {
                prop.onChanged();
            }
            ComponentUIHelpers::PushInstantUndo(actionManager, oldVal, *ptr, ptr, prop.onChanged);
            return true;
        }
        return false;
    }
};

// ============================================================================
// StringPropertyDrawer
// ============================================================================
class StringPropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* component,
              EditorActionManager* actionManager) override {
        auto* str = prop.GetData<std::string>();
        if (!str) {
            str = static_cast<std::string*>(prop.GetRawData());
        }
        if (!str) {
            return false;
        }

        std::string lowerName = prop.name;
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        bool isModel = (lowerName.find("model") != std::string::npos || lowerName.find("mesh") != std::string::npos);
        bool isTexture =
            (lowerName.find("texture") != std::string::npos || lowerName.find("image") != std::string::npos);
        bool isAnimation =
            (lowerName.find("animation") != std::string::npos || lowerName.find("anim") != std::string::npos);
        bool isPrefabProp = (lowerName.find("prefab") != std::string::npos);

        std::vector<std::string> comboItems;
        IrufemiEngine* engine = nullptr;
        if (component && component->GetGameObject() && component->GetGameObject()->GetScene()) {
            engine = component->GetGameObject()->GetScene()->GetEngine();
        }

        if (engine && isModel && engine->GetObjModelManager()) {
            auto* mgr = engine->GetObjModelManager();
#ifndef NDEBUG
            mgr->RefreshAvailableModels();
#endif
            comboItems = mgr->GetAvailableModels();
        } else if (engine && isTexture && engine->GetTextureManager()) {
            comboItems = engine->GetTextureManager()->GetTextureNamesForDebug();
        } else if (engine && isAnimation && engine->GetAnimationManager()) {
            auto* mgr = engine->GetAnimationManager();
#ifndef NDEBUG
            mgr->RefreshAvailableAnimations();
#endif
            comboItems = mgr->GetAvailableAnimations();
        }

        std::weak_ptr<GameObject> weakOwner = (component && component->GetGameObject())
                                                  ? component->GetGameObject()->weak_from_this()
                                                  : std::weak_ptr<GameObject>{};

        if (!comboItems.empty()) {
            if (ImGui::BeginCombo(hiddenName.c_str(), str->c_str())) {
                for (const auto& item : comboItems) {
                    bool isSelected = (*str == item);
                    if (ImGui::Selectable(item.c_str(), isSelected)) {
                        std::string oldVal = *str;
                        *str = item;
                        auto cb = prop.onChanged;
                        if (cb) {
                            cb();
                        }
                        if (actionManager) {
                            actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::string>>(
                                oldVal, *str, [weakOwner, str, cb](const std::string& v) {
                                    if (auto owner = weakOwner.lock(); owner && !owner->IsDestroyed()) {
                                        *str = v;
                                        if (cb) {
                                            cb();
                                        }
                                    }
                                }));
                        }
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
        } else if (isPrefabProp) {
            auto& prefabCache = PrefabIndexCache::GetInstance();
            const auto& cachedPrefabs = prefabCache.GetPrefabs();

            ImGui::SetNextItemWidth((std::max)(50.0f, ImGui::GetContentRegionAvail().x - 70.0f));

            std::vector<std::string> displayPrefabs;
            displayPrefabs.reserve(cachedPrefabs.size());
            for (const auto& p : cachedPrefabs) {
                if (prefabCache.HasComponent(p, prop.prefabFilterComponent)) {
                    displayPrefabs.push_back(p);
                }
            }

            if (ImGui::BeginCombo(hiddenName.c_str(), str->c_str())) {
                for (const auto& item : displayPrefabs) {
                    bool isSelected = (*str == item);
                    if (ImGui::Selectable(item.c_str(), isSelected)) {
                        std::string oldVal = *str;
                        *str = item;
                        auto cb = prop.onChanged;
                        if (cb) {
                            cb();
                        }
                        if (actionManager) {
                            actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::string>>(
                                oldVal, *str, [weakOwner, str, cb](const std::string& v) {
                                    if (auto owner = weakOwner.lock(); owner && !owner->IsDestroyed()) {
                                        *str = v;
                                        if (cb) {
                                            cb();
                                        }
                                    }
                                }));
                        }
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            if (!str->empty()) {
                ImGui::SameLine();
                ComponentUIHelpers::DrawOpenPrefabButton(
                    *str, (std::string(ICON_FA_WRENCH " Open##") + prop.name).c_str(), ImVec2(65.0f, 0));
            }
        } else {
            bool isPrefabPath = ComponentUIHelpers::IsValidPrefabPath(*str);
            if (isPrefabPath) {
                ImGui::SetNextItemWidth((std::max)(50.0f, ImGui::GetContentRegionAvail().x - 70.0f));
            }

            char buffer[256];
            strncpy_s(buffer, sizeof(buffer), str->c_str(), _TRUNCATE);

            // 生ポインタ再利用によるアドレス衝突を防ぐため ImGuiID をセッションキーとして使用
            static std::unordered_map<ImGuiID, std::string> activeStringSessions;
            const ImGuiID itemId = ImGui::GetID(hiddenName.c_str());
            const std::string prevStr = *str;

            if (ImGui::InputText(hiddenName.c_str(), buffer, sizeof(buffer))) {
                *str = buffer;
                if (prop.onChanged) {
                    prop.onChanged();
                }
            }
            if (ImGui::IsItemActivated()) {
                activeStringSessions[itemId] = prevStr;
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                auto it = activeStringSessions.find(itemId);
                if (it != activeStringSessions.end()) {
                    std::string startStr = it->second;
                    std::string endStr = *str;
                    activeStringSessions.erase(it);
                    if (startStr != endStr && actionManager) {
                        auto cb = prop.onChanged;
                        actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::string>>(
                            startStr, endStr, [weakOwner, str, cb](const std::string& v) {
                                if (auto owner = weakOwner.lock(); owner && !owner->IsDestroyed()) {
                                    *str = v;
                                    if (cb) {
                                        cb();
                                    }
                                }
                            }));
                    }
                }
            } else if (ImGui::IsItemDeactivated()) {
                // Esc キャンセル等でもセッションエントリが残留しないよう確実に掃除
                activeStringSessions.erase(itemId);
            }

            if (isPrefabPath) {
                ImGui::SameLine();
                ComponentUIHelpers::DrawOpenPrefabButton(
                    *str, (std::string(ICON_FA_WRENCH " Open##") + prop.name).c_str(), ImVec2(65.0f, 0));
            }
        }

        // ドラッグ＆ドロップ対応
        if (ImGui::BeginDragDropTarget()) {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM")) {
                const char* path = static_cast<const char*>(payload->Data);
                std::string droppedPathStr = path;
                std::replace(droppedPathStr.begin(), droppedPathStr.end(), '\\', '/');

                std::string lowerPath = droppedPathStr;
                std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

                size_t resPos = lowerPath.find("resources/");
                if (resPos != std::string::npos) {
                    droppedPathStr = droppedPathStr.substr(resPos);
                }

                std::string oldVal = *str;
                if (actionManager) {
                    auto onChanged = prop.onChanged;
                    actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::string>>(
                        oldVal, droppedPathStr, [weakOwner, str, onChanged](const std::string& v) {
                            if (auto owner = weakOwner.lock(); owner && !owner->IsDestroyed()) {
                                *str = v;
                                if (onChanged) {
                                    onChanged();
                                }
                            }
                        }));
                } else {
                    *str = droppedPathStr;
                    if (prop.onChanged) {
                        prop.onChanged();
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }
        return true;
    }
};

// ============================================================================
// GameObjectRefPropertyDrawer
// ============================================================================
class GameObjectRefPropertyDrawer : public IPropertyDrawer {
public:
    bool Draw(const std::string& hiddenName, const ComponentProperty& prop, Component* component,
              EditorActionManager* actionManager) override {
        uint64_t* ptr = prop.GetData<uint64_t>();
        if (!ptr) {
            ptr = static_cast<uint64_t*>(prop.GetRawData());
        }
        if (!ptr) {
            return false;
        }

        std::vector<std::shared_ptr<GameObject>> allObjs;
        if (component && component->GetGameObject() && component->GetGameObject()->GetScene()) {
            auto rootObjs = component->GetGameObject()->GetScene()->GetGameObjectsSnapshot();
            std::function<void(const std::vector<std::shared_ptr<GameObject>>&)> addObjs =
                [&](const std::vector<std::shared_ptr<GameObject>>& objs) {
                    for (const auto& o : objs) {
                        if (o && !o->IsDestroyed()) {
                            allObjs.push_back(o);
                            addObjs(o->GetChildren());
                        }
                    }
                };
            addObjs(rootObjs);
        }

        std::string currentName = "None";
        if (*ptr != 0 && component && component->GetGameObject() && component->GetGameObject()->GetScene()) {
            auto currentObj = component->GetGameObject()->GetScene()->FindGameObjectByID(*ptr);
            if (currentObj) {
                currentName = currentObj->GetName();
            }
        }

        std::weak_ptr<GameObject> weakOwner = (component && component->GetGameObject())
                                                  ? component->GetGameObject()->weak_from_this()
                                                  : std::weak_ptr<GameObject>{};

        if (ImGui::BeginCombo(hiddenName.c_str(), currentName.c_str())) {
            if (ImGui::Selectable("None", *ptr == 0)) {
                uint64_t oldVal = *ptr;
                *ptr = 0;
                if (actionManager) {
                    actionManager->PushAndExecute(
                        std::make_unique<ChangeValueCommand<uint64_t>>(oldVal, 0, [weakOwner, ptr](const uint64_t& v) {
                            if (auto owner = weakOwner.lock(); owner && !owner->IsDestroyed()) {
                                *ptr = v;
                            }
                        }));
                }
            }
            for (const auto& obj : allObjs) {
                if (!obj || obj->IsDestroyed()) {
                    continue;
                }
                bool isSelected = (*ptr == obj->GetInstanceID());
                std::string displayName = obj->GetName();
                if (displayName.empty()) {
                    displayName = "Unnamed Object";
                }

                if (ImGui::Selectable(displayName.c_str(), isSelected)) {
                    uint64_t oldVal = *ptr;
                    uint64_t newVal = obj->GetInstanceID();
                    *ptr = newVal;
                    if (actionManager) {
                        actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<uint64_t>>(
                            oldVal, newVal, [weakOwner, ptr](const uint64_t& v) {
                                if (auto owner = weakOwner.lock(); owner && !owner->IsDestroyed()) {
                                    *ptr = v;
                                }
                            }));
                    }
                }
                if (isSelected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        return true;
    }
};

} // namespace

// ============================================================================
// PropertyDrawerRegistry 実装
// ============================================================================

PropertyDrawerRegistry& PropertyDrawerRegistry::GetInstance() {
    static PropertyDrawerRegistry instance;
    return instance;
}

PropertyDrawerRegistry::PropertyDrawerRegistry() {
    RegisterDefaultDrawers();
}

void PropertyDrawerRegistry::RegisterDrawer(ComponentPropertyType type, std::unique_ptr<IPropertyDrawer> drawer) {
    drawers_[type] = std::move(drawer);
}

IPropertyDrawer* PropertyDrawerRegistry::GetDrawer(ComponentPropertyType type) const {
    auto it = drawers_.find(type);
    if (it != drawers_.end()) {
        return it->second.get();
    }
    return nullptr;
}

void PropertyDrawerRegistry::RegisterDefaultDrawers() {
    RegisterDrawer(ComponentPropertyType::Float, std::make_unique<FloatPropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::Int, std::make_unique<IntPropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::Bool, std::make_unique<BoolPropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::Float2, std::make_unique<Float2PropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::Float3, std::make_unique<Float3PropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::Float4, std::make_unique<Float4PropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::Enum, std::make_unique<EnumPropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::String, std::make_unique<StringPropertyDrawer>());
    RegisterDrawer(ComponentPropertyType::GameObjectRef, std::make_unique<GameObjectRefPropertyDrawer>());
}

#endif
