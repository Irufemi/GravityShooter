#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class ModelBatchRendererComponentEditor
 * @brief ModelBatchRendererComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class ModelBatchRendererComponentEditor : public IComponentEditor {
public:
    /**
     * @brief ModelBatchRendererComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
