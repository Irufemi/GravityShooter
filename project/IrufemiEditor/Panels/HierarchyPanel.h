#pragma once

#ifdef EditorMode
#include "Core/IEditorPanel.h"
#include <memory>

namespace Irufemi {
class GameObject;
}

/**
 * @class HierarchyPanel
 * @brief シーン内のGameObjectの階層構造を描画・編集するパネル
 */
class HierarchyPanel : public IEditorPanel {
public:
    /**
     * @brief パネルの初期化を行う
     * @param editorManager 親となる EditorManager のポインタ
     */
    void Initialize(EditorManager* editorManager) override;

    /// @brief シーン内の GameObject 階層ツリーの ImGui UI を描画する
    void Draw() override;

    /**
     * @brief パネル名を取得する
     * @return パネル名 ("Hierarchy")
     */
    const char* GetName() const override {
        return "Hierarchy";
    }

private:
    EditorManager* editorManager_ = nullptr;
    std::weak_ptr<Irufemi::GameObject> renamingObject_;
    char renameBuffer_[256] = "";
};

#endif // EditorMode
