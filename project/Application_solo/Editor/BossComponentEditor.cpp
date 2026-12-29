#ifdef EditorMode
#include "Editor/BossComponentEditor.h"
#include <cstddef>
#include <cstdint>
#include "Combat/Boss/BossComponent.h"
#include "Core/Utility/JsonUtility.h"
#include "UI/ComponentUIHelpers.h"
#include <imgui/imgui.h>
#include <string>

namespace {

constexpr size_t kPathBufferSize = 256;

constexpr float kDefaultMaxHp = 1000.0f;
constexpr float kMaxHpDragSpeed = 10.0f;
constexpr float kMinMaxHp = 1.0f;
constexpr float kMaxMaxHp = 100000.0f;

constexpr int32_t kDefaultMaxShieldCount = 100;
constexpr float kMaxShieldCountDragSpeed = 1.0f;
constexpr int32_t kMinMaxShieldCount = 0;
constexpr int32_t kMaxShieldCountLimit = 500;

constexpr float kDefaultShieldRadius = 8.0f;
constexpr float kShieldRadiusDragSpeed = 0.1f;
constexpr float kMinShieldRadius = 1.0f;
constexpr float kMaxShieldRadius = 50.0f;

constexpr float kDefaultBeamInterval = 10.0f;
constexpr float kBeamIntervalDragSpeed = 0.1f;
constexpr float kMinBeamInterval = 0.1f;
constexpr float kMaxBeamInterval = 60.0f;

constexpr float kDefaultBeamRange = 1000.0f;
constexpr float kBeamRangeDragSpeed = 10.0f;
constexpr float kMinBeamRange = 10.0f;
constexpr float kMaxBeamRange = 10000.0f;

constexpr int32_t kJsonIndentSpaces = 4;
const ImVec4 kErrorTextColor(1.0f, 0.0f, 0.0f, 1.0f);

} // namespace

void BossComponentEditor::Draw(Irufemi::Component* component, EditorActionManager* /*actionManager*/) {
    auto comp = dynamic_cast<BossComponent*>(component);
    if (!comp) {
        return;
    }

    ImGui::Text("Boss Settings");
    ImGui::Separator();

    // ステータスJSONファイルパスの編集欄とリロードボタンを描画
    std::string path = comp->GetStatusDataPath();
    char buffer[kPathBufferSize];
    strncpy_s(buffer, sizeof(buffer), path.c_str(), _TRUNCATE);
    buffer[sizeof(buffer) - 1] = '\0';

    if (ImGui::InputText("Status Data Path", buffer, sizeof(buffer))) {
        comp->SetStatusDataPath(buffer);
    }

    // パスが変更された場合はキャッシュを無効化して再読み込みさせる
    if (path != cachedPath_) {
        cachedPath_ = path;
        isJsonLoaded_ = false;
    }

    if (ImGui::Button("Reload JSON", ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
        isJsonLoaded_ = false;
        comp->LoadStatusFromJson();
    }
    ImGui::Spacing();

    // JSONファイルをキャッシュへ読み込み、各種ボスパラメータの編集UIを描画
    if (!cachedPath_.empty()) {
        if (!isJsonLoaded_) {
            isJsonLoaded_ = Irufemi::JsonUtility::LoadFromFile(cachedPath_, cachedJson_);
        }

        if (isJsonLoaded_) {
            bool needSave = false;
            if (ImGui::Button("Save JSON", ImVec2(ImGui::GetContentRegionAvail().x, 0))) {
                needSave = true;
            }

            // HP・シールド・ビーム攻撃などのゲームプレイ数値を編集
            if (ImGui::TreeNodeEx("Gameplay Data (Saved in JSON)", ImGuiTreeNodeFlags_DefaultOpen)) {

                float maxHp = cachedJson_.value("maxHp", kDefaultMaxHp);
                if (ComponentUIHelpers::DragFloatSnapped("Max HP", &maxHp, kMaxHpDragSpeed, kMinMaxHp, kMaxMaxHp,
                                                         1.0f)) {
                    cachedJson_["maxHp"] = maxHp;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                int32_t maxShieldCount = cachedJson_.value("maxShieldCount", kDefaultMaxShieldCount);
                if (ImGui::DragInt("Max Shield Count", &maxShieldCount, kMaxShieldCountDragSpeed, kMinMaxShieldCount,
                                   kMaxShieldCountLimit)) {
                    cachedJson_["maxShieldCount"] = maxShieldCount;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                float shieldRadius = cachedJson_.value("shieldRadius", kDefaultShieldRadius);
                if (ComponentUIHelpers::DragFloatSnapped("Shield Radius", &shieldRadius, kShieldRadiusDragSpeed,
                                                         kMinShieldRadius, kMaxShieldRadius, 0.01f)) {
                    cachedJson_["shieldRadius"] = shieldRadius;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                float beamInterval = cachedJson_.value("beamInterval", kDefaultBeamInterval);
                if (ComponentUIHelpers::DragFloatSnapped("Beam Interval", &beamInterval, kBeamIntervalDragSpeed,
                                                         kMinBeamInterval, kMaxBeamInterval, 0.01f)) {
                    cachedJson_["beamInterval"] = beamInterval;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                float beamRange = cachedJson_.value("beamRange", kDefaultBeamRange);
                if (ComponentUIHelpers::DragFloatSnapped("Beam Range", &beamRange, kBeamRangeDragSpeed, kMinBeamRange,
                                                         kMaxBeamRange, 0.1f)) {
                    cachedJson_["beamRange"] = beamRange;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    needSave = true;
                }

                ImGui::TreePop();
            }

            // 編集確定時または保存ボタン押下時にJSONへ書き出し、コンポーネントへ即時反映
            if (needSave) {
                if (Irufemi::JsonUtility::SaveToFile(cachedPath_, cachedJson_, kJsonIndentSpaces)) {
                    comp->LoadStatusFromJson();
                }
            }
        } else {
            ImGui::TextColored(kErrorTextColor, "JSON File Not Found or Invalid!");
        }
    }
}
#endif
