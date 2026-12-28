#pragma once

#ifdef EditorMode
#include "IrufemiEditor/Core/IComponentEditor.h"
#include <cstdint>
#include "Level/WaveManagerComponent.h"
#include <vector>

/**
 * @class WaveManagerComponentEditor
 * @brief WaveManagerComponent 専用のタイムライン・ウェーブイベント編集UIを提供するカスタムエディタ
 */
class WaveManagerComponentEditor : public IComponentEditor {
public:
    /// @brief コンストラクタ・デストラクタ
    WaveManagerComponentEditor() = default;
    ~WaveManagerComponentEditor() override = default;

    /// @brief WaveManagerComponent用のタイムライン・ウェーブ編集UIを描画する
    /// @param component 編集対象のコンポーネント
    /// @param actionManager Undo/Redo管理用アクションマネージャー
    void Draw(Irufemi::Component* component, class EditorActionManager* actionManager) override;

private:
    std::vector<WaveEventData> oldState_;
    bool isDraggingModified_ = false;
    int32_t draggingNodeIndex_ = -1;
};
#endif
