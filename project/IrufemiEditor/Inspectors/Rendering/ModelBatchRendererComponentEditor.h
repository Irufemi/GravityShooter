#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class ModelBatchRendererComponentEditor
 * @brief ModelBatchRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class ModelBatchRendererComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
