#pragma once

#ifdef EditorMode
#include "Core/IEditorPanel.h"
#include <memory>
#include <string>
#include <vector>

namespace Irufemi {
class GameObject;
}

/**
 * @class InspectorPanel
 * @brief 選択されたGameObjectのコンポーネントを描画するパネル
 */
class InspectorPanel : public IEditorPanel {
public:
    void Initialize(EditorManager* editorManager) override;
    void Draw() override;
    const char* GetName() const override {
        return "Inspector";
    }

private:
    void DrawMultiObjectInspector(const std::vector<std::shared_ptr<Irufemi::GameObject>>& selectedObjects);

    EditorManager* editorManager_ = nullptr;
    std::string editingStartName_; ///< 名前変更Undo用キャッシュ
};

#endif // EditorMode
