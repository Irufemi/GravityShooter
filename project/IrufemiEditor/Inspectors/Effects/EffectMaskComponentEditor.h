#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class EffectMaskComponentEditor
 * @brief EffectMaskComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class EffectMaskComponentEditor : public IComponentEditor {
public:
    /**
     * @brief EffectMaskComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
