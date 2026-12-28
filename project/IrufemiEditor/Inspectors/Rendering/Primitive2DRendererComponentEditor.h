#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class Primitive2DRendererComponentEditor
 * @brief Primitive2DRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class Primitive2DRendererComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
