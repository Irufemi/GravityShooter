#include "Inspectors/Effects/ParticleEmitterComponentEditor.h"
#include <cstdint>

#ifdef EditorMode
#include <imgui/imgui.h>
#include <imgui/ImGuizmo.h>
#include "Core/EditorManager.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Renderer/Object/Particle/ParticleObject.h"
#include "UI/ComponentUIHelpers.h"
#include "Commands/EditorActionManager.h"
#include "Commands/EditorCommands.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Math/Math.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"
#include "Renderer/Object/3D/AnimationModel/AnimatedMeshObject.h"
#include "Renderer/Object/Batch/DebugPrimitiveRenderer.h"
#include "Resource/Texture/TextureManager.h"
#include "Resource/Model/ModelManager.h"
#include "Resource/Model/AnimationManager.h"
#include "Resource/Model/Data/MeshSamplingFilter.h"
#include "Resource/Model/Data/ObjModel.h"
#include "Resource/Model/Data/SkeletonData.h"
#include "Resource/Model/Data/SkinCluster.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <queue>

using namespace Irufemi;

namespace {

template <typename T>
void ApplyWithUndo(EditorActionManager* actionManager, const T& oldVal, const T& newVal,
                   std::function<void(const T&)> setter) {
    if (actionManager) {
        ComponentUIHelpers::PushInstantUndo(actionManager, oldVal, newVal, std::move(setter));
    } else if (setter) {
        setter(newVal);
    }
}

// ドラッグ操作の開始・終了をウィジェットID単位で追跡し、変更確定時のみUndoコマンドを積む
void TrackFilterDragUndo(EditorActionManager* actionManager, ParticleObject* comp,
                         const MeshSamplingFilter& filterBeforeItem) {
    static std::unordered_map<ImGuiID, MeshSamplingFilter> sDragStartFilters;
    const ImGuiID itemId = ImGui::GetItemID();
    if (ImGui::IsItemActivated()) {
        sDragStartFilters[itemId] = filterBeforeItem;
    }
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        auto it = sDragStartFilters.find(itemId);
        if (it != sDragStartFilters.end()) {
            MeshSamplingFilter startFilter = it->second;
            MeshSamplingFilter endFilter = comp->GetMeshSamplingFilter();
            sDragStartFilters.erase(it);
            if (startFilter != endFilter) {
                ApplyWithUndo<MeshSamplingFilter>(
                    actionManager, startFilter, endFilter,
                    [comp](const MeshSamplingFilter& f) { comp->SetMeshSamplingFilter(f); });
            }
        }
    }
}

bool ContainsCaseInsensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) {
        return true;
    }
    auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    });
    return it != haystack.end();
}

std::string FindFirstBoneContaining(const SkeletonData* skel, const std::string& keyword) {
    if (!skel) {
        return {};
    }
    for (const auto& j : skel->joints) {
        if (ContainsCaseInsensitive(j.name, keyword)) {
            return j.name;
        }
    }
    return {};
}

/// @brief エディタ専用：ライブSkinnedMeshの現在ポーズからサンプル頂点群を軽量CPUスキニングする
bool ComputeEditorSkinnedPreviewPositions(const SkinnedMeshRendererComponent* skinnedComp,
                                          const std::vector<uint32_t>& vertexIndices,
                                          std::vector<Vector3>& outLocalPositions) {
    outLocalPositions.clear();
    if (!skinnedComp) {
        return false;
    }
    auto* rawObj = const_cast<SkinnedMeshRendererComponent*>(skinnedComp)->GetRawObject();
    if (!rawObj) {
        return false;
    }
    auto cpuModel = rawObj->GetCpuModel();
    const SkeletonPose* currentPose = rawObj->GetCurrentSkeletonPose();
    const SkinCluster& skinCluster = rawObj->GetSkinCluster();
    if (!cpuModel || !currentPose || cpuModel->skinClusterData.empty() || skinCluster.mappedInfluence.empty()) {
        return false;
    }

    const size_t jointCount = currentPose->jointPoses.size();
    if (jointCount == 0 || skinCluster.inverseBindPoseMatrices.size() < jointCount) {
        return false;
    }

    // 逆バインドポーズ行列と現在ポーズからスキニング用行列パレットを構築
    std::vector<Matrix4x4> palette(jointCount);
    for (size_t j = 0; j < jointCount; ++j) {
        palette[j] = skinCluster.inverseBindPoseMatrices[j] * currentPose->jointPoses[j].skeletonSpaceMatrix;
    }

    // グローバル頂点インデックスから対象メッシュ・ローカルインデックスを引くための累積オフセット表を作成
    std::vector<uint32_t> meshOffsets;
    meshOffsets.reserve(cpuModel->meshes.size() + 1);
    uint32_t acc = 0;
    for (const auto& mesh : cpuModel->meshes) {
        meshOffsets.push_back(acc);
        acc += static_cast<uint32_t>(mesh.vertices.size());
    }
    meshOffsets.push_back(acc);

    // 各サンプル頂点に最大4ボーンのウェイト合成を適用して現在ポーズ上のローカル座標を算出
    outLocalPositions.reserve(vertexIndices.size());
    for (uint32_t globalIdx : vertexIndices) {
        if (globalIdx >= acc || globalIdx >= skinCluster.mappedInfluence.size()) {
            continue;
        }
        auto upper = std::upper_bound(meshOffsets.begin(), meshOffsets.end(), globalIdx);
        size_t meshIdx = static_cast<size_t>(std::distance(meshOffsets.begin(), upper)) - 1;
        uint32_t localIdx = globalIdx - meshOffsets[meshIdx];
        const auto& vPos = cpuModel->meshes[meshIdx].vertices[localIdx].position;
        Vector3 bindPos = {vPos.x, vPos.y, vPos.z};

        const auto& inf = skinCluster.mappedInfluence[globalIdx];
        Vector3 skinnedPos = {0.0f, 0.0f, 0.0f};
        float totalW = 0.0f;
        for (uint32_t k = 0; k < kNumMaxInfluence; ++k) {
            float w = inf.weights[k];
            int32_t jIdx = inf.jointIndices[k];
            if (w > 0.0f && jIdx >= 0 && static_cast<size_t>(jIdx) < jointCount) {
                Vector3 transformed = Math::Transform(bindPos, palette[static_cast<size_t>(jIdx)]);
                skinnedPos.x += transformed.x * w;
                skinnedPos.y += transformed.y * w;
                skinnedPos.z += transformed.z * w;
                totalW += w;
            }
        }
        outLocalPositions.push_back(totalW > 1e-5f ? skinnedPos : bindPos);
    }

    return !outLocalPositions.empty();
}

} // namespace

