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
    void Initialize(EditorManager* editorManager) override;
    void Draw() override;
    const char* GetName() const override {
        return "Hierarchy";
    }

private:
    EditorManager* editorManager_ = nullptr;
    std::weak_ptr<Irufemi::GameObject> renamingObject_;
    char renameBuffer_[256] = "";
};

#endif // EditorMode
