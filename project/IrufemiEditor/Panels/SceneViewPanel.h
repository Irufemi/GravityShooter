#pragma once

#ifdef EditorMode
#include "Core/IEditorPanel.h"
#include "Core/Math/Vector3.h"
#include <imgui.h>
#include "imgui/ImGuizmo.h"
#include "Renderer/Camera/OrbitCameraController.h"

#include "Core/EditorManager.h"

/**
 * @class SceneViewPanel
 * @brief エディタのSceneビューを描画するパネル
 */
class SceneViewPanel : public IEditorPanel {
public:
    /**
     * @brief パネルの初期化を行う
     * @param editorManager 親となる EditorManager のポインタ
     */
    void Initialize(EditorManager* editorManager) override;

    /// @brief Scene ビューポートおよびツールバー・ギズモを描画する
    void Draw() override;

    /**
     * @brief パネル名を取得する
     * @return パネル名 ("Scene")
     */
    const char* GetName() const override {
        return "Scene";
    }

private:
    EditorManager* editorManager_ = nullptr;
    Irufemi::OrbitCameraController cameraController_;
    EditContext lastEditContext_ = EditContext::Scene;

    // --- ギズモ用状態 ---
    ImGuizmo::OPERATION currentGizmoOperation_ = ImGuizmo::TRANSLATE;
    ImGuizmo::MODE currentGizmoMode_ = ImGuizmo::LOCAL;

    // --- Undo/Redo用の状態保存 ---
    bool wasUsingGizmo_ = false;
    Irufemi::Vector3 gizmoStartPos_;
    Irufemi::Vector3 gizmoStartRot_;
    Irufemi::Vector3 gizmoStartScale_;
    Irufemi::Vector3 gizmoStartColliderOffset_;
    Irufemi::Vector3 gizmoStartColliderSize_;

    // --- 内部ヘルパーメソッド ---
    /**
     * @brief ビューポート上部のツールバーを描画する
     * @param minPos ビューポート左上座標
     * @param maxPos ビューポート右下座標
     */
    void DrawToolbar(ImVec2 minPos, ImVec2 maxPos);

    /**
     * @brief 選択オブジェクトに対する ImGuizmo 操作ハンドルを描画・処理する
     * @param minPos ビューポート左上座標
     * @param size ビューポートサイズ
     */
    void DrawImGuizmo(ImVec2 minPos, ImVec2 size);

    /**
     * @brief ビューポートへのアセットドラッグ＆ドロップを処理する
     * @param minPos ビューポート左上座標
     * @param size ビューポートサイズ
     */
    void HandleDragAndDrop(ImVec2 minPos, ImVec2 size);

    /**
     * @brief マウスクリックによる 3D オブジェクトピッキングを処理する
     * @param mousePos マウス座標
     * @param minPos ビューポート左上座標
     * @param maxPos ビューポート右下座標
     * @param size ビューポートサイズ
     */
    void HandlePicking(ImVec2 mousePos, ImVec2 minPos, ImVec2 maxPos, ImVec2 size);

    /// @brief エディタカメラの位置・向きを現在のゲームカメラに一致させる
    void SnapToGameCamera();
};

#endif // EditorMode