void ParticleEmitterComponentEditor::Draw(Component* component, EditorActionManager* actionManager) {
    auto* compWrapper = static_cast<ParticleEmitterComponent*>(component);
    if (!compWrapper) {
        return;
    }
    auto* comp = compWrapper->GetParticleObject();
    if (!comp) {
        return;
    }

    ImGui::PushID(compWrapper);
    bool headerOpen = ImGui::CollapsingHeader("Particle Emitter", ImGuiTreeNodeFlags_DefaultOpen);

    if (ComponentUIHelpers::DrawComponentContextMenu(component, actionManager)) {
        ImGui::PopID();
        return;
    }

    if (headerOpen) {
        if (ComponentUIHelpers::BeginPropertyTable("ParticleGeneral")) {
            // --- General: テクスチャ・ブレンドモード・起動時自動放出 ---
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.8f, 0.8f, 1.0f, 1.0f), "General");
            ImGui::TableSetColumnIndex(1);
            ImGui::Separator();
            ImGui::TableSetColumnIndex(2);
            ImGui::Separator();

            auto* textureManager = ParticleObject::GetTextureManager();
            if (textureManager && !textureManager->GetTextureNamesForDebug().empty()) {
                auto textureNames = textureManager->GetTextureNamesForDebug();
                std::vector<const char*> namesCStr;
                int32_t currentIndex = -1;
                for (int32_t i = 0; i < textureNames.size(); ++i) {
                    namesCStr.push_back(textureNames[i].c_str());
                    if (comp->GetTexturePath() == textureNames[i]) {
                        currentIndex = i;
                    }
                }
                if (currentIndex == -1) {
                    currentIndex = 0;
                }

                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Texture");
                ImGui::TableSetColumnIndex(1);
                ImGui::PushItemWidth(-1);
                if (ImGui::Combo("##Texture", &currentIndex, namesCStr.data(), (int32_t)namesCStr.size())) {
                    std::string oldPath = comp->GetTexturePath();
                    std::string newPath = textureNames[currentIndex];
                    ComponentUIHelpers::PushInstantUndo(actionManager, oldPath, newPath,
                                                        std::function<void(const std::string&)>(
                                                            [comp](const std::string& v) { comp->SetTexturePath(v); }));
                }
                ImGui::PopItemWidth();
                ComponentUIHelpers::DrawPropertyResetButton(
                    "##TexReset", !comp->GetTexturePath().empty() && comp->GetTexturePath() != "resources/circle.png",
                    [&]() {
                        std::string oldPath = comp->GetTexturePath();
                        ComponentUIHelpers::PushInstantUndo(
                            actionManager, oldPath, std::string("resources/circle.png"),
                            std::function<void(const std::string&)>(
                                [comp](const std::string& v) { comp->SetTexturePath(v); }));
                    });
            }

            const char* blendNames[] = {"None", "Normal", "Add", "Subtract", "Multiply", "Screen", "Premultiplied"};
            int32_t currentBlend = static_cast<int32_t>(comp->GetBlendMode());
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Blend Mode");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::Combo("##Blend Mode", &currentBlend, blendNames, 7)) {
                auto oldB = comp->GetBlendMode();
                auto newB = static_cast<Irufemi::BlendMode>(currentBlend);
                ComponentUIHelpers::PushInstantUndo(
                    actionManager, oldB, newB,
                    std::function<void(const Irufemi::BlendMode&)>(
                        [comp](const Irufemi::BlendMode& v) { comp->SetBlendMode(v); }));
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::DrawPropertyResetButton("##BlendReset", currentBlend != 2, [&]() {
                auto oldB = comp->GetBlendMode();
                ComponentUIHelpers::PushInstantUndo(
                    actionManager, oldB, Irufemi::BlendMode::kBlendModeAdd,
                    std::function<void(const Irufemi::BlendMode&)>(
                        [comp](const Irufemi::BlendMode& v) { comp->SetBlendMode(v); }));
            });

            bool emitAwake = comp->GetEmitOnAwake();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Emit On Awake");
            ImGui::TableSetColumnIndex(1);
            if (ImGui::Checkbox("##EmitAwake", &emitAwake)) {
                bool oldE = comp->GetEmitOnAwake();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldE, emitAwake,
                                                    [comp](bool v) { comp->SetEmitOnAwake(v); });
            }
            ComponentUIHelpers::DrawPropertyResetButton("##AwakeReset", !comp->GetEmitOnAwake(), [&]() {
                bool oldE = comp->GetEmitOnAwake();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldE, true,
                                                    [comp](bool v) { comp->SetEmitOnAwake(v); });
            });

            // --- Shape & Emission: 放出形状・サイズ/半径・拡散・発生レート ---
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.8f, 0.8f, 1.0f, 1.0f), "Shape & Emission");
            ImGui::TableSetColumnIndex(1);
            ImGui::Separator();
            ImGui::TableSetColumnIndex(2);
            ImGui::Separator();

            const char* shapeNames[] = {
                "Sphere", "Beam", "Ring", "Cylinder", "Box", "Hemisphere", "Mesh / SkinnedMesh"};
            int32_t emitType = comp->GetEmitType();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Emit Shape");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::Combo("##EmitShape", &emitType, shapeNames, 7)) {
                int32_t oldT = comp->GetEmitType();
                ApplyWithUndo<int32_t>(actionManager, oldT, emitType,
                                       [comp](const int32_t& v) { comp->SetEmitType(v); });
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::DrawPropertyResetButton("##ShapeReset", emitType != 0, [&]() {
                int32_t oldT = comp->GetEmitType();
                ApplyWithUndo<int32_t>(actionManager, oldT, 0, [comp](const int32_t& v) { comp->SetEmitType(v); });
            });

            if (emitType == 4) {
                Irufemi::Vector3 aSize = comp->GetAreaSize();
                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Area Size");
                ImGui::TableSetColumnIndex(1);
                ImGui::PushItemWidth(-1);
                if (ImGui::DragFloat3("##AreaSize", &aSize.x, 0.1f, 0.0f, 100.0f)) {
                    comp->SetAreaSize(aSize);
                }
                ImGui::PopItemWidth();
                ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &aSize,
                                                      std::function<void(const Irufemi::Vector3&)>(
                                                          [comp](const Irufemi::Vector3& v) { comp->SetAreaSize(v); }));
                ComponentUIHelpers::DrawPropertyResetButton(
                    "##AreaReset", aSize.x != 10.0f || aSize.y != 10.0f || aSize.z != 10.0f, [&]() {
                        Irufemi::Vector3 oldA = comp->GetAreaSize();
                        ApplyWithUndo<Irufemi::Vector3>(actionManager, oldA, Irufemi::Vector3{10, 10, 10},
                                                        [comp](const Irufemi::Vector3& v) { comp->SetAreaSize(v); });
                    });
            } else if (emitType != 6) {
                float rad = comp->GetRadius();
                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Radius");
                ImGui::TableSetColumnIndex(1);
                ImGui::PushItemWidth(-1);
                if (ImGui::DragFloat("##Radius", &rad, 0.1f, 0.0f, 100.0f)) {
                    comp->SetRadius(rad);
                }
                ImGui::PopItemWidth();
                ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &rad, [comp](float v) { comp->SetRadius(v); });
                ComponentUIHelpers::DrawPropertyResetButton("##RadReset", rad != 0.0f, [&]() {
                    float oldR = comp->GetRadius();
                    ApplyWithUndo<float>(actionManager, oldR, 0.0f, [comp](const float& v) { comp->SetRadius(v); });
                });
            }

            float spread = comp->GetSpread();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Spread");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##Spread", &spread, 0.01f, 0.0f, 1.0f)) {
                comp->SetSpread(spread);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &spread, [comp](float v) { comp->SetSpread(v); });
            ComponentUIHelpers::DrawPropertyResetButton("##SpreadReset", spread != 0.1f, [&]() {
                float oldS = comp->GetSpread();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldS, 0.1f, [comp](float v) { comp->SetSpread(v); });
            });

            float eRate = comp->GetEmissionRate();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Emission Rate");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##EmissionRate", &eRate, 1.0f, 0.0f, 10000.0f)) {
                comp->SetEmissionRate(eRate);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &eRate, [comp](float v) { comp->SetEmissionRate(v); });
            ComponentUIHelpers::DrawPropertyResetButton("##ERateReset", eRate != 50.0f, [&]() {
                float oldE = comp->GetEmissionRate();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldE, 50.0f,
                                                    [comp](float v) { comp->SetEmissionRate(v); });
            });

            // --- Physics: 初速・重力・ランダム揺らぎ（ジッター） ---
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.8f, 0.8f, 1.0f, 1.0f), "Physics");
            ImGui::TableSetColumnIndex(1);
            ImGui::Separator();
            ImGui::TableSetColumnIndex(2);
            ImGui::Separator();

            float vel = comp->GetVelocity();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Velocity");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##Velocity", &vel, 0.1f, 0.0f, 100.0f)) {
                comp->SetVelocity(vel);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &vel, [comp](float v) { comp->SetVelocity(v); });
            ComponentUIHelpers::DrawPropertyResetButton("##VelReset", vel != 1.0f, [&]() {
                float oldV = comp->GetVelocity();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldV, 1.0f,
                                                    [comp](float v) { comp->SetVelocity(v); });
            });

            float grav = comp->GetGravity();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Gravity");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##Gravity", &grav, 0.1f, -50.0f, 50.0f)) {
                comp->SetGravity(grav);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &grav, [comp](float v) { comp->SetGravity(v); });
            ComponentUIHelpers::DrawPropertyResetButton("##GravReset", grav != 0.0f, [&]() {
                float oldV = comp->GetGravity();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldV, 0.0f,
                                                    [comp](float v) { comp->SetGravity(v); });
            });

            float jitter = comp->GetJitter();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Jitter");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##Jitter", &jitter, 0.01f, 0.0f, 10.0f)) {
                comp->SetJitter(jitter);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &jitter, [comp](float v) { comp->SetJitter(v); });
            ComponentUIHelpers::DrawPropertyResetButton("##JitReset", jitter != 0.0f, [&]() {
                float oldV = comp->GetJitter();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldV, 0.0f, [comp](float v) { comp->SetJitter(v); });
            });

            // --- Visuals: 寿命範囲・初期カラー・開始/終了スケール ---
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Separator();
            ImGui::TextColored(ImVec4(0.8f, 0.8f, 1.0f, 1.0f), "Visuals");
            ImGui::TableSetColumnIndex(1);
            ImGui::Separator();
            ImGui::TableSetColumnIndex(2);
            ImGui::Separator();

            float lifeMin = comp->GetLifeTimeMin();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Life Min");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##LifeMin", &lifeMin, 0.05f, 0.01f, 10.0f)) {
                comp->SetLifeTimeMin(lifeMin);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &lifeMin,
                                                  [comp](float v) { comp->SetLifeTimeMin(v); });
            ComponentUIHelpers::DrawPropertyResetButton("##LMinReset", lifeMin != 0.5f, [&]() {
                float oldV = comp->GetLifeTimeMin();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldV, 0.5f,
                                                    [comp](float v) { comp->SetLifeTimeMin(v); });
            });

            float lifeMax = comp->GetLifeTimeMax();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Life Max");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat("##LifeMax", &lifeMax, 0.05f, 0.01f, 10.0f)) {
                comp->SetLifeTimeMax(lifeMax);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &lifeMax,
                                                  [comp](float v) { comp->SetLifeTimeMax(v); });
            ComponentUIHelpers::DrawPropertyResetButton("##LMaxReset", lifeMax != 1.0f, [&]() {
                float oldV = comp->GetLifeTimeMax();
                ComponentUIHelpers::PushInstantUndo(actionManager, oldV, 1.0f,
                                                    [comp](float v) { comp->SetLifeTimeMax(v); });
            });

            Irufemi::Vector4 col = comp->GetColor();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Start Color");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::ColorEdit4("##Color", &col.x)) {
                comp->SetColor(col);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(
                actionManager, &col,
                std::function<void(const Irufemi::Vector4&)>([comp](const Irufemi::Vector4& v) { comp->SetColor(v); }));
            ComponentUIHelpers::DrawPropertyResetButton(
                "##ColReset", col.x != 1.0f || col.y != 1.0f || col.z != 1.0f, [&]() {
                    Irufemi::Vector4 oldC = comp->GetColor();
                    ComponentUIHelpers::PushInstantUndo(actionManager, oldC, Irufemi::Vector4{1, 1, 1, 1},
                                                        std::function<void(const Irufemi::Vector4&)>(
                                                            [comp](const Irufemi::Vector4& v) { comp->SetColor(v); }));
                });

            Irufemi::Vector3 sScale = comp->GetStartScale();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("Start Scale");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat3("##SScale", &sScale.x, 0.05f)) {
                comp->SetStartScale(sScale);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &sScale,
                                                  std::function<void(const Irufemi::Vector3&)>(
                                                      [comp](const Irufemi::Vector3& v) { comp->SetStartScale(v); }));
            ComponentUIHelpers::DrawPropertyResetButton(
                "##SSReset", sScale.x != 1.0f || sScale.y != 1.0f || sScale.z != 1.0f, [&]() {
                    Irufemi::Vector3 oldS = comp->GetStartScale();
                    ComponentUIHelpers::PushInstantUndo(
                        actionManager, oldS, Irufemi::Vector3{1, 1, 1},
                        std::function<void(const Irufemi::Vector3&)>(
                            [comp](const Irufemi::Vector3& v) { comp->SetStartScale(v); }));
                });

            Irufemi::Vector3 eScale = comp->GetEndScale();
            ImGui::TableNextRow();
            ComponentUIHelpers::DrawPropertyLabel("End Scale");
            ImGui::TableSetColumnIndex(1);
            ImGui::PushItemWidth(-1);
            if (ImGui::DragFloat3("##EScale", &eScale.x, 0.05f)) {
                comp->SetEndScale(eScale);
            }
            ImGui::PopItemWidth();
            ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &eScale,
                                                  std::function<void(const Irufemi::Vector3&)>(
                                                      [comp](const Irufemi::Vector3& v) { comp->SetEndScale(v); }));
            ComponentUIHelpers::DrawPropertyResetButton(
                "##ESReset", eScale.x != 0.0f || eScale.y != 0.0f || eScale.z != 0.0f, [&]() {
                    Irufemi::Vector3 oldS = comp->GetEndScale();
                    ComponentUIHelpers::PushInstantUndo(
                        actionManager, oldS, Irufemi::Vector3{0, 0, 0},
                        std::function<void(const Irufemi::Vector3&)>(
                            [comp](const Irufemi::Vector3& v) { comp->SetEndScale(v); }));
                });

            ComponentUIHelpers::EndPropertyTable();
        }

        // --- Mesh / Skeleton Sampling 専用セクション（ランタイム設定 + エディタ専用プレビューホスト） ---
        if (comp->GetEmitType() == 6 &&
            ImGui::CollapsingHeader("Mesh / Skeleton Sampling", ImGuiTreeNodeFlags_DefaultOpen)) {
            uint32_t sampledCount = 0;
            uint32_t totalVerts = 0;
            bool isLiveSkinned = false;
            comp->GetLastSamplingStats(sampledCount, totalVerts, isLiveSkinned);

            if (isLiveSkinned) {
                ImGui::TextColored(ImVec4(0.35f, 1.0f, 0.55f, 1.0f), "[SkinnedMesh Bound]");
            } else if (comp->GetMeshBindingMode() == MeshBindingMode::ModelAssetOnly) {
                ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "[Static Model Asset]");
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f),
                                   "[Unbound - Set Preview Host or Attach to Character]");
            }
            ImGui::SameLine();
            if (totalVerts == 0) {
                ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.25f, 1.0f), "No mesh");
            } else if (sampledCount == 0) {
                ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "Matched: 0 / %u (No vertices!)", totalVerts);
            } else {
                float pct = (static_cast<float>(sampledCount) / static_cast<float>(totalVerts)) * 100.0f;
                ImGui::Text("Matched: %u / %u (%.1f%%)", sampledCount, totalVerts, pct);
            }

            // エディタ専用のプレビュー環境制御（Prefab JSONには一切保存されない）
            auto* editorMgr = EditorManager::GetInstance();
            if (editorMgr && editorMgr->IsPrefabMode()) {
                if (ImGui::TreeNodeEx("Prefab Preview Actor (Editor Only / Not Saved)",
                                      ImGuiTreeNodeFlags_DefaultOpen)) {
                    if (auto* modelMgr = ParticleObject::GetModelManager()) {
                        auto availModels = modelMgr->GetAvailableModels();
                        const std::string& curModel = editorMgr->GetPrefabPreviewModelPath();
                        const char* label = curModel.empty() ? "(None)" : curModel.c_str();
                        if (ImGui::BeginCombo("Preview Model", label)) {
                            if (ImGui::Selectable("(None)", curModel.empty())) {
                                editorMgr->ClearPrefabPreviewActor();
                            }
                            for (const auto& mPath : availModels) {
                                bool selected = (curModel == mPath);
                                if (ImGui::Selectable(mPath.c_str(), selected)) {
                                    editorMgr->SetPrefabPreviewModel(mPath);
                                }
                                if (selected) {
                                    ImGui::SetItemDefaultFocus();
                                }
                            }
                            ImGui::EndCombo();
                        }
                    }

                    if (auto* engine = editorMgr->GetEngine()) {
                        if (auto* animMgr = engine->GetAnimationManager()) {
                            auto availAnims = animMgr->GetAvailableAnimations();
                            const std::string& curAnim = editorMgr->GetPrefabPreviewAnimationPath();
                            const char* animLabel = curAnim.empty() ? "(Bind Pose / T-Pose)" : curAnim.c_str();
                            if (ImGui::BeginCombo("Preview Animation", animLabel)) {
                                if (ImGui::Selectable("(Bind Pose / T-Pose)", curAnim.empty())) {
                                    editorMgr->SetPrefabPreviewAnimation("");
                                }
                                for (const auto& aPath : availAnims) {
                                    bool selected = (curAnim == aPath);
                                    if (ImGui::Selectable(aPath.c_str(), selected)) {
                                        editorMgr->SetPrefabPreviewAnimation(aPath);
                                    }
                                    if (selected) {
                                        ImGui::SetItemDefaultFocus();
                                    }
                                }
                                ImGui::EndCombo();
                            }
                        }
                    }

                    bool animPlaying = editorMgr->IsPrefabPreviewAnimPlaying();
                    if (ImGui::Checkbox("Play Preview Animation", &animPlaying)) {
                        editorMgr->SetPrefabPreviewAnimPlaying(animPlaying);
                    }
                    ImGui::SameLine();
                    bool previewVisible = editorMgr->IsPrefabPreviewVisible();
                    if (ImGui::Checkbox("Show Preview Mesh", &previewVisible)) {
                        editorMgr->SetPrefabPreviewVisible(previewVisible);
                    }
                    ImGui::Checkbox("Show Sampling Guide (Editor Only)", &showSamplingGuide_);
                    ImGui::SameLine();
                    ImGui::Checkbox("3D Bone Click Picker", &enableViewportBonePicker_);
                    ImGui::TreePop();
                }
            } else {
                ImGui::Checkbox("Show Sampling Guide (Editor Only)", &showSamplingGuide_);
                ImGui::SameLine();
                ImGui::Checkbox("3D Bone Click Picker", &enableViewportBonePicker_);
            }

            if (ComponentUIHelpers::BeginPropertyTable("MeshSamplingTable")) {
                // Binding Mode
                const char* bindModeNames[] = {"Auto (Parent/Self SkinnedMesh)", "Model Asset Only"};
                int32_t bindMode = static_cast<int32_t>(comp->GetMeshBindingMode());
                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Binding Mode",
                                                      "実行時は親または明示指定のSkinnedMeshに追従します");
                ImGui::TableSetColumnIndex(1);
                ImGui::PushItemWidth(-1);
                if (ImGui::Combo("##MeshBindingMode", &bindMode, bindModeNames, 2)) {
                    auto oldM = comp->GetMeshBindingMode();
                    auto newM = static_cast<MeshBindingMode>(bindMode);
                    ApplyWithUndo<MeshBindingMode>(actionManager, oldM, newM,
                                                   [comp](const MeshBindingMode& v) { comp->SetMeshBindingMode(v); });
                }
                ImGui::PopItemWidth();
                ComponentUIHelpers::DrawPropertyResetButton("##BindReset", bindMode != 0, [&]() {
                    auto oldM = comp->GetMeshBindingMode();
                    ApplyWithUndo<MeshBindingMode>(actionManager, oldM, MeshBindingMode::AutoParentOrSelf,
                                                   [comp](const MeshBindingMode& v) { comp->SetMeshBindingMode(v); });
                });

                // ModelAssetOnly モード時のみ静的モデルパスを表示
                if (comp->GetMeshBindingMode() == MeshBindingMode::ModelAssetOnly) {
                    ImGui::TableNextRow();
                    ComponentUIHelpers::DrawPropertyLabel("Model Asset", "静的モデル放出時に使用するモデルファイル");
                    ImGui::TableSetColumnIndex(1);
                    ImGui::PushItemWidth(-1);
                    if (auto* modelMgr = ParticleObject::GetModelManager()) {
                        auto availModels = modelMgr->GetAvailableModels();
                        std::string currentPath = comp->GetEmitterModelPath();
                        const char* modelLabel = currentPath.empty() ? "(None)" : currentPath.c_str();
                        if (ImGui::BeginCombo("##ModelAsset", modelLabel)) {
                            if (ImGui::Selectable("(None)", currentPath.empty())) {
                                ApplyWithUndo<std::string>(
                                    actionManager, currentPath, "",
                                    [comp](const std::string& v) { comp->SetEmitterModelPath(v); });
                            }
                            for (const auto& mPath : availModels) {
                                bool selected = (currentPath == mPath);
                                if (ImGui::Selectable(mPath.c_str(), selected)) {
                                    ApplyWithUndo<std::string>(
                                        actionManager, currentPath, mPath,
                                        [comp](const std::string& v) { comp->SetEmitterModelPath(v); });
                                }
                                if (selected) {
                                    ImGui::SetItemDefaultFocus();
                                }
                            }
                            ImGui::EndCombo();
                        }
                    } else {
                        char pathBuf[256] = {};
                        strncpy_s(pathBuf, comp->GetEmitterModelPath().c_str(), sizeof(pathBuf) - 1);
                        if (ImGui::InputText("##ModelAssetInput", pathBuf, sizeof(pathBuf))) {
                            comp->SetEmitterModelPath(pathBuf);
                        }
                    }
                    ImGui::PopItemWidth();
                    ComponentUIHelpers::DrawPropertyResetButton(
                        "##ModelReset", !comp->GetEmitterModelPath().empty(), [&]() {
                            std::string oldP = comp->GetEmitterModelPath();
                            ApplyWithUndo<std::string>(actionManager, oldP, "",
                                                       [comp](const std::string& v) { comp->SetEmitterModelPath(v); });
                        });
                }

                // Velocity Mode
                const char* velModeNames[] = {"Surface Normal", "Hybrid (Dir + Normal)", "Direction Only"};
                int32_t velMode = static_cast<int32_t>(comp->GetMeshNormalVelocityMode());
                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Velocity Mode");
                ImGui::TableSetColumnIndex(1);
                ImGui::PushItemWidth(-1);
                if (ImGui::Combo("##MeshVelMode", &velMode, velModeNames, 3)) {
                    auto oldV = comp->GetMeshNormalVelocityMode();
                    auto newV = static_cast<MeshNormalVelocityMode>(velMode);
                    ApplyWithUndo<MeshNormalVelocityMode>(
                        actionManager, oldV, newV,
                        [comp](const MeshNormalVelocityMode& v) { comp->SetMeshNormalVelocityMode(v); });
                }
                ImGui::PopItemWidth();
                ComponentUIHelpers::DrawPropertyResetButton("##VelModeReset", velMode != 0, [&]() {
                    auto oldV = comp->GetMeshNormalVelocityMode();
                    ApplyWithUndo<MeshNormalVelocityMode>(
                        actionManager, oldV, MeshNormalVelocityMode::SurfaceNormal,
                        [comp](const MeshNormalVelocityMode& v) { comp->SetMeshNormalVelocityMode(v); });
                });

                // Surface Offset
                float surfOffset = comp->GetMeshSurfaceOffset();
                ImGui::TableNextRow();
                ComponentUIHelpers::DrawPropertyLabel("Surface Offset", "メッシュ表面から法線方向への浮き量");
                ImGui::TableSetColumnIndex(1);
                ImGui::PushItemWidth(-1);
                if (ImGui::DragFloat("##MeshSurfaceOffset", &surfOffset, 0.005f, -0.5f, 0.5f)) {
                    comp->SetMeshSurfaceOffset(surfOffset);
                }
                ImGui::PopItemWidth();
                ComponentUIHelpers::CheckUndoRedoDrag(actionManager, &surfOffset,
                                                      [comp](float v) { comp->SetMeshSurfaceOffset(v); });
                ComponentUIHelpers::DrawPropertyResetButton("##OffsetReset", surfOffset != 0.0f, [&]() {
                    float oldO = comp->GetMeshSurfaceOffset();
                    ApplyWithUndo<float>(actionManager, oldO, 0.0f,
                                         [comp](const float& v) { comp->SetMeshSurfaceOffset(v); });
                });

                ComponentUIHelpers::EndPropertyTable();
            }

            // Quick Presets
            const SkeletonData* skel = comp->GetResolvedSkeletonData();
            MeshSamplingFilter filter = comp->GetMeshSamplingFilter();
            ImGui::TextDisabled("Quick Presets:");
            if (ImGui::SmallButton("Whole")) {
                MeshSamplingFilter next;
                ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                    comp->SetMeshSamplingFilter(f);
                });
                filter = comp->GetMeshSamplingFilter();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Back Half (-Z)")) {
                MeshSamplingFilter next = filter;
                next.boneNames.clear();
                next.useNormalFilter = true;
                next.normalDirection = {0.0f, 0.0f, -1.0f};
                next.minNormalDot = 0.15f;
                ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                    comp->SetMeshSamplingFilter(f);
                });
                filter = comp->GetMeshSamplingFilter();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Right Hand")) {
                MeshSamplingFilter next = filter;
                next.boneNames.clear();
                std::string handBone = FindFirstBoneContaining(skel, "RightHand");
                if (handBone.empty()) {
                    handBone = FindFirstBoneContaining(skel, "Hand_R");
                }
                if (!handBone.empty()) {
                    next.boneNames.push_back(handBone);
                }
                next.includeChildBones = true;
                next.minBoneWeight = 0.25f;
                next.useNormalFilter = false;
                ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                    comp->SetMeshSamplingFilter(f);
                });
                filter = comp->GetMeshSamplingFilter();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Left Hand")) {
                MeshSamplingFilter next = filter;
                next.boneNames.clear();
                std::string handBone = FindFirstBoneContaining(skel, "LeftHand");
                if (handBone.empty()) {
                    handBone = FindFirstBoneContaining(skel, "Hand_L");
                }
                if (!handBone.empty()) {
                    next.boneNames.push_back(handBone);
                }
                next.includeChildBones = true;
                next.minBoneWeight = 0.25f;
                next.useNormalFilter = false;
                ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                    comp->SetMeshSamplingFilter(f);
                });
                filter = comp->GetMeshSamplingFilter();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Upper Body")) {
                MeshSamplingFilter next = filter;
                next.boneNames.clear();
                std::string spineBone = FindFirstBoneContaining(skel, "Spine");
                if (!spineBone.empty()) {
                    next.boneNames.push_back(spineBone);
                }
                next.includeChildBones = true;
                next.minBoneWeight = 0.25f;
                ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                    comp->SetMeshSamplingFilter(f);
                });
                filter = comp->GetMeshSamplingFilter();
            }

            // 1. Bone Filter
            if (ImGui::TreeNodeEx("Bone Filter", ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::Text("Selected Bones: %zu", filter.boneNames.size());
                if (!filter.boneNames.empty()) {
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Clear##ClearBones")) {
                        MeshSamplingFilter next = filter;
                        next.boneNames.clear();
                        ApplyWithUndo<MeshSamplingFilter>(
                            actionManager, filter, next,
                            [comp](const MeshSamplingFilter& f) { comp->SetMeshSamplingFilter(f); });
                        filter = comp->GetMeshSamplingFilter();
                    }
                }

                bool incChildren = filter.includeChildBones;
                if (ImGui::Checkbox("Include Child Bones", &incChildren)) {
                    MeshSamplingFilter next = filter;
                    next.includeChildBones = incChildren;
                    ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                        comp->SetMeshSamplingFilter(f);
                    });
                    filter = comp->GetMeshSamplingFilter();
                }

                float minWeight = filter.minBoneWeight;
                MeshSamplingFilter beforeWeight = filter;
                if (ImGui::SliderFloat("Min Bone Weight", &minWeight, 0.01f, 1.0f)) {
                    MeshSamplingFilter next = filter;
                    next.minBoneWeight = minWeight;
                    comp->SetMeshSamplingFilter(next);
                }
                TrackFilterDragUndo(actionManager, comp, beforeWeight);
                filter = comp->GetMeshSamplingFilter();

                if (skel && !skel->joints.empty()) {
                    static char boneSearchBuf[128] = "";
                    ImGui::InputTextWithHint("##BoneSearch", "Filter bones (e.g. Hand, Spine)...", boneSearchBuf,
                                             sizeof(boneSearchBuf));
                    std::string searchStr(boneSearchBuf);

                    if (ImGui::BeginChild("##BoneListBox", ImVec2(0, 140), true)) {
                        for (const auto& joint : skel->joints) {
                            if (!ContainsCaseInsensitive(joint.name, searchStr)) {
                                continue;
                            }
                            auto it = std::find(filter.boneNames.begin(), filter.boneNames.end(), joint.name);
                            bool checked = (it != filter.boneNames.end());
                            if (ImGui::Checkbox(joint.name.c_str(), &checked)) {
                                MeshSamplingFilter next = filter;
                                if (checked) {
                                    next.boneNames.push_back(joint.name);
                                } else {
                                    next.boneNames.erase(
                                        std::remove(next.boneNames.begin(), next.boneNames.end(), joint.name),
                                        next.boneNames.end());
                                }
                                ApplyWithUndo<MeshSamplingFilter>(
                                    actionManager, filter, next,
                                    [comp](const MeshSamplingFilter& f) { comp->SetMeshSamplingFilter(f); });
                                filter = comp->GetMeshSamplingFilter();
                            }
                        }
                    }
                    ImGui::EndChild();
                } else {
                    ImGui::TextDisabled("Select a Preview Model with skeleton to browse bones.");
                }
                ImGui::TreePop();
            }

            // 2. Normal Direction Filter
            if (ImGui::TreeNodeEx("Normal Direction Filter", ImGuiTreeNodeFlags_DefaultOpen)) {
                bool useNorm = filter.useNormalFilter;
                if (ImGui::Checkbox("Enable Normal Filter", &useNorm)) {
                    MeshSamplingFilter next = filter;
                    next.useNormalFilter = useNorm;
                    ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                        comp->SetMeshSamplingFilter(f);
                    });
                    filter = comp->GetMeshSamplingFilter();
                }
                if (filter.useNormalFilter) {
                    auto setNormPreset = [&](const Vector3& dir) {
                        MeshSamplingFilter next = filter;
                        next.normalDirection = dir;
                        ApplyWithUndo<MeshSamplingFilter>(
                            actionManager, filter, next,
                            [comp](const MeshSamplingFilter& f) { comp->SetMeshSamplingFilter(f); });
                        filter = comp->GetMeshSamplingFilter();
                    };
                    if (ImGui::SmallButton("Back -Z")) {
                        setNormPreset({0.0f, 0.0f, -1.0f});
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Front +Z")) {
                        setNormPreset({0.0f, 0.0f, 1.0f});
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Up +Y")) {
                        setNormPreset({0.0f, 1.0f, 0.0f});
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Down -Y")) {
                        setNormPreset({0.0f, -1.0f, 0.0f});
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Right +X")) {
                        setNormPreset({1.0f, 0.0f, 0.0f});
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Left -X")) {
                        setNormPreset({-1.0f, 0.0f, 0.0f});
                    }

                    Vector3 normDir = filter.normalDirection;
                    MeshSamplingFilter beforeNormDir = filter;
                    if (ImGui::DragFloat3("Normal Dir", &normDir.x, 0.02f, -1.0f, 1.0f)) {
                        MeshSamplingFilter next = filter;
                        next.normalDirection = normDir;
                        comp->SetMeshSamplingFilter(next);
                    }
                    TrackFilterDragUndo(actionManager, comp, beforeNormDir);
                    filter = comp->GetMeshSamplingFilter();

                    float minDot = filter.minNormalDot;
                    MeshSamplingFilter beforeDot = filter;
                    if (ImGui::SliderFloat("Min Normal Dot", &minDot, -1.0f, 1.0f)) {
                        MeshSamplingFilter next = filter;
                        next.minNormalDot = minDot;
                        comp->SetMeshSamplingFilter(next);
                    }
                    TrackFilterDragUndo(actionManager, comp, beforeDot);
                    filter = comp->GetMeshSamplingFilter();
                }
                ImGui::TreePop();
            }

            // 3. Local Bounds Filter
            if (ImGui::TreeNodeEx("Local Bounds Filter (3D Box Handle)", ImGuiTreeNodeFlags_DefaultOpen)) {
                bool useBounds = filter.useBoundsFilter;
                if (ImGui::Checkbox("Enable Bounds Filter", &useBounds)) {
                    MeshSamplingFilter next = filter;
                    next.useBoundsFilter = useBounds;
                    // 初回ON時にデフォルトの巨大範囲(-10..10)のままなら、モデルの実際のAABBへ自動フィットして即ドラッグ可能にする
                    if (useBounds && next.boundsMin.x <= -9.5f && next.boundsMax.x >= 9.5f) {
                        if (auto* skComp = comp->GetBoundSkinnedMesh()) {
                            if (auto* rawObj = skComp->GetRawObject()) {
                                if (auto cpuModel = rawObj->GetCpuModel()) {
                                    next.boundsMin = cpuModel->boundingBox.min;
                                    next.boundsMax = cpuModel->boundingBox.max;
                                }
                            }
                        }
                    }
                    ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                        comp->SetMeshSamplingFilter(f);
                    });
                    filter = comp->GetMeshSamplingFilter();
                }
                if (filter.useBoundsFilter) {
                    ImGui::TextDisabled("SceneView上で箱の6面ハンドルをドラッグして範囲調整できます");
                    Vector3 bMin = filter.boundsMin;
                    MeshSamplingFilter beforeMin = filter;
                    if (ImGui::DragFloat3("Bounds Min", &bMin.x, 0.05f)) {
                        MeshSamplingFilter next = filter;
                        next.boundsMin = bMin;
                        comp->SetMeshSamplingFilter(next);
                    }
                    TrackFilterDragUndo(actionManager, comp, beforeMin);
                    filter = comp->GetMeshSamplingFilter();

                    Vector3 bMax = filter.boundsMax;
                    MeshSamplingFilter beforeMax = filter;
                    if (ImGui::DragFloat3("Bounds Max", &bMax.x, 0.05f)) {
                        MeshSamplingFilter next = filter;
                        next.boundsMax = bMax;
                        comp->SetMeshSamplingFilter(next);
                    }
                    TrackFilterDragUndo(actionManager, comp, beforeMax);
                    filter = comp->GetMeshSamplingFilter();
                }
                ImGui::TreePop();
            }
        }

        // エディタ上で挙動を即座に確認するためのテスト再生・停止ボタン群
        if (ImGui::Button("Test Burst (50)")) {
            comp->EmitBurst(50);
        }
        ImGui::SameLine();
        if (ImGui::Button("Play")) {
            comp->Play();
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            comp->Stop();
        }
    }
    ImGui::PopID();
}

