#ifdef EditorMode
#include "Editor/WaveManagerComponentEditor.h"
#include <cstddef>
#include <cstdint>
#include "Level/WaveManagerComponent.h"
#include "Commands/EditorCommands.h"
#include "Commands/EditorActionManager.h"
#include "UI/ComponentUIHelpers.h"
#include "Core/Utility/JsonUtility.h"
#include <imgui/imgui.h>
#include <string>
#include <algorithm>

namespace {
constexpr size_t kPathBufferSize = 1024;
constexpr float kActionButtonWidth = 150.0f;

constexpr float kTimelineHeight = 100.0f;
constexpr uint32_t kTimelineBgColor = IM_COL32(30, 30, 30, 255);
constexpr uint32_t kTimelineBorderColor = IM_COL32(100, 100, 100, 255);
constexpr float kDefaultMaxDistance = 500.0f;
constexpr float kTimelineDistancePadding = 100.0f;
constexpr float kTimelineGridStep = 100.0f;
constexpr uint32_t kTimelineGridColor = IM_COL32(60, 60, 60, 255);
constexpr size_t kDistLabelBufferSize = 32;
constexpr float kGridLabelOffset = 2.0f;
constexpr uint32_t kTimelineGridTextColor = IM_COL32(150, 150, 150, 255);

constexpr float kNodeHitHalfWidth = 6.0f;
constexpr float kNodeHalfWidth = 5.0f;
constexpr float kNodeHalfHeight = 12.0f;
constexpr uint32_t kDefaultNodeColor = IM_COL32(100, 150, 255, 255);
constexpr uint32_t kBossNodeColor = IM_COL32(255, 50, 50, 255);
constexpr uint32_t kDebrisNodeColor = IM_COL32(50, 200, 50, 255);
constexpr uint32_t kSelectedNodeColor = IM_COL32(255, 200, 0, 255);
constexpr uint32_t kNodeBorderColor = IM_COL32(255, 255, 255, 255);

constexpr uint32_t kPlayheadColor = IM_COL32(255, 0, 0, 255);
constexpr float kPlayheadThickness = 2.0f;

constexpr size_t kEventTypeBufferSize = 64;
constexpr size_t kParamStringBufferSize = 128;

constexpr float kScaleDefault = 1.0f;
constexpr float kScaleDragSpeed = 0.05f;
constexpr float kScaleMin = 0.2f;
constexpr float kScaleMax = 5.0f;

constexpr float kCombatDurationDefault = 7.5f;
constexpr float kCombatDurationDragSpeed = 0.5f;
constexpr float kCombatDurationMin = 1.0f;
constexpr float kCombatDurationMax = 60.0f;

constexpr float kTargetDistanceDefault = 65.0f;
constexpr float kTargetDistanceDragSpeed = 1.0f;
constexpr float kTargetDistanceMin = 10.0f;
constexpr float kTargetDistanceMax = 200.0f;

constexpr float kOffsetDragSpeed = 0.1f;

constexpr int32_t kJsonIndentSpaces = 4;
constexpr size_t kRawJsonBufferSize = 1024;
constexpr float kRawJsonInputHeight = 100.0f;
} // namespace

