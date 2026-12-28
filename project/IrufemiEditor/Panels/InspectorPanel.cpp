#include "Panels/InspectorPanel.h"

#ifdef EditorMode
#include "imgui/imgui.h"
#include "Core/EditorManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Framework/Scene/SceneManager.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include "Core/EditorTheme.h"
#include "Inspectors/ComponentEditorRegistry.h"
#include "Commands/EditorActionManager.h"
#include "Commands/EditorCommands.h"
#include "Framework/Component/ComponentFactory.h"
#include "Framework/Component/TransformComponent.h"
#include "UI/ComponentUIHelpers.h"
#include <unordered_set>
#include <unordered_map>
#include <map>
#include <cmath>
#include <cstring>

using namespace Irufemi;

void InspectorPanel::Initialize(EditorManager* editorManager) {
    editorManager_ = editorManager;
}

void InspectorPanel::Draw() {
    if (!editorManager_) {
        return;
    }

    ImGui::Begin(GetName(), &isOpen_);

    // 複数オブジェクトが選択されている場合は専用のマルチオブジェクト編集UIへ分岐
    auto selectedObjects = editorManager_->GetSelectedObjects();
    if (selectedObjects.size() > 1) {
        DrawMultiObjectInspector(selectedObjects);
        ImGui::End();
        return;
    }

    if (auto selected = editorManager_->GetSelectedObject()) {
        // ロック中のオブジェクトは誤編集を防ぐため配下のUI操作をすべて無効化
        bool isLocked = selected->GetIsLocked();
        if (isLocked) {
            ImGui::BeginDisabled();
        }

        // --- Prefab Instance Header (Unity/UnrealライクなNested Prefabバナー + Apply) ---
        // 自身または祖先から最寄りのPrefabインスタンスルートを検索し、子ノード選択中でも即Apply/Open可能にする
        {
            std::shared_ptr<GameObject> prefabRoot = selected;
            while (prefabRoot && prefabRoot->GetSourcePrefabPath().empty()) {
                prefabRoot = prefabRoot->GetParent();
            }
            if (prefabRoot && !prefabRoot->GetSourcePrefabPath().empty()) {
                ComponentUIHelpers::DrawPrefabHeaderBanner(prefabRoot->GetSourcePrefabPath(), prefabRoot);
            }
        }

        // オブジェクト名の編集欄（フォーカス解除時に変更前との差分でUndoコマンドを登録）
        char nameBuffer[256];
        strncpy_s(nameBuffer, selected->GetName().c_str(), sizeof(nameBuffer) - 1);

        ImGui::SetNextItemWidth(ImGui::GetWindowWidth() - 150); // Deleteボタンのスペースを確保
        if (ImGui::InputText("Name", nameBuffer, sizeof(nameBuffer))) {
            selected->SetName(nameBuffer);
        }
        if (ImGui::IsItemActivated()) {
            editingStartName_ = selected->GetName();
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            std::string endName = selected->GetName();
            if (auto* actionManager = editorManager_->GetActionManager()) {
                actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::string>>(
                    editingStartName_, endName, [selected](const std::string& s) { selected->SetName(s); }));
            }
        }

        // --- オブジェクト削除ボタン（赤色で右端に配置） ---
        ImGui::SameLine(ImGui::GetWindowWidth() - 80);
        {
            EditorTheme::ScopedDangerButton dangerStyle;
            if (ImGui::Button("Delete", ImVec2(70, 0))) {
                if (auto actionManager = editorManager_->GetActionManager()) {
                    actionManager->DeleteObject(selected);
                }
            }
        }
        // ------------------------------------------------

        ImGui::Separator();

        // コンポーネントのUIを描画
        if (auto sel = editorManager_->GetSelectedObject()) {
            auto* actionManager = editorManager_->GetActionManager();
            if (auto registry = editorManager_->GetComponentEditorRegistry()) {
                for (const auto& comp : sel->GetComponents()) {
                    registry->DrawComponent(comp.get(), actionManager);
                }
            }

            ImGui::Separator();
            ImGui::Spacing();

            if (ImGui::Button("Add Component", ImVec2(-1, 30))) {
                ImGui::OpenPopup("AddComponentPopup");
            }

            // コンポーネント追加・削除ポップアップ（既存チェックとレンダラー単一制約を適用）
            if (ImGui::BeginPopup("AddComponentPopup")) {
                bool hasAnyRenderer = false;
                std::unordered_set<std::string> existingComponents;

                for (const auto& comp : sel->GetComponents()) {
                    if (!comp) {
                        continue;
                    }
                    std::string name = comp->GetComponentName();
                    existingComponents.insert(name);

                    if (name.find("Renderer") != std::string::npos) {
                        hasAnyRenderer = true;
                    }
                }

                // カテゴリ分類（コンポーネント登録数の変化を検知してキャッシュ再構築）
                static std::map<std::string, std::vector<std::string>> sCategoriesCache;
                static size_t sLastFactoryMapSize = 0;

                const auto& factoryMap = ComponentFactory::GetFactoryMap();
                if (sLastFactoryMapSize != factoryMap.size()) {
                    sCategoriesCache.clear();
                    for (const auto& [name, reg] : factoryMap) {
                        if (name == "TransformComponent") {
                            continue; // 常設・着脱不可の不変コンポーネントのため追加メニューから除外
                        }
                        sCategoriesCache[reg.category].push_back(name);
                    }
                    sLastFactoryMapSize = factoryMap.size();
                }
                const auto& categories = sCategoriesCache;

                // カテゴリごとにメニューを描画
                for (const auto& [category, names] : categories) {
                    if (ImGui::BeginMenu(category.c_str())) {
                        bool isRendererCat = (category == "Renderer");

                        if (isRendererCat && hasAnyRenderer) {
                            ImGui::TextDisabled("Only one renderer is allowed.");
                            ImGui::Separator();
                        }

                        for (const auto& compName : names) {
                            bool alreadyAdded = existingComponents.find(compName) != existingComponents.end();

                            if (alreadyAdded) {
                                ImGui::TextDisabled("%s (Already added)", compName.c_str());
                            } else if (isRendererCat && hasAnyRenderer) {
                                ImGui::TextDisabled("%s", compName.c_str()); // レンダラー重複制限
                            } else {
                                if (ImGui::Selectable(compName.c_str())) {
                                    auto comp = ComponentFactory::Create(compName);
                                    if (actionManager && comp) {
                                        actionManager->PushAndExecute(std::make_unique<AddComponentCommand>(sel, comp));
                                    }
                                }
                            }
                        }
                        ImGui::EndMenu();
                    }
                }

                ImGui::Separator();

                if (ImGui::BeginMenu("Remove Component")) {
                    bool hasRemovable = false;
                    for (auto& comp : sel->GetComponents()) {
                        if (!comp) {
                            continue;
                        }
                        std::string compName = comp->GetComponentName();
                        if (compName == "TransformComponent") {
                            continue; // Transformは削除不可
                        }

                        hasRemovable = true;
                        if (ImGui::Selectable(compName.c_str())) {
                            if (actionManager) {
                                actionManager->PushAndExecute(std::make_unique<RemoveComponentCommand>(sel, comp));
                            }
                            ImGui::CloseCurrentPopup();
                            break;
                        }
                    }
                    if (!hasRemovable) {
                        ImGui::TextDisabled("No removable components.");
                    }
                    ImGui::EndMenu();
                }

                ImGui::EndPopup();
            }
        }

        if (isLocked) {
            ImGui::EndDisabled();
        }
    } else {
        ImGui::Text("No object selected.");
    }

    ImGui::End();
}