void ParticleEmitterComponentEditor::OnDrawGizmos(Component* component, IrufemiEngine* engine) {
    auto* compWrapper = static_cast<ParticleEmitterComponent*>(component);
    if (!compWrapper || !engine || !showSamplingGuide_) {
        return;
    }
    auto* comp = compWrapper->GetParticleObject();
    auto* debugRenderer = engine->GetDebugPrimitiveRenderer();
    if (!comp || !debugRenderer || comp->GetEmitType() != 6 || !comp->GetShowDebugArea()) {
        return;
    }
    if (!debugRenderer->IsEnabled() || !debugRenderer->IsCategoryEnabled(DebugCategory::Particle)) {
        return;
    }

    // 停止中エミッターでも最新のバインド状態・ワールド行列を同期
    comp->RefreshMeshSamplingState();

    // ガイド表示用の頂点インデックスは完全にエディタ側ローカルキャッシュで管理（ランタイムへデータを持たせない）
    auto* skinnedComp = comp->GetBoundSkinnedMesh();
    if (!skinnedComp || !skinnedComp->GetRawObject()) {
        return;
    }
    auto cpuModel = skinnedComp->GetRawObject()->GetCpuModel();
    if (!cpuModel) {
        return;
    }

    // モデルまたはフィルタ内容が変化したときのみ、サンプリング対象頂点キャッシュを再生成（上限数へ等間隔間引き）
    const MeshSamplingFilter& filter = comp->GetMeshSamplingFilter();
    const uint64_t filterHash = filter.ComputeHash();
    if (cachedGuideModel_ != cpuModel.get() || cachedGuideFilterHash_ != filterHash) {
        cachedGuideModel_ = cpuModel.get();
        cachedGuideFilterHash_ = filterHash;
        cachedGuideVertexIndices_.clear();

        std::vector<uint32_t> allMatched = BuildMeshSamplingIndices(*cpuModel, skinnedComp->GetSkeletonData(), filter);
        constexpr size_t kMaxGuidePoints = 180;
        if (allMatched.size() <= kMaxGuidePoints) {
            cachedGuideVertexIndices_ = std::move(allMatched);
        } else {
            cachedGuideVertexIndices_.reserve(kMaxGuidePoints);
            const double step = static_cast<double>(allMatched.size()) / static_cast<double>(kMaxGuidePoints);
            for (size_t i = 0; i < kMaxGuidePoints; ++i) {
                size_t idx = static_cast<size_t>(i * step);
                if (idx < allMatched.size()) {
                    cachedGuideVertexIndices_.push_back(allMatched[idx]);
                }
            }
        }
    }

    if (cachedGuideVertexIndices_.empty()) {
        return;
    }

    // キャッシュしたサンプル頂点を現在ポーズでCPUスキニングし、ワールド空間にデバッグ球として描画
    std::vector<Vector3> posedLocalPoints;
    if (!ComputeEditorSkinnedPreviewPositions(skinnedComp, cachedGuideVertexIndices_, posedLocalPoints)) {
        return;
    }

    const Matrix4x4& worldMat = comp->GetLastResolvedWorldMatrix();
    const Vector4 sampleColor = {0.25f, 1.0f, 0.55f, 0.9f};
    for (const auto& localP : posedLocalPoints) {
        Vector3 worldP = Math::Transform(localP, worldMat);
        debugRenderer->AddSphere(worldP, 0.022f, sampleColor, DebugCategory::Particle);
    }
}