void WaveManagerComponentEditor::Draw(Irufemi::Component* component, EditorActionManager* actionManager) {
    auto waveManager = dynamic_cast<WaveManagerComponent*>(component);
    if (!waveManager) {
        return;
    }

    auto events = waveManager->GetAllEvents();
    std::weak_ptr<WaveManagerComponent> weakWaveManager = std::dynamic_pointer_cast<WaveManagerComponent>(
        Irufemi::Editor::UI::GetSharedComponent(waveManager->GetGameObject(), waveManager));

    // --- Undo/Redo Setup ---
    auto pushUndo = [&](const std::vector<WaveEventData>& oldData) {
        if (!actionManager) {
            return;
        }
        actionManager->PushAndExecute(std::make_unique<ChangeValueCommand<std::vector<WaveEventData>>>(
            oldData, events, [weakWaveManager](const std::vector<WaveEventData>& val) {
                if (auto wm = weakWaveManager.lock()) {
                    wm->SetAllEvents(val);
                }
            }));
    };

    auto handleItemUndo = [&]() {
        if (ImGui::IsItemActivated()) {
            oldState_ = events;
        }
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            pushUndo(oldState_);
        }
    };
    // -----------------------

    ImGui::Text("Graphical WaveManager Editor");
    ImGui::Separator();

    // レベルデータJSONのパス入力と読み込み・保存ボタンを描画
    std::string path = waveManager->GetLevelDataPath();
    char buffer[kPathBufferSize];
    strncpy_s(buffer, sizeof(buffer), path.c_str(), _TRUNCATE);
    buffer[sizeof(buffer) - 1] = '\0';
    if (ImGui::InputText("Level Data Path", buffer, sizeof(buffer))) {
        waveManager->SetLevelDataPath(buffer);
    }

    if (ImGui::Button("Reload from JSON", ImVec2(kActionButtonWidth, 0))) {
        waveManager->ReloadLevelData();
        events = waveManager->GetAllEvents();
        draggingNodeIndex_ = -1;
        isDraggingModified_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Save to JSON##Top", ImVec2(kActionButtonWidth, 0))) {
        std::sort(events.begin(), events.end(),
                  [](const WaveEventData& a, const WaveEventData& b) { return a.triggerDistance < b.triggerDistance; });
        waveManager->SetAllEvents(events);
        waveManager->SaveLevelData();
    }

    ImGui::Separator();

    int32_t selectedEventIndex = waveManager->GetSelectedEventIndex();

    // Timeline drawing
    ImGui::Text("Event Timeline (Distance)");
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    size.y = kTimelineHeight;
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    // Background
    drawList->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), kTimelineBgColor);
    drawList->AddRect(p, ImVec2(p.x + size.x, p.y + size.y), kTimelineBorderColor);

    // 全イベントの最大距離に合わせてタイムラインの横幅スケールを算出
    float maxDist = kDefaultMaxDistance;
    for (const auto& ev : events) {
        if (ev.triggerDistance > maxDist) {
            maxDist = ev.triggerDistance + kTimelineDistancePadding;
        }
    }
    const bool hasValidTimelineWidth = (size.x > 1.0f && maxDist > 0.0f);
    float scale = hasValidTimelineWidth ? (size.x / maxDist) : 0.0f;

    // Grid lines
    for (float d = 0; d <= maxDist; d += kTimelineGridStep) {
        float dx = p.x + d * scale;
        drawList->AddLine(ImVec2(dx, p.y), ImVec2(dx, p.y + size.y), kTimelineGridColor);

        char distLabel[kDistLabelBufferSize];
        snprintf(distLabel, sizeof(distLabel), "%.0f", d);
        drawList->AddText(ImVec2(dx + kGridLabelOffset, p.y + kGridLabelOffset), kTimelineGridTextColor, distLabel);
    }

    // Capture input for timeline
    ImGui::InvisibleButton("timeline_bg", size);
    bool isTimelineHovered = ImGui::IsItemHovered();
    bool isTimelineActive = ImGui::IsItemActive();
    ImVec2 mousePos = ImGui::GetIO().MousePos;

    // 左クリック時: ノードにヒットすれば選択＆ドラッグ開始、空白ならプレビュー距離を移動
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && isTimelineHovered && hasValidTimelineWidth) {
        oldState_ = events; // Capture state before dragging
        isDraggingModified_ = false;
        int32_t hitIndex = -1;
        // Search backwards to hit topmost (if overlapped)
        for (int32_t i = (int32_t)events.size() - 1; i >= 0; --i) {
            float x = p.x + events[i].triggerDistance * scale;
            if (mousePos.x >= x - kNodeHitHalfWidth && mousePos.x <= x + kNodeHitHalfWidth && mousePos.y >= p.y &&
                mousePos.y <= p.y + kTimelineHeight) {
                hitIndex = i;
                break;
            }
        }
        if (hitIndex != -1) {
            selectedEventIndex = hitIndex;
            draggingNodeIndex_ = hitIndex;
            waveManager->SetSelectedEventIndex(hitIndex);
        } else {
            float newDist = (mousePos.x - p.x) / scale;
            waveManager->SetEditorPreviewDistance((std::max)(0.0f, newDist));
            selectedEventIndex = -1;
            waveManager->SetSelectedEventIndex(-1);
        }
    }

    // ドラッグ中: 選択ノードのトリガー距離を移動、またはタイムライン上でプレビュー距離をスクラブ
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) && hasValidTimelineWidth) {
        if (draggingNodeIndex_ != -1 && draggingNodeIndex_ < events.size()) {
            if (ImGui::GetIO().MouseDelta.x != 0.0f) {
                events[draggingNodeIndex_].triggerDistance += ImGui::GetIO().MouseDelta.x / scale;
                if (events[draggingNodeIndex_].triggerDistance < 0) {
                    events[draggingNodeIndex_].triggerDistance = 0.0f;
                }
                isDraggingModified_ = true;
            }
        } else if (isTimelineActive) {
            float newDist = (mousePos.x - p.x) / scale;
            waveManager->SetEditorPreviewDistance((std::max)(0.0f, newDist));
        }
    }

    // マウスリリース時: ノード移動が発生していればUndo履歴へ確定
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (draggingNodeIndex_ != -1 && isDraggingModified_) {
            pushUndo(oldState_);
        }
        draggingNodeIndex_ = -1;
        isDraggingModified_ = false;
    }

    // Draw Event Nodes
    for (int32_t i = 0; i < (int32_t)events.size(); ++i) {
        float x = p.x + events[i].triggerDistance * scale;
        float yCenter = p.y + kTimelineHeight / 2.0f;
        ImVec2 nodeMin(x - kNodeHalfWidth, yCenter - kNodeHalfHeight);
        ImVec2 nodeMax(x + kNodeHalfWidth, yCenter + kNodeHalfHeight);

        uint32_t color = kDefaultNodeColor;
        if (events[i].eventType == "SpawnBoss") {
            color = kBossNodeColor;
        }
        if (events[i].eventType == "SpawnDebris") {
            color = kDebrisNodeColor;
        }
        if (i == selectedEventIndex) {
            color = kSelectedNodeColor;
        }

        drawList->AddRectFilled(nodeMin, nodeMax, color);
        drawList->AddRect(nodeMin, nodeMax, kNodeBorderColor);
    }

    // Draw Playhead
    float previewDist = waveManager->GetEditorPreviewDistance();
    float phX = p.x + previewDist * scale;
    drawList->AddLine(ImVec2(phX, p.y), ImVec2(phX, p.y + size.y), kPlayheadColor, kPlayheadThickness);

    ImGui::Text("Preview Distance: %.1f", previewDist);

    ImGui::Spacing();

    // Tool buttons
    if (ImGui::Button("Add Event")) {
        auto preEdit = events;
        WaveEventData newEvent;
        newEvent.triggerDistance = waveManager->GetEditorPreviewDistance();
        newEvent.eventType = "SpawnEnemy";
        events.push_back(newEvent);
        selectedEventIndex = (int32_t)events.size() - 1;
        waveManager->SetSelectedEventIndex(selectedEventIndex);
        pushUndo(preEdit);
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete Selected") && selectedEventIndex >= 0 && selectedEventIndex < events.size()) {
        auto preEdit = events;
        events.erase(events.begin() + selectedEventIndex);
        selectedEventIndex = -1;
        waveManager->SetSelectedEventIndex(-1);
        pushUndo(preEdit);
    }
    ImGui::SameLine();
    if (ImGui::Button("Save to JSON##Bottom")) {
        // 距離でソートしてから反映・保存する
        std::sort(events.begin(), events.end(),
                  [](const WaveEventData& a, const WaveEventData& b) { return a.triggerDistance < b.triggerDistance; });
        waveManager->SetAllEvents(events);
        waveManager->SaveLevelData();
    }

    // Event Properties Editor
    if (selectedEventIndex >= 0 && selectedEventIndex < events.size()) {
        ImGui::Separator();
        ImGui::Text("Event Properties (Index: %d)", selectedEventIndex);
        auto& ev = events[selectedEventIndex];

        ImGui::InputFloat("Trigger Distance", &ev.triggerDistance);
        handleItemUndo();

        char typeBuf[kEventTypeBufferSize];
        strncpy_s(typeBuf, sizeof(typeBuf), ev.eventType.c_str(), _TRUNCATE);
        typeBuf[sizeof(typeBuf) - 1] = '\0';
        if (ImGui::InputText("Event Type", typeBuf, sizeof(typeBuf))) {
            ev.eventType = typeBuf;
        }
        handleItemUndo();

        ImGui::Text("Parameters (JSON):");

        // 文字列・整数・浮動小数の各JSONパラメータをUndo対応で編集・追加・削除するヘルパー
        auto editStringParam = [&](const char* key) {
            bool hasKey = ev.parameters.contains(key);
            std::string val = (hasKey && ev.parameters[key].is_string()) ? ev.parameters[key].get<std::string>() : "";
            char buf[kParamStringBufferSize];
            strncpy_s(buf, sizeof(buf), val.c_str(), _TRUNCATE);

            if (ImGui::InputText(key, buf, sizeof(buf))) {
                ev.parameters[key] = std::string(buf);
            }
            handleItemUndo();
            ImGui::SameLine();
            if (hasKey) {
                if (ImGui::Button((std::string("Remove##") + key).c_str())) {
                    auto preEdit = events;
                    ev.parameters.erase(key);
                    pushUndo(preEdit);
                }
            } else {
                if (ImGui::Button((std::string("Add##") + key).c_str())) {
                    auto preEdit = events;
                    ev.parameters[key] = "";
                    pushUndo(preEdit);
                }
            }
        };

        auto editIntParam = [&](const char* key) {
            bool hasKey = ev.parameters.contains(key);
            int32_t val = (hasKey && ev.parameters[key].is_number_integer()) ? ev.parameters[key].get<int32_t>() : 0;
            if (ImGui::InputInt(key, &val)) {
                ev.parameters[key] = val;
            }
            handleItemUndo();
            ImGui::SameLine();
            if (hasKey) {
                if (ImGui::Button((std::string("Remove##") + key).c_str())) {
                    auto preEdit = events;
                    ev.parameters.erase(key);
                    pushUndo(preEdit);
                }
            } else {
                if (ImGui::Button((std::string("Add##") + key).c_str())) {
                    auto preEdit = events;
                    ev.parameters[key] = 0;
                    pushUndo(preEdit);
                }
            }
        };

        auto editFloatParam = [&](const char* key, float defaultVal, float speed, float minVal, float maxVal) {
            bool hasKey = ev.parameters.contains(key);
            float val = (hasKey && ev.parameters[key].is_number()) ? ev.parameters[key].get<float>() : defaultVal;
            if (ImGui::DragFloat(key, &val, speed, minVal, maxVal, "%.2f")) {
                ev.parameters[key] = val;
            }
            handleItemUndo();
            ImGui::SameLine();
            if (hasKey) {
                if (ImGui::Button((std::string("Remove##") + key).c_str())) {
                    auto preEdit = events;
                    ev.parameters.erase(key);
                    pushUndo(preEdit);
                }
            } else {
                if (ImGui::Button((std::string("Add##") + key).c_str())) {
                    auto preEdit = events;
                    ev.parameters[key] = defaultVal;
                    pushUndo(preEdit);
                }
            }
        };

        editStringParam("WaveId");
        editStringParam("BossID");
        editStringParam("Formation");
        editIntParam("Count");
        editFloatParam("Scale", kScaleDefault, kScaleDragSpeed, kScaleMin, kScaleMax);
        editFloatParam("CombatDuration", kCombatDurationDefault, kCombatDurationDragSpeed, kCombatDurationMin,
                       kCombatDurationMax);
        editFloatParam("TargetDistance", kTargetDistanceDefault, kTargetDistanceDragSpeed, kTargetDistanceMin,
                       kTargetDistanceMax);

        // レールからの3軸オフセット（OffsetFromRail）の編集・追加・削除
        bool hasOffset = ev.parameters.contains("OffsetFromRail") && ev.parameters["OffsetFromRail"].is_object();
        if (hasOffset) {
            float offset[3] = {0, 0, 0};
            auto& jOffset = ev.parameters["OffsetFromRail"];
            if (jOffset.contains("x") && jOffset["x"].is_number()) {
                offset[0] = jOffset["x"].get<float>();
            }
            if (jOffset.contains("y") && jOffset["y"].is_number()) {
                offset[1] = jOffset["y"].get<float>();
            }
            if (jOffset.contains("z") && jOffset["z"].is_number()) {
                offset[2] = jOffset["z"].get<float>();
            }

            if (ImGui::DragFloat3("OffsetFromRail", offset, kOffsetDragSpeed)) {
                jOffset["x"] = offset[0];
                jOffset["y"] = offset[1];
                jOffset["z"] = offset[2];
            }
            handleItemUndo();
            ImGui::SameLine();
            if (ImGui::Button("Remove Offset")) {
                auto preEdit = events;
                ev.parameters.erase("OffsetFromRail");
                pushUndo(preEdit);
            }
        } else {
            if (ImGui::Button("Add OffsetFromRail")) {
                auto preEdit = events;
                ev.parameters["OffsetFromRail"] = {{"x", 0.0f}, {"y", 0.0f}, {"z", 0.0f}};
                pushUndo(preEdit);
            }
        }

        // 任意のパラメータを直接編集するための生JSONテキスト欄（パース失敗時は無視）
        ImGui::Spacing();
        ImGui::Text("Raw JSON:");
        std::string rawJson = Irufemi::JsonUtility::Dump(ev.parameters, kJsonIndentSpaces);
        char jsonBuf[kRawJsonBufferSize];
        strncpy_s(jsonBuf, sizeof(jsonBuf), rawJson.c_str(), _TRUNCATE);
        if (ImGui::InputTextMultiline("##RawJson", jsonBuf, sizeof(jsonBuf), ImVec2(-1, kRawJsonInputHeight))) {
            try {
                ev.parameters = nlohmann::json::parse(jsonBuf);
            } catch (...) {
            }
        }
        handleItemUndo();
    }

    waveManager->SetAllEvents(events);
}
#endif
