#pragma once
#ifdef EditorMode
#include "Core/IComponentEditor.h"
#include <memory>

class VoxelParticleComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
