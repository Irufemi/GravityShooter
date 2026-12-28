#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class EffectMaskComponentEditor
 * @brief EffectMaskComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class EffectMaskComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
