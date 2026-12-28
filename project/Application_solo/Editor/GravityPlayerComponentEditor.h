#pragma once
#ifdef EditorMode
#include "IrufemiEditor/Core/IComponentEditor.h"

#include "Core/Utility/JsonUtility.h"
#include <string>

/**
 * @class GravityPlayerComponentEditor
 * @brief GravityPlayerComponent 専用のインスペクタUI編集機能を提供するカスタムエディタ
 */
class GravityPlayerComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;

private:
    nlohmann::json cachedJson_;
    std::string cachedPath_;
    bool isJsonLoaded_ = false;
};
#endif