bool ParticleEmitterComponentEditor::OnSceneViewGUI(Component* component, IrufemiEngine* engine,
                                                    EditorActionManager* actionManager,
                                                    const SceneViewGUIContext& ctx) {
    auto* compWrapper = static_cast<ParticleEmitterComponent*>(component);
    if (!compWrapper || !engine || ctx.viewportSize.x <= 1.0f || ctx.viewportSize.y <= 1.0f) {
        return false;
    }
    auto* comp = compWrapper->GetParticleObject();
    if (!comp || comp->GetEmitType() != 6) {
        return false;
    }
    auto* skinnedComp = comp->GetBoundSkinnedMesh();
    if (!skinnedComp || !skinnedComp->GetRawObject()) {
        return false;
    }

    bool consumedInput = false;
    Matrix4x4 meshWorld = skinnedComp->GetMeshWorldMatrix();
    MeshSamplingFilter filter = comp->GetMeshSamplingFilter();

    // --- 1. Local Bounds Filter が有効なら、3Dビューポート上に ImGuizmo::BOUNDS 6面ハンドルを表示 ---
    if (filter.useBoundsFilter) {
        ImGuizmo::SetDrawlist();
        ImGuizmo::SetRect(ctx.viewportMin.x, ctx.viewportMin.y, ctx.viewportSize.x, ctx.viewportSize.y);

        Matrix4x4 view = ctx.viewMatrix;
        Matrix4x4 proj = ctx.projMatrix;
        Matrix4x4 worldCopy = meshWorld;
        float bounds[6] = {
            (std::min)(filter.boundsMin.x, filter.boundsMax.x), (std::min)(filter.boundsMin.y, filter.boundsMax.y),
            (std::min)(filter.boundsMin.z, filter.boundsMax.z), (std::max)(filter.boundsMin.x, filter.boundsMax.x),
            (std::max)(filter.boundsMin.y, filter.boundsMax.y), (std::max)(filter.boundsMin.z, filter.boundsMax.z),
        };

        ImGuizmo::SetID(1);
        bool manipulated = ImGuizmo::Manipulate(&view.m[0][0], &proj.m[0][0], ImGuizmo::BOUNDS, ImGuizmo::LOCAL,
                                                &worldCopy.m[0][0], nullptr, nullptr, bounds);
        const bool isUsing = ImGuizmo::IsUsing();
        const bool isOver = ImGuizmo::IsOver();
        ImGuizmo::SetID(0);

        // ギズモのドラッグ開始・操作中・終了を監視し、範囲確定時にUndoコマンドを発行
        if (isUsing && !wasDraggingBoundsGizmo_) {
            boundsDragStartFilter_ = filter;
        }
        if (manipulated) {
            MeshSamplingFilter next = filter;
            next.boundsMin = {bounds[0], bounds[1], bounds[2]};
            next.boundsMax = {bounds[3], bounds[4], bounds[5]};
            comp->SetMeshSamplingFilter(next);
            filter = next;
        }
        if (!isUsing && wasDraggingBoundsGizmo_) {
            MeshSamplingFilter endFilter = comp->GetMeshSamplingFilter();
            if (endFilter != boundsDragStartFilter_) {
                ApplyWithUndo<MeshSamplingFilter>(
                    actionManager, boundsDragStartFilter_, endFilter,
                    [comp](const MeshSamplingFilter& f) { comp->SetMeshSamplingFilter(f); });
            }
        }
        wasDraggingBoundsGizmo_ = isUsing;
        if (isUsing || isOver) {
            consumedInput = true;
        }
    } else {
        wasDraggingBoundsGizmo_ = false;
    }

    // --- 2. 3Dビューポート直接ボーンクリック選択（X-Ray Joint Picker） ---
    if (enableViewportBonePicker_) {
        const SkeletonData* skel = skinnedComp->GetSkeletonData();
        const SkeletonPose* pose = skinnedComp->GetRawObject()->GetCurrentSkeletonPose();
        if (skel && pose && pose->jointPoses.size() == skel->joints.size() && !skel->joints.empty()) {
            // 子孫包含で有効になっているボーン群をマーク
            std::vector<uint8_t> directSelected(skel->joints.size(), 0);
            std::vector<uint8_t> inheritedSelected(skel->joints.size(), 0);
            std::queue<int32_t> bfs;
            for (const auto& name : filter.boneNames) {
                auto it = skel->jointMap.find(name);
                if (it != skel->jointMap.end() && it->second >= 0 &&
                    static_cast<size_t>(it->second) < skel->joints.size()) {
                    directSelected[it->second] = 1;
                    if (filter.includeChildBones) {
                        bfs.push(it->second);
                    }
                }
            }
            while (!bfs.empty()) {
                int32_t cur = bfs.front();
                bfs.pop();
                for (int32_t childIdx : skel->joints[cur].children) {
                    if (childIdx >= 0 && static_cast<size_t>(childIdx) < skel->joints.size() &&
                        !directSelected[childIdx] && !inheritedSelected[childIdx]) {
                        inheritedSelected[childIdx] = 1;
                        bfs.push(childIdx);
                    }
                }
            }

            Matrix4x4 vp = Math::Multiply(ctx.viewMatrix, ctx.projMatrix);
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->PushClipRect(
                ctx.viewportMin, ImVec2(ctx.viewportMin.x + ctx.viewportSize.x, ctx.viewportMin.y + ctx.viewportSize.y),
                true);

            ImVec2 mousePos = ImGui::GetMousePos();
            int32_t hoveredJointIdx = -1;
            float bestDistSq = 13.0f * 13.0f; // クリック判定半径 13px

            /**
             * @struct ProjectedJoint
             * @brief ビューポート上へ投影されたスケルトンジョイントのスクリーン座標と深度情報
             */
            struct ProjectedJoint {
                int32_t index;
                ImVec2 screenPos;
                float depth;
            };
            std::vector<ProjectedJoint> projected;
            projected.reserve(skel->joints.size());

            // 全ボーンのワールド座標をビューポートスクリーン空間へ投影し、マウス最寄りのホバー対象を特定
            for (size_t i = 0; i < skel->joints.size(); ++i) {
                const Matrix4x4 boneWorld = Math::Multiply(pose->jointPoses[i].skeletonSpaceMatrix, meshWorld);
                Vector3 worldPos = {boneWorld.m[3][0], boneWorld.m[3][1], boneWorld.m[3][2]};

                // クリップ空間投影（w <= 0 はカメラ背面のためスキップ）
                float clipX = worldPos.x * vp.m[0][0] + worldPos.y * vp.m[1][0] + worldPos.z * vp.m[2][0] + vp.m[3][0];
                float clipY = worldPos.x * vp.m[0][1] + worldPos.y * vp.m[1][1] + worldPos.z * vp.m[2][1] + vp.m[3][1];
                float clipZ = worldPos.x * vp.m[0][2] + worldPos.y * vp.m[1][2] + worldPos.z * vp.m[2][2] + vp.m[3][2];
                float clipW = worldPos.x * vp.m[0][3] + worldPos.y * vp.m[1][3] + worldPos.z * vp.m[2][3] + vp.m[3][3];
                if (clipW <= 0.001f) {
                    continue;
                }
                float ndcX = clipX / clipW;
                float ndcY = clipY / clipW;
                float ndcZ = clipZ / clipW;
                if (ndcX < -1.1f || ndcX > 1.1f || ndcY < -1.1f || ndcY > 1.1f || ndcZ < 0.0f || ndcZ > 1.0f) {
                    continue;
                }

                ImVec2 sp(ctx.viewportMin.x + (ndcX * 0.5f + 0.5f) * ctx.viewportSize.x,
                          ctx.viewportMin.y + (0.5f - ndcY * 0.5f) * ctx.viewportSize.y);
                projected.push_back({static_cast<int32_t>(i), sp, ndcZ});

                if (ctx.isViewportHovered && !consumedInput) {
                    float dx = mousePos.x - sp.x;
                    float dy = mousePos.y - sp.y;
                    float dSq = dx * dx + dy * dy;
                    if (dSq < bestDistSq) {
                        bestDistSq = dSq;
                        hoveredJointIdx = static_cast<int32_t>(i);
                    }
                }
            }

            // 関節ノードを X-Ray オーバーレイ描画
            for (const auto& pj : projected) {
                const bool isHovered = (pj.index == hoveredJointIdx);
                const bool isDirect = directSelected[pj.index] != 0;
                const bool isInherited = inheritedSelected[pj.index] != 0;

                if (isHovered) {
                    drawList->AddCircleFilled(pj.screenPos, 7.0f, IM_COL32(255, 255, 255, 230));
                    drawList->AddCircle(pj.screenPos, 9.0f, IM_COL32(255, 220, 40, 255), 0, 2.0f);
                } else if (isDirect) {
                    drawList->AddCircleFilled(pj.screenPos, 5.5f, IM_COL32(255, 215, 30, 240));
                    drawList->AddCircle(pj.screenPos, 6.5f, IM_COL32(255, 255, 255, 220), 0, 1.5f);
                } else if (isInherited) {
                    drawList->AddCircleFilled(pj.screenPos, 4.0f, IM_COL32(80, 240, 150, 200));
                } else {
                    drawList->AddCircleFilled(pj.screenPos, 3.0f, IM_COL32(180, 215, 255, 130));
                }
            }

            // ホバー中ボーン名表示＆左クリックで即ON/OFFトグル（Undo/Redo対応）
            if (hoveredJointIdx >= 0) {
                const std::string& boneName = skel->joints[hoveredJointIdx].name;
                const bool isDirect = directSelected[hoveredJointIdx] != 0;
                ImGui::BeginTooltip();
                ImGui::Text("%s", boneName.c_str());
                ImGui::TextDisabled(isDirect ? "[Click: Remove Bone]" : "[Click: Add Bone]");
                ImGui::EndTooltip();

                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::GetIO().KeyAlt) {
                    MeshSamplingFilter next = filter;
                    if (isDirect) {
                        next.boneNames.erase(std::remove(next.boneNames.begin(), next.boneNames.end(), boneName),
                                             next.boneNames.end());
                    } else {
                        next.boneNames.push_back(boneName);
                    }
                    ApplyWithUndo<MeshSamplingFilter>(actionManager, filter, next, [comp](const MeshSamplingFilter& f) {
                        comp->SetMeshSamplingFilter(f);
                    });
                    consumedInput = true;
                }
            }

            drawList->PopClipRect();
        }
    }

    return consumedInput;
}
#endif // EditorMode
