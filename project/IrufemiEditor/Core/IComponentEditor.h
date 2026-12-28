#pragma once

#ifdef EditorMode
#include "Core/Math/Matrix4x4.h"
#include "imgui/imgui.h"

namespace Irufemi {
class IrufemiEngine;
class Component;
} // namespace Irufemi
class EditorActionManager;

/**
 * @struct SceneViewGUIContext
 * @brief SceneView 上でコンポーネント固有の 3D オーバーレイ UI / ハンドル操作を行うためのコンテキスト
 */
struct SceneViewGUIContext {
    ImVec2 viewportMin = {0.0f, 0.0f};
    ImVec2 viewportSize = {0.0f, 0.0f};
    Irufemi::Matrix4x4 viewMatrix{};
    Irufemi::Matrix4x4 projMatrix{};
    bool isViewportHovered = false;
};

/**
 * @class IComponentEditor
 * @brief
 * 特定のコンポーネントのInspectorUI描画およびエディタ専用3Dギズモ・ハンドル操作を行うクラスの基底インターフェース
 */
class IComponentEditor {
public:
    /// @brief 仮想デストラクタ
    virtual ~IComponentEditor() = default;

    /**
     * @brief 渡されたコンポーネントのプロパティをImGuiで描画する
     * @param[in] component 描画対象の基底コンポーネントポインタ
     * @param[in] actionManager Undo/Redo 用のアクションマネージャ
     */
    virtual void Draw(Irufemi::Component* component, EditorActionManager* actionManager) = 0;

    /**
     * @brief エディタ編集中（非PlayMode）かつオブジェクト選択時に3Dシーンビュー用ギズモを描画する
     * @details Unity の OnDrawGizmosSelected / UE5 の FComponentVisualizer に相当するエディタ専用フック。
     * @param[in] component 描画対象の基底コンポーネントポインタ
     * @param[in] engine エンジンインスタンス（DebugPrimitiveRenderer 等へのアクセス用）
     */
    virtual void OnDrawGizmos(Irufemi::Component* component, Irufemi::IrufemiEngine* engine) {
        (void)component;
        (void)engine;
    }

    /**
     * @brief SceneView 上のオーバーレイ描画および直接マウス操作（ボーンクリック・範囲ハンドル等）を行う
     * @details Unity の CustomEditor::OnSceneGUI / UE5 の FComponentVisualizer::HandleClick に相当します。
     * @return クリックやハンドルドラッグ入力を消費した場合 true（SceneViewの通常オブジェクト選択を抑制）
     */
    virtual bool OnSceneViewGUI(Irufemi::Component* component, Irufemi::IrufemiEngine* engine,
                                EditorActionManager* actionManager, const SceneViewGUIContext& ctx) {
        (void)component;
        (void)engine;
        (void)actionManager;
        (void)ctx;
        return false;
    }
};
#endif // EditorMode
