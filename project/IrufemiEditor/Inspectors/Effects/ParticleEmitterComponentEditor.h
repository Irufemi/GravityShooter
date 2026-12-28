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
    /**
     * @brief ParticleEmitterComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;

    /**
     * @brief エミッタ形状やサンプリングガイドの 3D ギズモを描画する
     * @param component 描画対象のコンポーネント
     * @param engine エンジンインスタンス
     */
    void OnDrawGizmos(Irufemi::Component* component, Irufemi::IrufemiEngine* engine) override;

    /**
     * @brief SceneView 上のボーンピッカーおよびバウンズハンドル操作を処理する
     * @param component 描画対象のコンポーネント
     * @param engine エンジンインスタンス
     * @param actionManager Undo/Redo 用のアクションマネージャ
     * @param ctx SceneView 描画コンテキスト
     * @return マウス入力を消費した場合 true
     */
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
