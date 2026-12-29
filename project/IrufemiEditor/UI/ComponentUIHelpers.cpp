#include "UI/ComponentUIHelpers.h"
#include <cstdint>
#include "UI/PropertyDrawer.h"
#include "UI/EditorDragDrop.h"

#ifdef EditorMode
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/Log.h"
#include "Framework/Scene/SceneSerializer.h"
#include "Physics/CollisionManager.h"
#include <iostream>
#include "Framework/Scene/BaseScene.h"
#include "Resource/Model/ModelManager.h"
#include "Resource/Model/AnimationManager.h"
#include "Resource/Texture/TextureManager.h"
#include "EngineResources/FontAwesome/IconsFontAwesome6.h"
#include "Framework/Component/Utility/SplineComponent.h"
#include "Framework/Component/Utility/SplineNodeComponent.h"
#include "Renderer/Object/Particle/ParticleObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/EditorManager.h"
#include "Core/Utility/FileSystem.h"
#include "Core/Utility/JsonUtility.h"
#include "Commands/EditorCommands.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <filesystem>
#include <unordered_map>

namespace Irufemi::Editor::UI {

std::shared_ptr<Component> GetSharedComponent(GameObject* go, Component* comp) {
    if (!go || !comp) {
        return nullptr;
    }
    // Undoコマンドへ安全に渡すため、生ポインタから所有権を持つshared_ptrを逆引き
    for (auto& c : go->GetComponents()) {
        if (c.get() == comp) {
            return c;
        }
    }
    return nullptr;
}

void DrawCollisionLayerGUI(Component* comp, EditorActionManager* actionManager, uint32_t& layer, uint32_t& mask) {
    if (!comp) {
        return;
    }
    auto* go = comp->GetGameObject();
    auto* scene = go ? go->GetScene() : nullptr;
    auto* engine = scene ? scene->GetEngine() : nullptr;
    auto* cm = engine ? engine->GetCollisionManager() : nullptr;
    if (!cm) {
        return;
    }

    const auto& layerNames = cm->GetLayerNames();
    if (layerNames.empty()) {
        return;
    }

    if (BeginPropertyTable("CollisionLayerTable")) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.8f, 0.8f, 1.0f, 1.0f), "Collision Settings");
        ImGui::TableSetColumnIndex(1);
        ImGui::Separator();
        ImGui::TableSetColumnIndex(2);
        ImGui::Separator();

        // 現在のビットフラグから該当レイヤーインデックスを特定し、選択コンボを描画
        int32_t currentLayerIndex = 0;
        for (int32_t i = 0; i < layerNames.size(); ++i) {
            if (layer == (1u << i)) {
                currentLayerIndex = i;
                break;
            }
        }

        ImGui::TableNextRow();
        DrawPropertyLabel("Layer");
        ImGui::TableSetColumnIndex(1);
        ImGui::PushItemWidth(-1);
        if (ImGui::BeginCombo("##Layer", layerNames[currentLayerIndex].c_str())) {
            for (int32_t i = 0; i < layerNames.size(); ++i) {
                bool isSelected = (currentLayerIndex == i);
                if (ImGui::Selectable(layerNames[i].c_str(), isSelected)) {
                    uint32_t newLayer = (1u << i);
                    PushInstantUndo(actionManager, layer, newLayer, &layer);
                }
                if (isSelected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopItemWidth();
        DrawPropertyResetButton("##LayerReset", layer != 1u, [&]() {
            uint32_t oldL = layer;
            PushInstantUndo(actionManager, oldL, 1u, &layer);
        });

        // 衝突対象マスクのツリー展開UI（All/None一括ボタンとレイヤー別チェックボックス）
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        bool treeOpen =
            ImGui::TreeNodeEx("Collision Mask", ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_AllowOverlap);

        if (treeOpen) {
            ImGui::TableSetColumnIndex(1);
            if (ImGui::Button("All", ImVec2(50, 0))) {
                PushInstantUndo(actionManager, mask, 0xFFFFFFFF, &mask);
            }
            ImGui::SameLine();
            if (ImGui::Button("None", ImVec2(50, 0))) {
                PushInstantUndo(actionManager, mask, 0u, &mask);
            }

            for (int32_t i = 0; i < layerNames.size(); ++i) {
                ImGui::TableNextRow();
                DrawPropertyLabel(layerNames[i].c_str());
                ImGui::TableSetColumnIndex(1);

                bool isMasked = (mask & (1u << i)) != 0;
                if (ImGui::Checkbox((std::string("##Mask") + std::to_string(i)).c_str(), &isMasked)) {
                    uint32_t newMask = mask;
                    if (isMasked) {
                        newMask |= (1u << i);
                    } else {
                        newMask &= ~(1u << i);
                    }
                    PushInstantUndo(actionManager, mask, newMask, &mask);
                }
            }
            ImGui::TreePop();
        }

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        if (ImGui::Button("Edit Layers...")) {
            ImGui::OpenPopup("Edit Layers");
        }

        EndPropertyTable();
    }

    // レイヤー名の編集・追加・削除を行うモーダルダイアログ（最大32レイヤー）
    if (ImGui::BeginPopupModal("Edit Layers", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Manage Collision Layers");
        ImGui::Separator();

        for (int32_t i = 0; i < layerNames.size(); ++i) {
            ImGui::PushID(i);
            ImGui::Text("%2d: ", i);
            ImGui::SameLine();

            if (i == 0) {
                ImGui::TextDisabled("%s (Fixed)", layerNames[i].c_str());
            } else {
                char nameBuffer[64];
                strncpy_s(nameBuffer, sizeof(nameBuffer), layerNames[i].c_str(), _TRUNCATE);

                ImGui::SetNextItemWidth(150);
                if (ImGui::InputText("##Name", nameBuffer, sizeof(nameBuffer))) {
                    cm->RenameLayer(i, nameBuffer);
                }
                ImGui::SameLine();
                if (ImGui::Button("X")) {
                    cm->RemoveLayer(i);
                    ImGui::PopID();
                    break;
                }
            }
            ImGui::PopID();
        }

        if (layerNames.size() < 32) {
            if (ImGui::Button("+ Add New Layer")) {
                cm->AddLayer("New Layer");
            }
        } else {
            ImGui::TextDisabled("Max layers reached (32).");
        }

        ImGui::Separator();
        if (ImGui::Button("Close", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void DrawFallbackPropertiesGUI(Component* component, EditorActionManager* actionManager) {
    if (!component) {
        return;
    }
    const auto& props = component->GetProperties();
    if (props.empty()) {
        return;
    }

    const std::string componentName = component->GetComponentName();
    ImGui::PushID(component);
    bool headerOpen = ImGui::CollapsingHeader(componentName.c_str(), ImGuiTreeNodeFlags_DefaultOpen);

    if (DrawComponentContextMenu(component, actionManager)) {
        ImGui::PopID();
        return;
    }

    if (headerOpen) {
        // 専用エディタ未実装コンポーネント向けに、登録プロパティから3列テーブルUIを自動生成
        ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV;
        if (ImGui::BeginTable("PropertiesTable", 3, flags)) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
            ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, 24.0f);

            for (const auto& prop : props) {
                ImGui::PushID(prop.name.c_str());

                // 現在値とデフォルト値を比較し、変更がある場合のみUndo対応のリセットボタンを描画
                auto drawResetButton = [&]() {
                    if (!prop.defaultValue.is_null()) {
                        bool isModified = false;
                        auto isFloatDiff = [](float a, float b) { return std::abs(a - b) > 1e-5f; };

                        switch (prop.type) {
                        case ComponentPropertyType::Float: {
                            if (auto* v = prop.GetData<float>()) {
                                isModified = isFloatDiff(*v, prop.defaultValue.get<float>());
                            }
                            break;
                        }
                        case ComponentPropertyType::Enum:
                        case ComponentPropertyType::Int: {
                            if (auto* v = prop.GetData<int32_t>()) {
                                isModified = (*v != prop.defaultValue.get<int32_t>());
                            }
                            break;
                        }
                        case ComponentPropertyType::Bool: {
                            if (auto* v = prop.GetData<bool>()) {
                                isModified = (*v != prop.defaultValue.get<bool>());
                            }
                            break;
                        }
                        case ComponentPropertyType::String: {
                            if (auto* v = prop.GetData<std::string>()) {
                                isModified = (*v != prop.defaultValue.get<std::string>());
                            }
                            break;
                        }
                        case ComponentPropertyType::GameObjectRef: {
                            if (auto* v = prop.GetData<uint64_t>()) {
                                isModified = (*v != prop.defaultValue.get<uint64_t>());
                            }
                            break;
                        }
                        case ComponentPropertyType::Float2: {
                            if (auto* v = prop.GetData<Irufemi::Vector2>()) {
                                auto arr = prop.defaultValue;
                                if (arr.is_array() && arr.size() >= 2) {
                                    isModified = (isFloatDiff(v->x, arr[0].get<float>()) ||
                                                  isFloatDiff(v->y, arr[1].get<float>()));
                                }
                            }
                            break;
                        }
                        case ComponentPropertyType::Float3: {
                            if (auto* v = prop.GetData<Irufemi::Vector3>()) {
                                auto arr = prop.defaultValue;
                                if (arr.is_array() && arr.size() >= 3) {
                                    isModified = (isFloatDiff(v->x, arr[0].get<float>()) ||
                                                  isFloatDiff(v->y, arr[1].get<float>()) ||
                                                  isFloatDiff(v->z, arr[2].get<float>()));
                                }
                            }
                            break;
                        }
                        case ComponentPropertyType::Float4: {
                            if (auto* v = prop.GetData<Irufemi::Vector4>()) {
                                auto arr = prop.defaultValue;
                                if (arr.is_array() && arr.size() >= 4) {
                                    isModified = (isFloatDiff(v->x, arr[0].get<float>()) ||
                                                  isFloatDiff(v->y, arr[1].get<float>()) ||
                                                  isFloatDiff(v->z, arr[2].get<float>()) ||
                                                  isFloatDiff(v->w, arr[3].get<float>()));
                                }
                            }
                            break;
                        }
                        default:
                            break;
                        }

                        if (isModified) {
                            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.2f, 1.0f));
                            if (ImGui::Button((std::string(ICON_FA_ARROW_ROTATE_LEFT) + "##" + prop.name).c_str(),
                                              ImVec2(20, 0))) {
                                switch (prop.type) {
                                case ComponentPropertyType::Float: {
                                    if (auto* ptr = prop.GetData<float>()) {
                                        PushInstantUndo(actionManager, *ptr, prop.defaultValue.get<float>(), ptr,
                                                        prop.onChanged);
                                    }
                                    break;
                                }
                                case ComponentPropertyType::Enum:
                                case ComponentPropertyType::Int: {
                                    if (auto* ptr = prop.GetData<int32_t>()) {
                                        PushInstantUndo(actionManager, *ptr, prop.defaultValue.get<int32_t>(), ptr,
                                                        prop.onChanged);
                                    }
                                    break;
                                }
                                case ComponentPropertyType::Bool: {
                                    if (auto* ptr = prop.GetData<bool>()) {
                                        PushInstantUndo(actionManager, *ptr, prop.defaultValue.get<bool>(), ptr,
                                                        prop.onChanged);
                                    }
                                    break;
                                }
                                case ComponentPropertyType::String: {
                                    if (auto* ptr = prop.GetData<std::string>()) {
                                        PushInstantUndo(actionManager, *ptr, prop.defaultValue.get<std::string>(), ptr,
                                                        prop.onChanged);
                                    }
                                    break;
                                }
                                case ComponentPropertyType::GameObjectRef: {
                                    if (auto* ptr = prop.GetData<uint64_t>()) {
                                        PushInstantUndo(actionManager, *ptr, prop.defaultValue.get<uint64_t>(), ptr,
                                                        prop.onChanged);
                                    }
                                    break;
                                }
                                case ComponentPropertyType::Float2: {
                                    if (auto* ptr = prop.GetData<Irufemi::Vector2>()) {
                                        auto arr = prop.defaultValue;
                                        if (arr.is_array() && arr.size() >= 2) {
                                            Irufemi::Vector2 defaultVal{arr[0].get<float>(), arr[1].get<float>()};
                                            PushInstantUndo(actionManager, *ptr, defaultVal, ptr, prop.onChanged);
                                        }
                                    }
                                    break;
                                }
                                case ComponentPropertyType::Float3: {
                                    if (auto* ptr = prop.GetData<Irufemi::Vector3>()) {
                                        auto arr = prop.defaultValue;
                                        if (arr.is_array() && arr.size() >= 3) {
                                            Irufemi::Vector3 defaultVal{arr[0].get<float>(), arr[1].get<float>(),
                                                                        arr[2].get<float>()};
                                            PushInstantUndo(actionManager, *ptr, defaultVal, ptr, prop.onChanged);
                                        }
                                    }
                                    break;
                                }
                                case ComponentPropertyType::Float4: {
                                    if (auto* ptr = prop.GetData<Irufemi::Vector4>()) {
                                        auto arr = prop.defaultValue;
                                        if (arr.is_array() && arr.size() >= 4) {
                                            Irufemi::Vector4 defaultVal{arr[0].get<float>(), arr[1].get<float>(),
                                                                        arr[2].get<float>(), arr[3].get<float>()};
                                            PushInstantUndo(actionManager, *ptr, defaultVal, ptr, prop.onChanged);
                                        }
                                    }
                                    break;
                                }
                                default:
                                    break;
                                }
                            }
                            ImGui::PopStyleColor();
                            if (ImGui::IsItemHovered()) {
                                ImGui::SetTooltip("Reset to Default");
                            }
                        }
                    }
                };

                ImGui::TableNextRow();

                // プロパティ種別（見出し・区切り線・Vector3配列・一般型）に応じて行UIを描画
                if (prop.type == ComponentPropertyType::Header) {
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.8f, 0.8f, 1.0f, 1.0f), "%s", prop.name.c_str());
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Separator();
                    ImGui::TableSetColumnIndex(2);
                    ImGui::Separator();
                } else if (prop.type == ComponentPropertyType::Separator) {
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Separator();
                    ImGui::TableSetColumnIndex(1);
                    ImGui::Separator();
                    ImGui::TableSetColumnIndex(2);
                    ImGui::Separator();
                } else if (prop.type == ComponentPropertyType::Float3Array) {
                    ImGui::TableSetColumnIndex(0);
                    ImGui::AlignTextToFramePadding();
                    bool treeOpen =
                        ImGui::TreeNodeEx(("##Tree" + prop.name).c_str(),
                                          ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen |
                                              ImGuiTreeNodeFlags_AllowOverlap,
                                          "%s", prop.name.c_str());
                    if (!prop.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        ImGui::SetTooltip("%s", prop.tooltip.c_str());
                    }

                    ImGui::TableSetColumnIndex(1);
                    auto* arr = static_cast<std::vector<Irufemi::Vector3>*>(prop.GetRawData());
                    int32_t size = static_cast<int32_t>(arr->size());
                    ImGui::PushItemWidth(-1);
                    if (ImGui::InputInt(("##Size" + prop.name).c_str(), &size)) {
                        if (size >= 0) {
                            std::vector<Irufemi::Vector3> oldArr = *arr;
                            arr->resize(size);
                            std::vector<Irufemi::Vector3> newArr = *arr;
                            PushInstantUndo(actionManager, oldArr, newArr, arr);
                        }
                    }
                    ImGui::PopItemWidth();

                    if (treeOpen) {
                        for (size_t i = 0; i < arr->size(); ++i) {
                            ImGui::PushID(static_cast<int32_t>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);

                            ImGui::AlignTextToFramePadding();
                            ImGui::TreeNodeEx("ElementNode",
                                              ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                                  ImGuiTreeNodeFlags_Bullet,
                                              "Element %d", (int32_t)i);

                            ImGui::TableSetColumnIndex(1);
                            ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x - 30.0f);
                            ImGui::DragFloat3("##Element", &(*arr)[i].x, 0.1f);
                            CheckUndoRedoDrag(actionManager, &(*arr)[i]);
                            ImGui::PopItemWidth();

                            ImGui::SameLine();
                            if (ImGui::Button("-", ImVec2(24, 0))) {
                                std::vector<Irufemi::Vector3> oldArr = *arr;
                                arr->erase(arr->begin() + i);
                                std::vector<Irufemi::Vector3> newArr = *arr;
                                PushInstantUndo(actionManager, oldArr, newArr, arr);
                                ImGui::PopID();
                                break;
                            }
                            ImGui::PopID();
                        }
                        ImGui::TableNextRow();
                        ImGui::TableSetColumnIndex(1);
                        if (ImGui::Button("+", ImVec2(-1, 0))) {
                            std::vector<Irufemi::Vector3> oldArr = *arr;
                            arr->push_back(Irufemi::Vector3{0, 0, 0});
                            std::vector<Irufemi::Vector3> newArr = *arr;
                            PushInstantUndo(actionManager, oldArr, newArr, arr);
                        }
                        ImGui::TreePop();
                    }
                } else {
                    ImGui::TableSetColumnIndex(0);
                    ImGui::AlignTextToFramePadding();
                    ImGui::Text("%s", prop.name.c_str());
                    if (!prop.tooltip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                        ImGui::SetTooltip("%s", prop.tooltip.c_str());
                    }

                    ImGui::TableSetColumnIndex(1);
                    ImGui::PushItemWidth(-1);
                    std::string hiddenName = "##" + prop.name;

                    if (auto* drawer = PropertyDrawerRegistry::GetInstance().GetDrawer(prop.type)) {
                        drawer->Draw(hiddenName, prop, component, actionManager);
                    } else {
                        ImGui::TextDisabled("Unsupported Property Type");
                    }
                    ImGui::PopItemWidth();

                    ImGui::TableSetColumnIndex(2);
                    drawResetButton();
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        // SplineComponent専用の曲線モード切替・ベジェハンドル選択・ウェイポイント追加UI
        if (componentName == "SplineComponent") {
            ImGui::Spacing();
            auto* spline = static_cast<SplineComponent*>(component);

            // 曲線タイプ切替（Catmull-Rom / Cubic Bezier）
            int curveType = static_cast<int>(spline->GetCurveType());
            const char* curveTypes[] = {"Catmull-Rom", "Cubic Bezier"};
            if (ImGui::Combo("Curve Mode", &curveType, curveTypes, 2)) {
                spline->SetCurveType(static_cast<SplineCurveType>(curveType));
            }

            if (spline->GetCurveType() == SplineCurveType::CubicBezier) {
                if (ImGui::Button("Auto-Generate Bezier Tangents", ImVec2(-1, 0))) {
                    spline->GenerateAutoBezierTangents();
                }

                bool mirrorHandles = spline->GetMirrorBezierHandles();
                if (ImGui::Checkbox("Mirror In/Out Handles", &mirrorHandles)) {
                    spline->SetMirrorBezierHandles(mirrorHandles);
                }

                // SceneView 3D ギズモで直接ドラッグする対象ハンドルの選択
                const auto& waypoints = spline->GetWaypoints();
                int32_t editIdx = spline->GetEditingHandleWaypointIndex();
                bool editIsOut = spline->IsEditingHandleOut();
                if (editIdx >= static_cast<int32_t>(waypoints.size())) {
                    editIdx = -1;
                    spline->SetEditingHandleWaypointIndex(-1);
                }

                std::string previewLabel = "None (Object Transform)";
                if (editIdx >= 0) {
                    previewLabel = "WP #" + std::to_string(editIdx) + (editIsOut ? " Out" : " In");
                }
                if (ImGui::BeginCombo("3D Handle Gizmo", previewLabel.c_str())) {
                    if (ImGui::Selectable("None (Object Transform)", editIdx == -1)) {
                        spline->SetEditingHandleWaypointIndex(-1);
                    }
                    for (size_t i = 0; i < waypoints.size(); ++i) {
                        if (i > 0) {
                            std::string inLabel = "WP #" + std::to_string(i) + " In";
                            bool sel = (editIdx == static_cast<int32_t>(i)) && !editIsOut;
                            if (ImGui::Selectable(inLabel.c_str(), sel)) {
                                spline->SetEditingHandleWaypointIndex(static_cast<int32_t>(i));
                                spline->SetEditingHandleIsOut(false);
                            }
                        }
                        if (i + 1 < waypoints.size()) {
                            std::string outLabel = "WP #" + std::to_string(i) + " Out";
                            bool sel = (editIdx == static_cast<int32_t>(i)) && editIsOut;
                            if (ImGui::Selectable(outLabel.c_str(), sel)) {
                                spline->SetEditingHandleWaypointIndex(static_cast<int32_t>(i));
                                spline->SetEditingHandleIsOut(true);
                            }
                        }
                    }
                    ImGui::EndCombo();
                }
            }

            if (ImGui::Button("Add Waypoint at End", ImVec2(-1, 0))) {
                auto waypoints = spline->GetWaypoints();
                Irufemi::Vector3 newPos = {0.0f, 15.0f, 0.0f};
                if (waypoints.size() >= 2) {
                    const auto& p1 = waypoints[waypoints.size() - 2];
                    const auto& p2 = waypoints[waypoints.size() - 1];
                    Irufemi::Vector3 dir = {p2.x - p1.x, p2.y - p1.y, p2.z - p1.z};
                    newPos = {p2.x + dir.x, p2.y + dir.y, p2.z + dir.z};
                } else if (waypoints.size() == 1) {
                    newPos = {waypoints[0].x, waypoints[0].y, waypoints[0].z + 20.0f};
                }
                waypoints.push_back(newPos);
                spline->SetWaypoints(waypoints);
            }
        }
    }
    ImGui::PopID();
}
bool BeginPropertyTable(const char* tableId) {
    // 名前・値・リセットボタンの3列構成でインスペクタ共通のプロパティテーブルを開始
    ImGuiTableFlags flags = ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV;
    if (ImGui::BeginTable(tableId, 3, flags)) {
        ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
        ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, 24.0f);
        return true;
    }
    return false;
}

void EndPropertyTable() {
    ImGui::EndTable();
}

void DrawPropertyLabel(const char* label, const char* tooltip) {
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", label);
    if (tooltip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", tooltip);
    }
}

void DrawPropertyResetButton(const char* id, bool isModified, std::function<void()> resetAction) {
    ImGui::TableSetColumnIndex(2);
    if (isModified) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.8f, 0.2f, 1.0f));
        if (ImGui::Button((std::string(ICON_FA_ARROW_ROTATE_LEFT) + id).c_str(), ImVec2(20, 0))) {
            if (resetAction) {
                resetAction();
            }
        }
        ImGui::PopStyleColor();
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Reset to Default");
        }
    }
}

