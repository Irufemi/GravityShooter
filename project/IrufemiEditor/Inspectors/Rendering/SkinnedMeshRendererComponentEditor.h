#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"

/**
 * @class SkinnedMeshRendererComponentEditor
 * @brief SkinnedMeshRendererComponent のエディタ（インスペクター）描画クラス
 */
class SkinnedMeshRendererComponentEditor : public IComponentEditor {
public:
    /**
     * @brief SkinnedMeshRendererComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};

#endif // EditorMode
