#pragma once
#ifdef EditorMode
#include "Core/IComponentEditor.h"
#include <memory>

/**
 * @class VoxelParticleComponentEditor
 * @brief VoxelParticleComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class VoxelParticleComponentEditor : public IComponentEditor {
public:
    /**
     * @brief VoxelParticleComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};
#endif // EditorMode