void SwitchColliderType(GameObject* go, ColliderComponent* oldComp, ColliderComponent::ColliderType newType,
                        EditorActionManager* actionManager) {
    if (!go || !oldComp) {
        return;
    }

    // 1. 共通プロパティの抽出
    Irufemi::Vector3 localOffset = {0.0f, 0.0f, 0.0f};
    bool isTrigger = oldComp->IsTrigger();
    bool isStatic = oldComp->IsStatic();
    uint32_t layer = oldComp->GetLayer();
    uint32_t mask = oldComp->GetMask();
    Irufemi::Vector3 pushbackMask = oldComp->GetPushbackMask();

    // 2. 寸法とオフセットの相互変換
    float convertedRadius = 1.0f;
    Irufemi::Vector3 convertedSize = {1.0f, 1.0f, 1.0f};

    if (oldComp->GetColliderType() == ColliderComponent::ColliderType::Sphere) {
        auto* sphere = static_cast<SphereColliderComponent*>(oldComp);
        localOffset = sphere->GetLocalOffset();
        convertedRadius = sphere->GetLocalRadius();
        convertedSize = {convertedRadius, convertedRadius, convertedRadius};
    } else if (oldComp->GetColliderType() == ColliderComponent::ColliderType::AABB) {
        auto* aabb = static_cast<AABBColliderComponent*>(oldComp);
        localOffset = aabb->GetLocalOffset();
        convertedSize = aabb->GetLocalSize();
        convertedRadius = (std::max)({convertedSize.x, convertedSize.y, convertedSize.z});
    } else if (oldComp->GetColliderType() == ColliderComponent::ColliderType::OBB) {
        auto* obb = static_cast<OBBColliderComponent*>(oldComp);
        localOffset = obb->GetLocalOffset();
        convertedSize = obb->GetLocalSize();
        convertedRadius = (std::max)({convertedSize.x, convertedSize.y, convertedSize.z});
    }

    // 3. 新しいコライダーコンポーネントの生成とプロパティ適用
    std::shared_ptr<ColliderComponent> newComp = nullptr;
    if (newType == ColliderComponent::ColliderType::Sphere) {
        auto sphere = std::make_shared<SphereColliderComponent>();
        sphere->SetLocalOffset(localOffset);
        sphere->SetLocalRadius(convertedRadius);
        newComp = sphere;
    } else if (newType == ColliderComponent::ColliderType::OBB) {
        auto obb = std::make_shared<OBBColliderComponent>();
        obb->SetLocalOffset(localOffset);
        obb->SetLocalSize(convertedSize);
        newComp = obb;
    } else if (newType == ColliderComponent::ColliderType::AABB) {
        auto aabb = std::make_shared<AABBColliderComponent>();
        aabb->SetLocalOffset(localOffset);
        aabb->SetLocalSize(convertedSize);
        newComp = aabb;
    }

    if (!newComp) {
        return;
    }

    newComp->SetTrigger(isTrigger);
    newComp->SetStatic(isStatic);
    newComp->SetLayer(layer);
    newComp->SetMask(mask);
    newComp->SetPushbackMask(pushbackMask);

    // 4. コンポーネントの置換（Undo/Redo 対応）
    auto oldShared = GetSharedComponent(go, oldComp);
    if (oldShared) {
        auto goShared = go->shared_from_this();
        if (actionManager) {
            actionManager->PushAndExecute(std::make_unique<RemoveComponentCommand>(goShared, oldShared));
            actionManager->PushAndExecute(std::make_unique<AddComponentCommand>(goShared, newComp));
        } else {
            go->RemoveComponent(oldComp);
            go->AddComponent(newComp);
        }
    }
}

