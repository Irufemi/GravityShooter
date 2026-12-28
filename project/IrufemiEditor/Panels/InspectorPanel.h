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
    /**
     * @brief パネルの初期化を行う
     * @param editorManager 親となる EditorManager のポインタ
     */
    void Initialize(EditorManager* editorManager) override;

    /// @brief 選択オブジェクトのインスペクタ UI を描画する
    void Draw() override;

    /**
     * @brief パネル名を取得する
     * @return パネル名 ("Inspector")
     */
    const char* GetName() const override {
        return "Inspector";
    }

private:
    /**
     * @brief 複数オブジェクト選択時の共通編集用インスペクタ UI を描画する
     * @param selectedObjects 選択中の GameObject リスト
     */
    void DrawMultiObjectInspector(const std::vector<std::shared_ptr<Irufemi::GameObject>>& selectedObjects);

    EditorManager* editorManager_ = nullptr;
    std::string editingStartName_; ///< 名前変更Undo用キャッシュ
};

#endif // EditorMode
