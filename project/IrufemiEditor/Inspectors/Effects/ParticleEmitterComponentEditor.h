#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"
#include "Resource/Model/Data/MeshSamplingFilter.h"
#include "Resource/Model/Data/SkeletonPose.h"
#include <cstdint>
#include <vector>

namespace Irufemi {
struct ObjModel;
struct SkeletonData;
} // namespace Irufemi

/**
 * @class ParticleEmitterComponentEditor
 * @brief ParticleEmitterComponent のインスペクタUI・3Dギズモ・ボーンピッカー描画を担当するカスタムエディタ
 */
class ParticleEmitterComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
    void OnDrawGizmos(Irufemi::Component* component, Irufemi::IrufemiEngine* engine) override;
    bool OnSceneViewGUI(Irufemi::Component* component, Irufemi::IrufemiEngine* engine,
                        EditorActionManager* actionManager, const SceneViewGUIContext& ctx) override;

private:
    bool showSamplingGuide_ = true;        ///< エディタローカルの部位ガイド表示フラグ（Prefab JSONには保存しない）
    bool enableViewportBonePicker_ = true; ///< 3Dビューポート直接ボーンクリック選択の有効フラグ
    const Irufemi::ObjModel* cachedGuideModel_ = nullptr;
    uint64_t cachedGuideFilterHash_ = 0;
    std::vector<uint32_t> cachedGuideVertexIndices_;

    // ImGuizmo::BOUNDS ドラッグ操作の Undo 開始値保持
    bool wasDraggingBoundsGizmo_ = false;
    Irufemi::MeshSamplingFilter boundsDragStartFilter_{};
};
#endif // EditorMode