bool IsValidPrefabPath(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    std::filesystem::path p(path);
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext != ".json" && ext != ".prefab") {
        return false;
    }
    // 毎フレームの同期ディスクアクセス（exists / is_regular_file）を排除するためのキャッシュ
    static std::unordered_map<std::string, bool> sPathCache;
    static int32_t sLastClearFrame = -1;
    const int32_t currentFrame = ImGui::GetFrameCount();
    if (sLastClearFrame < 0 || (currentFrame - sLastClearFrame) >= 60) {
        sLastClearFrame = currentFrame;
        sPathCache.clear();
    }

    auto it = sPathCache.find(path);
    if (it != sPathCache.end()) {
        return it->second;
    }

    bool exists = std::filesystem::exists(p) && std::filesystem::is_regular_file(p);
    sPathCache[path] = exists;
    return exists;
}

bool DrawOpenPrefabButton(const std::string& prefabPath, const char* label, ImVec2 buttonSize) {
    bool isValid = IsValidPrefabPath(prefabPath);
    if (!isValid) {
        ImGui::BeginDisabled();
    }

    std::string btnText = label ? label : (std::string(ICON_FA_WRENCH " Open##") + prefabPath);
    if (buttonSize.x == 0.0f) {
        buttonSize.x = 65.0f;
    }

    bool clicked = false;
    if (ImGui::Button(btnText.c_str(), buttonSize)) {
        if (auto em = EditorManager::GetInstance()) {
            em->EnterPrefabMode(prefabPath);
            clicked = true;
        }
    }

    if (!isValid) {
        ImGui::EndDisabled();
    } else if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Open in Prefab Edit Mode:\n%s", prefabPath.c_str());
    }

    return clicked;
}

