#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

class MeshRendererComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
