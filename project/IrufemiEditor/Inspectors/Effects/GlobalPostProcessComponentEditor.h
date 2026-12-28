#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"
#include <string>

/**
 * @class GlobalPostProcessComponentEditor
 * @brief GlobalPostProcessComponent の専用エディタ UI
 */
class GlobalPostProcessComponentEditor : public IComponentEditor {
public:
    /// @brief デフォルトコンストラクタ
    GlobalPostProcessComponentEditor() = default;
    /// @brief デフォルトデストラクタ
    ~GlobalPostProcessComponentEditor() override = default;

    /**
     * @brief GlobalPostProcessComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;

private:
    /**
     * @brief float 型ポストプロセスプロパティの編集 UI を描画する
     * @param label プロパティ表示ラベル
     * @param value 編集対象の float 値
     * @param defaultValue リセット時のデフォルト値
     * @param minVal 最小値
     * @param maxVal 最大値
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void DrawFloatProperty(const char* label, float& value, float defaultValue, float minVal, float maxVal,
                           EditorActionManager* actionManager);

    /**
     * @brief bool 型ポストプロセスプロパティの編集 UI を描画する
     * @param label プロパティ表示ラベル
     * @param value 編集対象の bool 値
     * @param defaultValue リセット時のデフォルト値
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void DrawBoolProperty(const char* label, bool& value, bool defaultValue, EditorActionManager* actionManager);
};

#endif // EditorMode
