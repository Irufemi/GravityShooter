#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class TransformComponentEditor
 * @brief TransformComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class TransformComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
