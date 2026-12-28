#pragma once

#ifdef EditorMode
#include "Core/IEditorPanel.h"

/**
 * @class ConsolePanel
 * @brief エンジンのログ出力（Log::OutPutLog）をキャッチし、エディタ上に一覧表示するパネル
 */
class ConsolePanel : public IEditorPanel {
public:
    /**
     * @brief パネルの初期化を行う
     * @param editorManager 親となる EditorManager のポインタ
     */
    void Initialize(EditorManager* editorManager) override;

    /// @brief コンソールログ一覧の ImGui UI を描画する
    void Draw() override;

    /**
     * @brief パネル名を取得する
     * @return パネル名 ("Console")
     */
    const char* GetName() const override {
        return "Console";
    }

private:
    EditorManager* editorManager_ = nullptr;
    bool autoScroll_ = true;
    size_t previousLogSize_ = 0;
};
#endif // EditorMode
