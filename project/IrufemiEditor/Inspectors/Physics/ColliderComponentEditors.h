#pragma once

#ifdef EditorMode
#include "Core/IComponentEditor.h"

/**
 * @class AABBColliderComponentEditor
 * @brief AABBColliderComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class AABBColliderComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};

/**
 * @class OBBColliderComponentEditor
 * @brief OBBColliderComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class OBBColliderComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};

/**
 * @class SphereColliderComponentEditor
 * @brief SphereColliderComponent のインスペクタUI描画を担当するカスタムエディタ
 */
class SphereColliderComponentEditor : public IComponentEditor {
public:
    void Draw(Irufemi::Component* component, EditorActionManager* actionManager) override;
};

#endif // EditorMode