bool DrawPrefabHeaderBanner(const std::string& prefabPath, std::shared_ptr<GameObject> prefabRoot) {
    if (prefabPath.empty()) {
        return false;
    }

    bool clicked = false;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.22f, 0.35f, 0.85f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 6.0f));
    if (ImGui::BeginChild("PrefabHeaderBanner", ImVec2(0, 36.0f), true, ImGuiWindowFlags_NoScrollbar)) {
        std::string prefabStem = std::filesystem::path(prefabPath).stem().string();
        ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s Prefab: %s", ICON_FA_CUBE, prefabStem.c_str());
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Source: %s", prefabPath.c_str());
        }

        const bool canApply = (prefabRoot != nullptr && IsValidPrefabPath(prefabPath));
        const float buttonsTotalWidth = canApply ? 142.0f : 70.0f;
        float rightPos = ImGui::GetWindowContentRegionMax().x - buttonsTotalWidth;
        if (rightPos > ImGui::GetCursorPosX()) {
            ImGui::SameLine(rightPos);
        } else {
            ImGui::SameLine();
        }

        // Applyボタン: シーン上のオーバーライドを元Prefabファイルへ上書き保存してキャッシュをクリア
        if (canApply) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.52f, 0.32f, 0.9f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.66f, 0.40f, 1.0f));
            if (ImGui::Button(ICON_FA_FLOPPY_DISK " Apply##ApplyPrefab", ImVec2(68.0f, 22.0f))) {
                if (prefabRoot->GetComponents().empty() && prefabRoot->GetChildren().empty()) {
                    Log::OutPutLog(std::cerr, "[Prefab] Aborted Apply: prefab root has no components or children.");
                } else {
                    SceneSerializer::SavePrefab(prefabRoot, prefabPath, true);
                    SceneSerializer::ClearCache();
                    Log::OutPutLog(std::cout, "[Prefab] Applied scene overrides to prefab: " + prefabPath);
                }
            }
            ImGui::PopStyleColor(2);
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("現在の変更を元のPrefabファイルへ即上書き反映します:\n%s", prefabPath.c_str());
            }
            ImGui::SameLine();
        }

        if (DrawOpenPrefabButton(prefabPath, ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE " Open", ImVec2(65.0f, 22.0f))) {
            clicked = true;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::Spacing();

    return clicked;
}

