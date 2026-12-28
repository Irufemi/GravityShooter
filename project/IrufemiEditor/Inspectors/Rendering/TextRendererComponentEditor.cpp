#include "Inspectors/Rendering/TextRendererComponentEditor.h"
#include <cstdint>

#ifdef EditorMode
#include <imgui/imgui.h>
#include "UI/ComponentUIHelpers.h"
#include "Framework/Component/Renderer/TextRendererComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Commands/EditorActionManager.h"
#include "Commands/EditorCommands.h"
#include "Renderer/Font/FontManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/StringUtility.h"

using namespace Irufemi;

void TextRendererComponentEditor::Draw(Component* component, EditorActionManager* actionManager) {
    auto* comp = static_cast<TextRendererComponent*>(component);
    if (!comp) {
        return;
    }
    // コンポーネントヘッダーと右クリックコンテキストメニューを描画
    bool headerOpen = ImGui::TreeNodeEx("TextRenderer", ImGuiTreeNodeFlags_DefaultOpen);

    if (ComponentUIHelpers::DrawComponentContextMenu(comp, actionManager)) {
        if (headerOpen) {
            ImGui::TreePop();
        }
        return;
    }

    if (headerOpen) {
        // Undo/Redo実行時に破棄済みオブジェクトへアクセスしないようweak_ptr経由で安全に操作するヘルパー
        std::weak_ptr<GameObject> weakOwner =
            comp->GetGameObject() ? comp->GetGameObject()->weak_from_this() : std::weak_ptr<GameObject>{};
        auto withComp = [weakOwner](auto&& fn) {
            if (auto owner = weakOwner.lock(); owner && !owner->IsDestroyed()) {
                if (auto* target = owner->GetComponent<TextRendererComponent>()) {
                    fn(target);
                }
            }
        };

        if (ComponentUIHelpers::BeginPropertyTable("TextRendererTable")) {
            // Text (UTF-8)
            std::string utf8Text = ConvertString(comp->GetText());
            char textBuffer[256];
            strncpy_s(textBuffer, sizeof(textBuffer), utf8Text.c_str(), _TRUNCATE);
            static std::string startText;
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Text");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::InputText("##Text", textBuffer, sizeof(textBuffer))) {
                comp->SetText(ConvertString(std::string(textBuffer)));
            }
            ImGui::PopItemWidth();
            if (ImGui::IsItemActivated()) {
                startText = utf8Text;
            }
            if (ImGui::IsItemDeactivatedAfterEdit() && actionManager) {
                std::string endText = textBuffer;
                actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::string>>(
                    startText, endText, [withComp](const std::string& v) {
                        withComp([&](TextRendererComponent* c) { c->SetText(ConvertString(v)); });
                    }));
            }
            ComponentUIHelpers::DrawPropertyResetButton("##TextReset", !utf8Text.empty(), [&]() {
                std::string oldT = utf8Text;
                ComponentUIHelpers::PushInstantUndo(
                    actionManager, oldT, std::string(""),
                    std::function<void(const std::string&)>([withComp](const std::string& v) {
                        withComp([&](TextRendererComponent* c) { c->SetText(ConvertString(v)); });
                    }));
            });

            // FontManagerからロード済みフォント一覧を取得して選択（未取得時は手入力にフォールバック）
            std::string fontId = comp->GetFontId();
            FontManager* fm = nullptr;
            if (auto* textObj = comp->GetTextObject()) {
                fm = textObj->GetFontManagerInstance();
            }
            if (!fm) {
                if (auto* engine = comp->GetEngine()) {
                    fm = engine->GetFontManager();
                }
            }
            if (fm) {
                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Font ID");
                ImGui::TableSetColumnIndex(1);
                auto fontIds = fm->GetLoadedFontIds();
                int32_t currentIndex = 0;
                for (int32_t i = 0; i < (int32_t)fontIds.size(); ++i) {
                    if (fontIds[i] == fontId) {
                        currentIndex = i;
                        break;
                    }
                }
                const char* currentPreview = fontIds.empty() ? "" : fontIds[currentIndex].c_str();
                ImGui::PushItemWidth(-1);
                if (ImGui::BeginCombo("##Font ID", currentPreview)) {
                    for (int32_t i = 0; i < fontIds.size(); ++i) {
                        bool isSelected = (currentIndex == i);
                        if (ImGui::Selectable(fontIds[i].c_str(), isSelected)) {
                            std::string oldFontId = comp->GetFontId();
                            std::string newFontId = fontIds[i];
                            ComponentUIHelpers::PushInstantUndo(
                                actionManager, oldFontId, newFontId,
                                std::function<void(const std::string&)>([withComp](const std::string& v) {
                                    withComp([&](TextRendererComponent* c) { c->SetFontId(v); });
                                }));
                        }
                        if (isSelected) {
                            ImGui::SetItemDefaultFocus();
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::PopItemWidth();
                ComponentUIHelpers::DrawPropertyResetButton(
                    "##FontReset", !fontId.empty() && fontId != "default", [&]() {
                        std::string oldF = comp->GetFontId();
                        ComponentUIHelpers::PushInstantUndo(
                            actionManager, oldF, std::string("default"),
                            std::function<void(const std::string&)>([withComp](const std::string& v) {
                                withComp([&](TextRendererComponent* c) { c->SetFontId(v); });
                            }));
                    });
            } else {
                char fontBuffer[128];
                strncpy_s(fontBuffer, sizeof(fontBuffer), fontId.c_str(), _TRUNCATE);
                static std::string startFont;
                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Font ID");
                ImGui::TableSetColumnIndex(1);
                ImGui::PushItemWidth(-1);
                if (ImGui::InputText("##Font ID", fontBuffer, sizeof(fontBuffer))) {
                    comp->SetFontId(fontBuffer);
                }
                ImGui::PopItemWidth();
                if (ImGui::IsItemActivated()) {
                    startFont = fontId;
                }
                if (ImGui::IsItemDeactivatedAfterEdit() && actionManager) {
                    std::string endFont = fontBuffer;
                    actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::string>>(
                        startFont, endFont, [withComp](const std::string& v) {
                            withComp([&](TextRendererComponent* c) { c->SetFontId(v); });
                        }));
                }
                ComponentUIHelpers::DrawPropertyResetButton(
                    "##FontReset2", !fontId.empty() && fontId != "default", [&]() {
                        std::string oldF = comp->GetFontId();
                        ComponentUIHelpers::PushInstantUndo(
                            actionManager, oldF, std::string("default"),
                            std::function<void(const std::string&)>([withComp](const std::string& v) {
                                withComp([&](TextRendererComponent* c) { c->SetFontId(v); });
                            }));
                    });
            }

            // Alignment
            TextAlignment align = comp->GetAlignment();
            const char* alignments[] = {"Left", "Center", "Right"};
            const int32_t alignIndex = static_cast<int32_t>(align);
            const char* alignPreview = (alignIndex >= 0 && alignIndex < 3) ? alignments[alignIndex] : alignments[0];
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Alignment");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::BeginCombo("##Alignment", alignPreview)) {
                for (int32_t i = 0; i < 3; ++i) {
                    bool isSelected = (static_cast<int32_t>(align) == i);
                    if (ImGui::Selectable(alignments[i], isSelected)) {
                        TextAlignment oldAlign = comp->GetAlignment();
                        TextAlignment newAlign = static_cast<TextAlignment>(i);
                        ComponentUIHelpers::PushInstantUndo(
                            actionManager, oldAlign, newAlign,
                            std::function<void(const TextAlignment&)>([withComp](const TextAlignment& v) {
                                withComp([&](TextRendererComponent* c) { c->SetAlignment(v); });
                            }));
                    }
                    if (isSelected) {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::DrawPropertyResetButton("##AlignReset", align != TextAlignment::Left, [&]() {
                TextAlignment oldA = comp->GetAlignment();
                ComponentUIHelpers::PushInstantUndo(
                    actionManager, oldA, TextAlignment::Left,
                    std::function<void(const TextAlignment&)>([withComp](const TextAlignment& v) {
                        withComp([&](TextRendererComponent* c) { c->SetAlignment(v); });
                    }));
            });

            // Base Scale
            float scale = comp->GetBaseScale();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Base Scale");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##Base Scale", &scale, 0.1f, 0.1f, 1000.0f)) {
                comp->SetBaseScale(scale);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &scale, [withComp](float v) {
                withComp([&](TextRendererComponent* c) { c->SetBaseScale(v); });
            });
            ComponentUIHelpers::DrawPropertyResetButton("##ScaleReset", scale != 100.0f, [&]() {
                float oldS = comp->GetBaseScale();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldS, 100.0f, [withComp](float v) {
                    withComp([&](TextRendererComponent* c) { c->SetBaseScale(v); });
                });
            });

            // Color
            Irufemi::Vector4 color = comp->GetColor();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Color");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::ColorEdit4("##Color", &color.x)) {
                comp->SetColor(color);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(
                actionManager, &color,
                std::function<void(const Irufemi::Vector4&)>([withComp](const Irufemi::Vector4& v) {
                    withComp([&](TextRendererComponent* c) { c->SetColor(v); });
                }));
            ComponentUIHelpers::DrawPropertyResetButton(
                "##ColorReset", color.x != 1.0f || color.y != 1.0f || color.z != 1.0f || color.w != 1.0f, [&]() {
                    Irufemi::Vector4 oldC = comp->GetColor();
                    ComponentUIHelpers::PushInstantUndo(
                        actionManager, oldC, Irufemi::Vector4{1, 1, 1, 1},
                        std::function<void(const Irufemi::Vector4&)>([withComp](const Irufemi::Vector4& v) {
                            withComp([&](TextRendererComponent* c) { c->SetColor(v); });
                        }));
                });

            // TopMost
            bool isTopMost = comp->IsTopMost();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("TopMost");
            ImGui::TableSetColumnIndex(1);
            if (ImGui::Checkbox("##TopMost", &isTopMost)) {
                ComponentUIHelpers::PushInstantUndo(actionManager, comp->IsTopMost(), isTopMost, [withComp](bool v) {
                    withComp([&](TextRendererComponent* c) { c->SetTopMost(v); });
                });
            }
            ComponentUIHelpers::DrawPropertyResetButton("##TopMostReset", isTopMost, [&]() {
                bool oldTopMost = comp->IsTopMost();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldTopMost, false, [withComp](bool v) {
                    withComp([&](TextRendererComponent* c) { c->SetTopMost(v); });
                });
            });

            ComponentUIHelpers::EndPropertyTable();
        }

        ImGui::TreePop();
    }
}
#endif // EditorMode
