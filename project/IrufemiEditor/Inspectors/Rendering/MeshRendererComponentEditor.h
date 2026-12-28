#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class MeshRendererComponentEditor
 * @brief MeshRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class MeshRendererComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
