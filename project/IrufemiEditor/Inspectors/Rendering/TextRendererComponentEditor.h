#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class TextRendererComponentEditor
 * @brief TextRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class TextRendererComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
