#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class PrimitiveRendererComponentEditor
 * @brief PrimitiveRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class PrimitiveRendererComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
