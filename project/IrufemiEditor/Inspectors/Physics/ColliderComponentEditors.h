#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class AABBColliderComponentEditor
 * @brief AABBColliderComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class AABBColliderComponentEditor : public IComponentEditor {
public:
    /**
     * @brief AABBColliderComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};

/**
 * @class OBBColliderComponentEditor
 * @brief OBBColliderComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class OBBColliderComponentEditor : public IComponentEditor {
public:
    /**
     * @brief OBBColliderComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};

/**
 * @class SphereColliderComponentEditor
 * @brief SphereColliderComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class SphereColliderComponentEditor : public IComponentEditor {
public:
    /**
     * @brief SphereColliderComponent のインスペクタ UI を描画する
     * @param component 描画対象のコンポーネント
     * @param actionManager Undo/Redo 用のアクションマネージャ
     */
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};

#endif // EditorMode
