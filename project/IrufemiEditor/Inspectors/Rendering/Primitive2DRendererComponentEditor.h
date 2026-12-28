#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class Primitive2DRendererComponentEditor
 * @brief Primitive2DRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class Primitive2DRendererComponentEditor : public IComponentEditor {
public:
    /**
     * @brief Primitive2DRendererComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