void InspectorPanel::DrawMultiObjectInspector(const std::vector<std::shared_ptr<GameObject>>& selectedObjects) {
    auto* actionManager = editorManager_->GetActionManager();
    BaseScene* activeScene =
        (!selectedObjects.empty() && selectedObjects[0]) ? selectedObjects[0]->GetScene() : nullptr;

    // --- ヘッダーバナー & 一括削除 ---
    ImGui::TextColored(ImVec4(0.4f, 0.85f, 1.0f, 1.0f), "%zu Objects Selected (Multi-Object Editing)",
                       selectedObjects.size());
    ImGui::SameLine(ImGui::GetWindowWidth() - 95);
    {
        EditorTheme::ScopedDangerButton dangerStyle;
        if (ImGui::Button("Delete All", ImVec2(85, 0)) && actionManager && activeScene) {
            auto batch = std::make_unique<CompositeCommand>();
            for (const auto& obj : selectedObjects) {
                if (obj && !obj->GetIsLocked()) {
                    batch->Add(std::make_unique<DeleteObjectCommand>(activeScene, obj));
                }
            }
            if (!batch->IsEmpty()) {
                actionManager->PushAndExecute(std::move(batch));
                editorManager_->ClearSelectedObject();
                return;
            }
        }
    }

    ImGui::Separator();

    // --- Active / Locked の一括トグル（Mixed Value 表示対応） ---
    {
        bool firstActive = selectedObjects[0]->GetIsActive();
        bool activeMixed = false;
        bool firstLocked = selectedObjects[0]->GetIsLocked();
        bool lockedMixed = false;
        for (size_t i = 1; i < selectedObjects.size(); ++i) {
            if (selectedObjects[i]->GetIsActive() != firstActive) {
                activeMixed = true;
            }
            if (selectedObjects[i]->GetIsLocked() != firstLocked) {
                lockedMixed = true;
            }
        }

        bool activeVal = activeMixed ? false : firstActive;
        if (ImGui::Checkbox(activeMixed ? "Active [Mixed]##MultiActive" : "Active##MultiActive", &activeVal)) {
            if (actionManager) {
                auto batch = std::make_unique<CompositeCommand>();
                for (const auto& obj : selectedObjects) {
                    if (!obj) {
                        continue;
                    }
                    bool oldVal = obj->GetIsActive();
                    if (oldVal != activeVal) {
                        batch->Add(std::make_unique<ChangeValueCommand<bool>>(oldVal, activeVal,
                                                                              [obj](bool v) { obj->SetIsActive(v); }));
                    }
                }
                if (!batch->IsEmpty()) {
                    actionManager->PushAndExecute(std::move(batch));
                }
            }
        }

        ImGui::SameLine();
        bool lockedVal = lockedMixed ? false : firstLocked;
        if (ImGui::Checkbox(lockedMixed ? "Locked [Mixed]##MultiLocked" : "Locked##MultiLocked", &lockedVal)) {
            if (actionManager) {
                auto batch = std::make_unique<CompositeCommand>();
                for (const auto& obj : selectedObjects) {
                    if (!obj) {
                        continue;
                    }
                    bool oldVal = obj->GetIsLocked();
                    if (oldVal != lockedVal) {
                        batch->Add(std::make_unique<ChangeValueCommand<bool>>(oldVal, lockedVal,
                                                                              [obj](bool v) { obj->SetIsLocked(v); }));
                    }
                }
                if (!batch->IsEmpty()) {
                    actionManager->PushAndExecute(std::move(batch));
                }
            }
        }
    }

    ImGui::Separator();

    // --- 共通 TransformComponent の一括編集（Mixed 検出 & CompositeCommand Undo） ---
    if (ImGui::CollapsingHeader("TransformComponent (Shared)", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto approxEq = [](float a, float b) { return std::abs(a - b) <= 1e-4f; };
        auto vec3Mixed = [&](auto getter, Vector3& outFirst) {
            outFirst = getter(selectedObjects[0]->GetTransform());
            for (size_t i = 1; i < selectedObjects.size(); ++i) {
                Vector3 v = getter(selectedObjects[i]->GetTransform());
                if (!approxEq(v.x, outFirst.x) || !approxEq(v.y, outFirst.y) || !approxEq(v.z, outFirst.z)) {
                    return true;
                }
            }
            return false;
        };

        auto drawMultiVec3 = [&](const char* label, const char* id, auto getter, auto setter, float speed) {
            Vector3 val{};
            bool isMixed = vec3Mixed(getter, val);
            std::string displayLabel = isMixed ? (std::string(label) + " [Mixed]" + id) : (std::string(label) + id);
            static std::unordered_map<ImGuiID, std::vector<Vector3>> sStartVec3Sessions;
            const ImGuiID itemId = ImGui::GetID(displayLabel.c_str());

            if (ImGui::DragFloat3(displayLabel.c_str(), &val.x, speed)) {
                for (const auto& obj : selectedObjects) {
                    if (obj && !obj->GetIsLocked()) {
                        if (auto* t = obj->GetTransform()) {
                            setter(t, val);
                        }
                    }
                }
            }
            if (ImGui::IsItemActivated()) {
                std::vector<Vector3> starts;
                starts.reserve(selectedObjects.size());
                for (const auto& obj : selectedObjects) {
                    starts.push_back((obj && obj->GetTransform()) ? getter(obj->GetTransform()) : Vector3{});
                }
                sStartVec3Sessions[itemId] = std::move(starts);
            }
            if (ImGui::IsItemDeactivatedAfterEdit() && actionManager) {
                auto it = sStartVec3Sessions.find(itemId);
                if (it != sStartVec3Sessions.end()) {
                    auto batch = std::make_unique<CompositeCommand>();
                    for (size_t i = 0; i < selectedObjects.size() && i < it->second.size(); ++i) {
                        auto obj = selectedObjects[i];
                        if (!obj || obj->GetIsLocked() || !obj->GetTransform()) {
                            continue;
                        }
                        Vector3 oldV = it->second[i];
                        Vector3 newV = getter(obj->GetTransform());
                        if (!approxEq(oldV.x, newV.x) || !approxEq(oldV.y, newV.y) || !approxEq(oldV.z, newV.z)) {
                            batch->Add(std::make_unique<ChangeValueCommand<Vector3>>(
                                oldV, newV, [obj, setter](const Vector3& v) {
                                    if (auto* t = obj->GetTransform()) {
                                        setter(t, v);
                                    }
                                }));
                        }
                    }
                    if (!batch->IsEmpty()) {
                        actionManager->PushAndExecute(std::move(batch));
                    }
                    sStartVec3Sessions.erase(it);
                }
            } else if (ImGui::IsItemDeactivated()) {
                sStartVec3Sessions.erase(itemId);
            }
        };

        drawMultiVec3(
            "Position", "##MultiPos", [](TransformComponent* t) { return t->GetPosition(); },
            [](TransformComponent* t, const Vector3& v) { t->SetPosition(v); }, 0.1f);
        drawMultiVec3(
            "Rotation", "##MultiRot", [](TransformComponent* t) { return t->GetRotation(); },
            [](TransformComponent* t, const Vector3& v) { t->SetRotation(v); }, 0.01f);
        drawMultiVec3(
            "Scale", "##MultiScale", [](TransformComponent* t) { return t->GetScale(); },
            [](TransformComponent* t, const Vector3& v) { t->SetScale(v); }, 0.05f);
    }

    // --- 共通コンポーネント（積集合）のプロパティ一括編集 ---
    const auto& firstComps = selectedObjects[0]->GetComponents();
    for (const auto& firstComp : firstComps) {
        if (!firstComp) {
            continue;
        }
        const std::string compName = firstComp->GetComponentName();
        if (compName == "TransformComponent") {
            continue; // 上部専用セクションで描画済み
        }

        // 全選択オブジェクトに同一コンポーネントが存在するか収集
        std::vector<std::shared_ptr<Component>> matchedComps;
        matchedComps.reserve(selectedObjects.size());
        matchedComps.push_back(firstComp);
        bool allHaveComp = true;
        for (size_t i = 1; i < selectedObjects.size(); ++i) {
            std::shared_ptr<Component> found;
            for (const auto& c : selectedObjects[i]->GetComponents()) {
                if (c && c->GetComponentName() == compName) {
                    found = c;
                    break;
                }
            }
            if (!found) {
                allHaveComp = false;
                break;
            }
            matchedComps.push_back(std::move(found));
        }
        if (!allHaveComp) {
            continue;
        }

        std::string headerTitle = compName + " (Shared)##Multi_" + compName;
        if (!ImGui::CollapsingHeader(headerTitle.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            continue;
        }

        auto& firstProps = firstComp->GetProperties();
        if (firstProps.empty()) {
            ImGui::TextDisabled("No editable shared properties.");
            continue;
        }

        ImGui::PushID(compName.c_str());
        for (size_t propIdx = 0; propIdx < firstProps.size(); ++propIdx) {
            const auto& baseProp = firstProps[propIdx];
            // 全コンポーネントから同名・同型のプロパティを収集
            std::vector<const ComponentProperty*> targetProps;
            targetProps.reserve(matchedComps.size());
            for (const auto& c : matchedComps) {
                auto& props = c->GetProperties();
                for (const auto& p : props) {
                    if (p.name == baseProp.name && p.type == baseProp.type) {
                        targetProps.push_back(&p);
                        break;
                    }
                }
            }
            if (targetProps.size() != matchedComps.size()) {
                continue;
            }

            // プロパティ型（Bool / Float / Int）ごとにMixed判定とCompositeCommandによる一括Undoを実装
            if (baseProp.type == ComponentPropertyType::Bool) {
                bool* firstPtr = targetProps[0]->GetData<bool>();
                if (!firstPtr) {
                    continue;
                }
                bool val = *firstPtr;
                bool isMixed = false;
                for (size_t i = 1; i < targetProps.size(); ++i) {
                    bool* p = targetProps[i]->GetData<bool>();
                    if (!p || *p != val) {
                        isMixed = true;
                        break;
                    }
                }
                std::string label = isMixed ? (baseProp.name + " [Mixed]") : baseProp.name;
                if (ImGui::Checkbox(label.c_str(), &val) && actionManager) {
                    auto batch = std::make_unique<CompositeCommand>();
                    for (size_t i = 0; i < targetProps.size(); ++i) {
                        bool* p = targetProps[i]->GetData<bool>();
                        if (!p) {
                            continue;
                        }
                        bool oldV = *p;
                        auto cb = targetProps[i]->onChanged;
                        std::weak_ptr<Component> weakComp = matchedComps[i];
                        batch->Add(std::make_unique<ChangeValueCommand<bool>>(oldV, val, [weakComp, p, cb](bool v) {
                            if (auto comp = weakComp.lock()) {
                                *p = v;
                                if (cb) {
                                    cb();
                                }
                            }
                        }));
                    }
                    if (!batch->IsEmpty()) {
                        actionManager->PushAndExecute(std::move(batch));
                    }
                }
            } else if (baseProp.type == ComponentPropertyType::Float) {
                float* firstPtr = targetProps[0]->GetData<float>();
                if (!firstPtr) {
                    continue;
                }
                float val = *firstPtr;
                bool isMixed = false;
                for (size_t i = 1; i < targetProps.size(); ++i) {
                    float* p = targetProps[i]->GetData<float>();
                    if (!p || std::abs(*p - val) > 1e-4f) {
                        isMixed = true;
                        break;
                    }
                }
                std::string label = isMixed ? (baseProp.name + " [Mixed]") : baseProp.name;
                static std::unordered_map<ImGuiID, std::vector<float>> sStartFloats;
                const ImGuiID itemId = ImGui::GetID(label.c_str());

                if (ImGui::DragFloat(label.c_str(), &val, 0.05f, baseProp.minVal, baseProp.maxVal)) {
                    for (const auto* tp : targetProps) {
                        if (float* p = tp->GetData<float>()) {
                            *p = val;
                            if (tp->onChanged) {
                                tp->onChanged();
                            }
                        }
                    }
                }
                if (ImGui::IsItemActivated()) {
                    std::vector<float> starts;
                    for (const auto* tp : targetProps) {
                        float* p = tp->GetData<float>();
                        starts.push_back(p ? *p : 0.0f);
                    }
                    sStartFloats[itemId] = std::move(starts);
                }
                if (ImGui::IsItemDeactivatedAfterEdit() && actionManager) {
                    auto it = sStartFloats.find(itemId);
                    if (it != sStartFloats.end()) {
                        auto batch = std::make_unique<CompositeCommand>();
                        for (size_t i = 0; i < targetProps.size() && i < it->second.size(); ++i) {
                            float* p = targetProps[i]->GetData<float>();
                            if (!p) {
                                continue;
                            }
                            float oldV = it->second[i];
                            float newV = *p;
                            if (std::abs(oldV - newV) > 1e-5f) {
                                auto cb = targetProps[i]->onChanged;
                                std::weak_ptr<Component> weakComp = matchedComps[i];
                                batch->Add(
                                    std::make_unique<ChangeValueCommand<float>>(oldV, newV, [weakComp, p, cb](float v) {
                                        if (auto comp = weakComp.lock()) {
                                            *p = v;
                                            if (cb) {
                                                cb();
                                            }
                                        }
                                    }));
                            }
                        }
                        if (!batch->IsEmpty()) {
                            actionManager->PushAndExecute(std::move(batch));
                        }
                        sStartFloats.erase(it);
                    }
                } else if (ImGui::IsItemDeactivated()) {
                    sStartFloats.erase(itemId);
                }
            } else if (baseProp.type == ComponentPropertyType::Int) {
                int32_t* firstPtr = targetProps[0]->GetData<int32_t>();
                if (!firstPtr) {
                    continue;
                }
                int32_t val = *firstPtr;
                bool isMixed = false;
                for (size_t i = 1; i < targetProps.size(); ++i) {
                    int32_t* p = targetProps[i]->GetData<int32_t>();
                    if (!p || *p != val) {
                        isMixed = true;
                        break;
                    }
                }
                std::string label = isMixed ? (baseProp.name + " [Mixed]") : baseProp.name;
                static std::unordered_map<ImGuiID, std::vector<int32_t>> sStartInts;
                const ImGuiID itemId = ImGui::GetID(label.c_str());

                if (ImGui::DragInt(label.c_str(), &val, 1.0f, static_cast<int>(baseProp.minVal),
                                   static_cast<int>(baseProp.maxVal))) {
                    for (const auto* tp : targetProps) {
                        if (int32_t* p = tp->GetData<int32_t>()) {
                            *p = val;
                            if (tp->onChanged) {
                                tp->onChanged();
                            }
                        }
                    }
                }
                if (ImGui::IsItemActivated()) {
                    std::vector<int32_t> starts;
                    for (const auto* tp : targetProps) {
                        int32_t* p = tp->GetData<int32_t>();
                        starts.push_back(p ? *p : 0);
                    }
                    sStartInts[itemId] = std::move(starts);
                }
                if (ImGui::IsItemDeactivatedAfterEdit() && actionManager) {
                    auto it = sStartInts.find(itemId);
                    if (it != sStartInts.end()) {
                        auto batch = std::make_unique<CompositeCommand>();
                        for (size_t i = 0; i < targetProps.size() && i < it->second.size(); ++i) {
                            int32_t* p = targetProps[i]->GetData<int32_t>();
                            if (!p) {
                                continue;
                            }
                            int32_t oldV = it->second[i];
                            int32_t newV = *p;
                            if (oldV != newV) {
                                auto cb = targetProps[i]->onChanged;
                                std::weak_ptr<Component> weakComp = matchedComps[i];
                                batch->Add(std::make_unique<ChangeValueCommand<int32_t>>(
                                    oldV, newV, [weakComp, p, cb](int32_t v) {
                                        if (auto comp = weakComp.lock()) {
                                            *p = v;
                                            if (cb) {
                                                cb();
                                            }
                                        }
                                    }));
                            }
                        }
                        if (!batch->IsEmpty()) {
                            actionManager->PushAndExecute(std::move(batch));
                        }
                        sStartInts.erase(it);
                    }
                } else if (ImGui::IsItemDeactivated()) {
                    sStartInts.erase(itemId);
                }
            }
        }
        ImGui::PopID();
    }
}
#endif // EditorMode
