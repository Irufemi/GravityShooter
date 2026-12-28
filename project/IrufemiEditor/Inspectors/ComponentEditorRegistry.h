#pragma once

#ifdef EditorMode
#include <unordered_map>
#include <typeindex>
#include <memory>

namespace Irufemi {
class IrufemiEngine;
class Component;
} // namespace Irufemi
class IComponentEditor;
class EditorActionManager;
struct SceneViewGUIContext;

/**
 * @class ComponentEditorRegistry
 * @brief コンポーネントの型(Type)と、それに対応する描画エディタを紐付けて管理する
 */
class ComponentEditorRegistry {
public:
    /// @brief コンストラクタ
    ComponentEditorRegistry();
    /// @brief デストラクタ
    ~ComponentEditorRegistry();

    /**
     * @brief 全てのカスタムエディタを登録する
     */
    void RegisterAllEditors();

    /**
     * @brief 適切なエディタを探してコンポーネントのUIを描画する
     * @param[in] component 描画対象のコンポーネント
     * @param[in] actionManager Undo/Redo 用のアクションマネージャ
     */
    void DrawComponent(Irufemi::Component* component, EditorActionManager* actionManager);

    /**
     * @brief 適切なエディタを探してコンポーネントのエディタ専用3Dギズモを描画する
     * @param[in] component 描画対象のコンポーネント
     * @param[in] engine エンジンインスタンス
     */
    void DrawComponentGizmos(Irufemi::Component* component, Irufemi::IrufemiEngine* engine);

    /**
     * @brief 適切なエディタを探してコンポーネント固有のSceneView上オーバーレイ・ハンドル操作を実行する
     * @return 入力を消費した場合 true
     */
    bool DrawComponentSceneViewGUI(Irufemi::Component* component, Irufemi::IrufemiEngine* engine,
                                   EditorActionManager* actionManager, const SceneViewGUIContext& ctx);

    /**
     * @brief コンポーネント型に対応するカスタムエディタを登録する
     * @tparam TComponent 対象のコンポーネント型
     * @tparam TEditor 登録するエディタ型
     */
    template <typename TComponent, typename TEditor> void RegisterEditor() {
        editors_[typeid(TComponent)] = std::make_unique<TEditor>();
    }

private:
    std::unordered_map<std::type_index, std::unique_ptr<IComponentEditor>> editors_;
};
#endif // EditorMode
