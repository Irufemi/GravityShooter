#ifdef EditorMode
#include "Editor/GravityPlayerComponentEditor.h"
#include <cstdint>
#include "Player/GravityPlayerComponent.h"
#include "Core/Utility/JsonUtility.h"
#include "UI/ComponentUIHelpers.h"
#include <imgui/imgui.h>
#include <cstddef>
#include <string>

namespace {

constexpr size_t kPathBufferSize = 256;
constexpr int32_t kJsonIndent = 4;
const ImVec4 kErrorTextColor = ImVec4(1.0f, 0.0f, 0.0f, 1.0f);

constexpr int32_t kDefaultMaxHp = 100;
constexpr int32_t kMinMaxHp = 1;
constexpr int32_t kMaxMaxHp = 10000;

constexpr int32_t kDefaultMaxOrbitCount = 5;
constexpr int32_t kMinMaxOrbitCount = 1;
constexpr int32_t kMaxMaxOrbitCount = 50;

constexpr float kDefaultPullRadius = 100.0f;
constexpr float kMinPullRadius = 1.0f;
constexpr float kMaxPullRadius = 1000.0f;

constexpr float kDefaultThrowInterval = 0.15f;
constexpr float kThrowIntervalDragSpeed = 0.01f;
constexpr float kMinThrowInterval = 0.01f;
constexpr float kMaxThrowInterval = 5.0f;

constexpr float kDefaultOrbitRadiusMin = 2.0f;
constexpr float kDefaultOrbitRadiusMax = 4.0f;
constexpr float kOrbitRadiusDragSpeed = 0.1f;
constexpr float kMinOrbitRadius = 0.1f;
constexpr float kMaxOrbitRadius = 20.0f;

} // namespace

void GravityPlayerComponentEditor::Draw(Irufemi::Component* component, EditorActionManager* /*actionManager*/) {
    auto comp = dynamic_cast<GravityPlayerComponent*>(component);
    if (!comp) {
        return;
    }

    ImGui::Text("Gravity Player Settings");
    ImGui::Separator();

    // ステータスJSONパスの編集欄を描画
    std::string path = comp->GetStatusDataPath();
    char buffer[kPathBufferSize];
    strncpy_s(buffer, sizeof(buffer), path.c_str(), _TRUNCATE);
    buffer[sizeof(buffer) - 1] = '\0';

    if (ImGui::InputText("Status Data Path", buffer, sizeof(buffer))) {
        comp->SetStatusDataPath(buffer);
    }

    // パス変更時はキャッシュを破棄して次回フレームで再読み込みさせる
    if (path != cachedPath_) {
        cachedPath_ = path;
        isJsonLoaded_ = false;
    }

    if (ImGui::Button("Reload JSON", ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
        isJsonLoaded_ = false;
        comp->LoadStatusFromJson();
    }
    ImGui::Spacing();

    // JSONファイルから直接ロードして編集・保存する
    if (!cachedPath_.empty()) {
        if (!isJsonLoaded_) {
            isJsonLoaded_ = Irufemi::JsonUtility::LoadFromFile(cachedPath_, cachedJson_);
        }

        if (isJsonLoaded_) {
            bool needSave = false;
            if (ImGui::Button("Save JSON", ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
                needSave = true;
            }

            // HP・オービット数・引き寄せ範囲・投擲間隔・公転半径を編集
            if (ImGui::TreeNodeEx("Gameplay Data (Saved in JSON)", ImGuiTreeNodeFlags_DefaultOpen)) {

                int32_t maxHp = cachedJson_.value("maxHp", kDefaultMaxHp);
                if (ImGui::DragInt("Max HP", &maxHp, 1, kMinMaxHp, kMaxMaxHp)) {
                    cachedJson_["maxHp"] = maxHp;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                int32_t maxOrbitCount = cachedJson_.value("maxOrbitCount", kDefaultMaxOrbitCount);
                if (ImGui::DragInt("Max Orbit Count", &maxOrbitCount, 1, kMinMaxOrbitCount, kMaxMaxOrbitCount)) {
                    cachedJson_["maxOrbitCount"] = maxOrbitCount;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                float pullRadius = cachedJson_.value("pullRadius", kDefaultPullRadius);
                if (ComponentUIHelpers::DragFloatSnapped("Pull Radius", &pullRadius, 1.0f, kMinPullRadius,
                                                         kMaxPullRadius, 0.1f)) {
                    cachedJson_["pullRadius"] = pullRadius;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                float throwInterval = cachedJson_.value("throwInterval", kDefaultThrowInterval);
                if (ComponentUIHelpers::DragFloatSnapped("Throw Interval", &throwInterval, kThrowIntervalDragSpeed,
                                                         kMinThrowInterval, kMaxThrowInterval, 0.01f)) {
                    cachedJson_["throwInterval"] = throwInterval;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                float orbitRadiusMin = cachedJson_.value("orbitRadiusMin", kDefaultOrbitRadiusMin);
                if (ComponentUIHelpers::DragFloatSnapped("Orbit Radius Min", &orbitRadiusMin, kOrbitRadiusDragSpeed,
                                                         kMinOrbitRadius, kMaxOrbitRadius, 0.01f)) {
                    cachedJson_["orbitRadiusMin"] = orbitRadiusMin;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                float orbitRadiusMax = cachedJson_.value("orbitRadiusMax", kDefaultOrbitRadiusMax);
                if (ComponentUIHelpers::DragFloatSnapped("Orbit Radius Max", &orbitRadiusMax, kOrbitRadiusDragSpeed,
                                                         kMinOrbitRadius, kMaxOrbitRadius, 0.01f)) {
                    cachedJson_["orbitRadiusMax"] = orbitRadiusMax;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                ImGui::TreePop();
            }

            // 編集完了時またはボタン押下時のみファイルへの保存とコンポーネントへの反映を行う
            if (needSave) {
                if (Irufemi::JsonUtility::SaveToFile(cachedPath_, cachedJson_, kJsonIndent)) {
                    // コンポーネント側も即時反映
                    comp->LoadStatusFromJson();
                }
            }
        } else {
            ImGui::TextColored(kErrorTextColor, "JSON File Not Found or Invalid!");
        }
    }
}
#endif
