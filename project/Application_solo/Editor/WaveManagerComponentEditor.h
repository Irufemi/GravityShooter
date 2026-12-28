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
    WaveManagerComponentEditor() = default;
    ~WaveManagerComponentEditor() override = default;

    void Draw(Irufemi::Component* component, class EditorActionManager* actionManager) override;

private:
    std::vector<WaveEventData> oldState_;
    bool isDraggingModified_ = false;
    int32_t draggingNodeIndex_ = -1;
};
#endif
