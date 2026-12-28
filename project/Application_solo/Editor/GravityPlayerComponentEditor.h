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
    /// @brief GravityPlayerComponent用のカスタムインスペクタUIを描画する
    /// @param component 編集対象のコンポーネント
    /// @param actionManager Undo/Redo管理用アクションマネージャー
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;

private:
    nlohmann::json cachedJson_;
    std::string cachedPath_;
    bool isJsonLoaded_ = false;
};
#endif