bool DrawComponentContextMenu(Component* comp, EditorActionManager* actionManager) {
    if (!comp || !actionManager) {
        return false;
    }

    // コンテキストメニュー内で直接削除するとイテレーションが壊れるため、フラグ経由で遅延実行
    bool pendingRemove = false;
    if (ImGui::BeginPopupContextItem()) {
        if (ImGui::MenuItem("Remove Component")) {
            pendingRemove = true;
        }
        ImGui::EndPopup();
    }

    if (pendingRemove) {
        actionManager->PushAndExecute(std::make_unique<RemoveComponentCommand>(
            comp->GetGameObject()->shared_from_this(), GetSharedComponent(comp->GetGameObject(), comp)));
        return true;
    }
    return false;
}

std::optional<std::string> AcceptDroppedAssetPath(std::initializer_list<const char*> allowedExtensions,
                                                  std::initializer_list<const char*> stripPrefixes) {
    std::optional<std::string> result;
    if (ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(EditorDragDrop::kPayloadAssetPath)) {
            // 拡張子を小文字正規化して許可リストと照合
            std::string droppedPathStr = static_cast<const char*>(payload->Data);
            std::filesystem::path droppedPath(reinterpret_cast<const char8_t*>(droppedPathStr.c_str()));
            std::string ext = droppedPath.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

            bool extMatched = (allowedExtensions.size() == 0);
            for (const char* allowed : allowedExtensions) {
                if (ext == allowed) {
                    extMatched = true;
                    break;
                }
            }

            // 許可された拡張子であればパス区切りを'/'へ統一し、指定プレフィックスを除去して返す
            if (extMatched) {
                std::replace(droppedPathStr.begin(), droppedPathStr.end(), '\\', '/');
                std::string lowerPath = droppedPathStr;
                std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                for (const char* prefix : stripPrefixes) {
                    std::string prefixStr(prefix);
                    if (lowerPath.rfind(prefixStr, 0) == 0) {
                        droppedPathStr = droppedPathStr.substr(prefixStr.size());
                        break;
                    }
                }
                result = std::move(droppedPathStr);
            }
        }
        ImGui::EndDragDropTarget();
    }
    return result;
}

