#include "Inspectors/Rendering/MeshRendererComponentEditor.h"

#ifdef EditorMode
#include <imgui/imgui.h>
#include <filesystem>
#include "UI/ComponentUIHelpers.h"
#include "Framework/Component/Renderer/MeshRendererComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Commands/EditorActionManager.h"
#include "Commands/EditorCommands.h"
#include "UI/EditorDragDrop.h"
#include "Core/System/IrufemiEngine.h"
#include "Resource/Model/ModelManager.h"

using namespace Irufemi;

void MeshRendererComponentEditor::Draw(Component* component, EditorActionManager* actionManager) {
    auto* comp = static_cast<MeshRendererComponent*>(component);
    // コンポーネントヘッダーと右クリックメニューを描画（削除された場合は即終了）
    bool headerOpen = ImGui::TreeNodeEx("MeshRenderer", ImGuiTreeNodeFlags_DefaultOpen);

    if (ComponentUIHelpers::DrawComponentContextMenu(comp, actionManager)) {
        if (headerOpen) {
            ImGui::TreePop();
        }
        return;
    }

    if (headerOpen) {
        if (ComponentUIHelpers::BeginPropertyTable("MeshRendererTable")) {
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Model", "Drag & Drop model file from Project Browser");

            ImGui::TableSetColumnIndex(1);
            IrufemiEngine* engine = nullptr;
            if (comp->GetGameObject() && comp->GetGameObject()->GetScene()) {
                engine = comp->GetGameObject()->GetScene()->GetEngine();
            }

            // ModelManagerから利用可能なモデル一覧を取得し、リフレッシュボタン付きコンボボックスを描画
            if (engine && engine->GetObjModelManager()) {
                ModelManager* modelManager = engine->GetObjModelManager();
                std::vector<std::string> availableModels = modelManager->GetAvailableModels();

                // 現在設定中のモデルが一覧に未登録でも表示が欠けないよう末尾へ補完
                if (std::find(availableModels.begin(), availableModels.end(), comp->GetModelName()) ==
                    availableModels.end()) {
                    availableModels.push_back(comp->GetModelName());
                }

                ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4, 4));
                if (ImGui::Button("Refresh")) {
                    modelManager->RefreshAvailableModels();
                    availableModels = modelManager->GetAvailableModels();
                    if (std::find(availableModels.begin(), availableModels.end(), comp->GetModelName()) ==
                        availableModels.end()) {
                        availableModels.push_back(comp->GetModelName());
                    }
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##ModelCombo", comp->GetModelName().c_str())) {
                    for (const auto& key : availableModels) {
                        bool isSelected = (comp->GetModelName() == key);
                        if (ImGui::Selectable(key.c_str(), isSelected)) {
                            std::string oldModel = comp->GetModelName();
                            std::string newModel = key;
                            ComponentUIHelpers::PushInstantUndo(
                                actionManager, oldModel, newModel,
                                std::function<void(const std::string&)>(
                                    [comp](const std::string& v) { comp->LoadModel(v); }));
                        }
                        if (isSelected) {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::PopStyleVar();
            } else {
                ImGui::Text("%s", comp->GetModelName().c_str());
            }

            // プロジェクトブラウザからのモデルアセットのドラッグ＆ドロップを受け入れ
            if (auto newModelName = ComponentUIHelpers::AcceptDroppedAssetPath({".obj", ".gltf", ".fbx", ".glb"},
                                                                               {"resources/model/"})) {
                std::string oldModel = comp->GetModelName();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldModel, *newModelName,
                                                    [comp](const std::string& v) { comp->LoadModel(v); });
            }

            ComponentUIHelpers::DrawPropertyResetButton("##ModelReset", !comp->GetModelName().empty(), [&]() {
                std::string oldModel = comp->GetModelName();
                ComponentUIHelpers::PushInstantUndo(
                    actionManager, oldModel, std::string(""),
                    std::function<void(const std::string&)>([comp](const std::string& v) { comp->LoadModel(v); }));
            });

            ComponentUIHelpers::EndPropertyTable();
        }
        ImGui::TreePop();
    }
}
#endif // EditorMode
