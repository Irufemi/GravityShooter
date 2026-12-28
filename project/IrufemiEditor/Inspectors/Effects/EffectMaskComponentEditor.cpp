#include "Inspectors/Effects/EffectMaskComponentEditor.h"
#include <cstdint>

#ifdef EditorMode
#include <imgui/imgui.h>
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Renderer/PostProcess/PostProcessDefinitions.h"
#include "Commands/EditorActionManager.h"
#include "Commands/EditorCommands.h"
#include "UI/ComponentUIHelpers.h"

using namespace Irufemi;

void EffectMaskComponentEditor::Draw(Component* component, EditorActionManager* actionManager) {
    auto* maskComp = static_cast<EffectMaskComponent*>(component);
    if (!maskComp) {
        return;
    }

    // コンポーネントヘッダーと右クリックコンテキストメニューを描画（削除時は即終了）
    bool headerOpen = ImGui::TreeNodeEx("EffectMask", ImGuiTreeNodeFlags_DefaultOpen);

    if (ComponentUIHelpers::DrawComponentContextMenu(component, actionManager)) {
        if (headerOpen) {
            ImGui::TreePop();
        }
        return;
    }

    if (headerOpen) {
        if (ComponentUIHelpers::BeginPropertyTable("EffectMaskTable")) {
            // ポストプロセス除外マスクの有効/無効チェックボックス
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Enable Mask", "Protects the object from post-process effects.");
            ImGui::TableSetColumnIndex(1);

            bool enable = maskComp->GetEnableEffectMask();
            if (ImGui::Checkbox("##EnableEffectMask", &enable)) {
                if (actionManager) {
                    actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<bool>>(
                        maskComp->GetEnableEffectMask(), enable,
                        [maskComp](const bool& val) { maskComp->SetEnableEffectMask(val); }));
                } else {
                    maskComp->SetEnableEffectMask(enable);
                }
            }

            // 個別適用するカスタムエフェクト種別の選択（定義マクロから表示名配列を展開）
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Custom Effect", "Type of individual effect to apply");
            ImGui::TableSetColumnIndex(1);

#define IRUFEMI_GEN_EFFECT_NAME(ModeName, StructType, PassType, DefaultLayer, DisplayName) DisplayName,
            static constexpr const char* effectTypes[] = {IRUFEMI_POSTPROCESS_EFFECT_LIST(IRUFEMI_GEN_EFFECT_NAME)};
#undef IRUFEMI_GEN_EFFECT_NAME

            int32_t type = maskComp->GetCustomEffectType();
            if (ImGui::Combo("##CustomEffectType", &type, effectTypes, IM_ARRAYSIZE(effectTypes))) {
                if (actionManager) {
                    actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<int32_t>>(
                        maskComp->GetCustomEffectType(), type,
                        [maskComp](const int32_t& val) { maskComp->SetCustomEffectType(val); }));
                } else {
                    maskComp->SetCustomEffectType(type);
                }
            }

            // 選択中のエフェクト種別に応じた詳細パラメータUIを出し分け、ドラッグ開始時の値をUndo用に記録
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Effect Params", "Detailed parameters");
            ImGui::TableSetColumnIndex(1);

            auto params = maskComp->GetCustomParams();
            static PostProcessManager::CustomEffectParams startParams;
            static bool isDragging = false;
            bool changed = false;

            auto checkActive = [&]() {
                if (ImGui::IsItemActivated()) {
                    startParams = maskComp->GetCustomParams();
                    isDragging = true;
                }
            };

            if (type == static_cast<int32_t>(PostProcessMode::Dissolve)) {
                if (ImGui::ColorEdit4("Edge Color", &params.color1.x)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::ColorEdit4("Bg Color", &params.color2.x)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Threshold", &params.param1, 0.01f, 0.0f, 1.0f)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Edge Range", &params.param2, 0.001f, 0.0f, 1.0f)) {
                    changed = true;
                }
                checkActive();
                int32_t noiseType = static_cast<int32_t>(params.param3);
                if (ImGui::Combo("Noise Type", &noiseType, "Type 0\0Type 1\0")) {
                    params.param3 = static_cast<float>(noiseType);
                    changed = true;
                }
                checkActive();
            } else if (type == static_cast<int32_t>(PostProcessMode::Glitch)) {
                if (ImGui::DragFloat("Intensity", &params.param1, 0.01f, 0.0f, 10.0f)) {
                    changed = true;
                }
                checkActive();
            } else if (type == static_cast<int32_t>(PostProcessMode::Slide)) {
                if (ImGui::ColorEdit4("Color", &params.color1.x)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Threshold", &params.param1, 0.01f, 0.0f, 1.0f)) {
                    changed = true;
                }
                checkActive();
            } else if (type == static_cast<int32_t>(PostProcessMode::Fade)) {
                if (ImGui::ColorEdit4("Color", &params.color1.x)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Intensity", &params.param1, 0.01f, 0.0f, 1.0f)) {
                    changed = true;
                }
                checkActive();
            } else if (type == static_cast<int32_t>(PostProcessMode::Vignette)) {
                if (ImGui::ColorEdit4("Color", &params.color1.x)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Radius", &params.param1, 0.01f, 0.0f, 2.0f)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Softness", &params.param2, 0.01f, 0.0f, 2.0f)) {
                    changed = true;
                }
                checkActive();
            } else if (type == static_cast<int32_t>(PostProcessMode::DepthBasedOutline) ||
                       type == static_cast<int32_t>(PostProcessMode::LuminanceBasedOutline)) {
                if (ImGui::ColorEdit4("Color", &params.color1.x)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Weight", &params.param1, 0.01f, 0.0f, 10.0f)) {
                    changed = true;
                }
                checkActive();
            } else if (type > 0) { // Fallback for other effects
                if (ImGui::DragFloat("Param 1", &params.param1, 0.01f, 0.0f, 10.0f)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::DragFloat("Param 2", &params.param2, 0.01f, 0.0f, 10.0f)) {
                    changed = true;
                }
                checkActive();
                if (ImGui::ColorEdit4("Color 1", &params.color1.x)) {
                    changed = true;
                }
                checkActive();
            }

            if (changed) {
                maskComp->EditCustomParams() = params;
            }

            // 編集確定時にドラッグ開始前との差分をUndo履歴へ登録
            if (ImGui::IsItemDeactivatedAfterEdit() || (isDragging && !ImGui::IsAnyItemActive())) {
                if (isDragging) {
                    if (actionManager) {
                        actionManager->PushAndExecute(
                            std::make_unique<ChangeValueCommand<PostProcessManager::CustomEffectParams>>(
                                startParams, maskComp->GetCustomParams(),
                                [maskComp](const PostProcessManager::CustomEffectParams& val) {
                                    maskComp->EditCustomParams() = val;
                                }));
                    }
                    isDragging = false;
                }
            }

            ComponentUIHelpers::EndPropertyTable();
        }
        ImGui::TreePop();
    }
}
#endif // EditorMode