float SnapFloat(float value, float step) {
    if (!std::isfinite(value)) {
        return value;
    }
    if (step > 0.0f && std::isfinite(step)) {
        value = std::round(value / step) * step;
    }
    if (value == 0.0f) {
        return 0.0f; // -0.0f を 0.0f に正規化
    }
    return value;
}

bool DragFloatSnapped(const char* label, float* value, float speed, float minVal, float maxVal, float snapStep,
                      const char* format, ImGuiSliderFlags flags) {
    if (!value) {
        return false;
    }
    bool changed = ImGui::DragFloat(label, value, speed, minVal, maxVal, format, flags);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        float snapped = SnapFloat(*value, snapStep);
        if (minVal < maxVal) {
            snapped = std::clamp(snapped, minVal, maxVal);
        }
        if (snapped != *value) {
            *value = snapped;
            changed = true;
        }
    }
    return changed;
}

bool DragFloat3Snapped(const char* label, float values[3], float speed, float minVal, float maxVal, float snapStep,
                       const char* format, ImGuiSliderFlags flags) {
    if (!values) {
        return false;
    }
    bool changed = ImGui::DragFloat3(label, values, speed, minVal, maxVal, format, flags);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        for (int i = 0; i < 3; ++i) {
            float snapped = SnapFloat(values[i], snapStep);
            if (minVal < maxVal) {
                snapped = std::clamp(snapped, minVal, maxVal);
            }
            if (snapped != values[i]) {
                values[i] = snapped;
                changed = true;
            }
        }
    }
    return changed;
}

} // namespace Irufemi::Editor::UI
#endif // EditorMode
