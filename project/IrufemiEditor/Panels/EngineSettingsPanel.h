#pragma once

#ifdef EditorMode
#include "Core/IEditorPanel.h"

/**
 * @class EngineSettingsPanel
 * @brief エディタ上でエンジンの環境設定（ポストプロセス、ライティング、カメラ、ディスプレイ等）を編集するパネル
 */
class EngineSettingsPanel : public IEditorPanel {
public:
    /// @brief デフォルトコンストラクタ
    EngineSettingsPanel() = default;
    /// @brief デフォルトデストラクタ
    ~EngineSettingsPanel() override = default;

    /**
     * @brief パネルの初期化を行う
     * @param editorManager 親となる EditorManager のポインタ
     */
    void Initialize(EditorManager* editorManager) override;

    /// @brief エンジン環境設定の ImGui UI を描画する
    void Draw() override;

    /**
     * @brief パネル名を取得する
     * @return パネル名 ("Engine Settings")
     */
    const char* GetName() const override {
        return "Engine Settings";
    }

private:
    EditorManager* editorManager_ = nullptr;
};

#endif // EditorMode
