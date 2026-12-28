#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class TextRendererComponentEditor
 * @brief TextRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class TextRendererComponentEditor : public IComponentEditor {
public:
    /**
     * @brief TextRendererComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
