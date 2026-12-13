#pragma once

#ifdef EditorMode
#include <memory>
#include <vector>
#include <string>
#include "Core/Math/Vector3.h"
#include "Core/System/IEngineExtension.h"

namespace Irufemi {
class IrufemiEngine;
class GameObject;
class Camera;
class SkinnedMeshRendererComponent;
} // namespace Irufemi
class IEditorPanel;
class EditorActionManager;
class EditorShortcutManager;
class ComponentEditorRegistry;

/**
 * @brief シミュレーション実行状態 (Unity: EditorApplication.isPlaying/isPaused)
 */
enum class PlayState {
    Stopped, ///< 停止中（通常編集）
    Playing, ///< 実行中
    Paused   ///< 一時停止中
};

/**
 * @brief 編集対象コンテキスト (Unity: PrefabStage)
 */
enum class EditContext {
    Scene, ///< 通常シーン編集
    Prefab ///< プレハブ孤立編集ステージ
};

/**
 * @class EditorManager
 * @brief エディタのUIレイアウト（DockSpace、SceneViewなど）を統括するマネージャ
 */
class EditorManager : public Irufemi::IEngineExtension {
public:
    EditorManager();
    ~EditorManager() override;

    static EditorManager* GetInstance();

    void OnInitialize(Irufemi::IrufemiEngine* engine) override;
    void OnUpdate(float deltaTime) override;
    void OnDrawUI() override;
    void OnDraw() override;

    /** @name 各パネルからアクセスするための状態管理 Getter/Setter */
    ///@{
    Irufemi::IrufemiEngine* GetEngine() const {
        return engine_;
    }

    EditorActionManager* GetActionManager() const {
        return actionManager_.get();
    }
    EditorShortcutManager* GetShortcutManager() const {
        return shortcutManager_.get();
    }
    ComponentEditorRegistry* GetComponentEditorRegistry() const {
        return componentEditorRegistry_.get();
    }

    std::shared_ptr<Irufemi::GameObject> GetSelectedObject() const;
    void SetSelectedObject(std::shared_ptr<Irufemi::GameObject> obj);
    void ClearSelectedObject();

    /**
     * @brief 複数選択中の有効な全 GameObject リストを取得する
     */
    std::vector<std::shared_ptr<Irufemi::GameObject>> GetSelectedObjects() const;

    /**
     * @brief 現在の選択リストへオブジェクトを追加する（重複は無視し、プライマリ選択を更新）
     */
    void AddSelectedObject(std::shared_ptr<Irufemi::GameObject> obj);

    /**
     * @brief 現在の選択リストからオブジェクトを除外する
     */
    void RemoveSelectedObject(const std::shared_ptr<Irufemi::GameObject>& obj);

    /**
     * @brief 対象オブジェクトの選択状態をトグルする（Ctrl+クリック複数選択用）
     */
    void ToggleSelectedObject(std::shared_ptr<Irufemi::GameObject> obj);

    /**
     * @brief 指定オブジェクトが選択中かどうかを判定する
     */
    bool IsObjectSelected(const std::shared_ptr<Irufemi::GameObject>& obj) const;

    /**
     * @brief 選択中の有効なオブジェクト数を取得する
     */
    size_t GetSelectedObjectCount() const;

    PlayState GetPlayState() const {
        return playState_;
    }
    EditContext GetEditContext() const {
        return editContext_;
    }

    bool IsPlayMode() const {
        return playState_ == PlayState::Playing || playState_ == PlayState::Paused;
    }
    bool IsPlaying() const {
        return playState_ == PlayState::Playing;
    }
    bool IsPaused() const {
        return playState_ == PlayState::Paused;
    }
    bool IsPrefabMode() const {
        return editContext_ == EditContext::Prefab;
    }
    std::shared_ptr<Irufemi::GameObject> GetEditingPrefabRoot() const {
        return editingPrefabRoot_;
    }
    const std::string& GetEditingPrefabPath() const {
        return editingPrefabPath_;
    }

    /**
     * @brief 現在の編集コンテキストに応じてシーンまたはプレハブを保存する
     */
    void SaveCurrent();

    bool IsPickingAllowedInPlayMode() const {
        return isPickingAllowedInPlayMode_;
    }
    void SetPickingAllowedInPlayMode(bool allow) {
        isPickingAllowedInPlayMode_ = allow;
    }
    ///@}

    /**
     * @brief 編集モードからプレイモードへ移行し、現在のシーン状態を一時保存する
     */
    void EnterPlayMode();

    /**
     * @brief プレイモードから編集モードへ戻り、シーン状態を一時保存から復元する
     */
    void ExitPlayMode();

    /**
     * @brief ゲーム内から安全にプレイモードを終了するための遅延リクエスト
     */
    void RequestExitPlayMode() {
        isExitPlayModeRequested_ = true;
    }

    /**
     * @brief プレイ中に一時停止/再開を切り替える
     */
    void TogglePauseMode();

    /**
     * @brief Prefabモードに入る
     */
    void EnterPrefabMode(const std::string& prefabPath);

    /**
     * @brief Prefabモードから出る
     * @param saveChanges trueなら現在のルートオブジェクトをPrefabとして上書き保存する
     */
    void ExitPrefabMode(bool saveChanges);

    /** @name PrefabMode専用 プレビューアクター環境（非保存・エディタ専用） */
    ///@{
    void SetPrefabPreviewModel(const std::string& modelPath);
    void SetPrefabPreviewAnimation(const std::string& animationPath);
    void SetPrefabPreviewAnimPlaying(bool playing);
    void SetPrefabPreviewVisible(bool visible);
    void ClearPrefabPreviewActor();

    const std::string& GetPrefabPreviewModelPath() const {
        return prefabPreviewModelPath_;
    }
    const std::string& GetPrefabPreviewAnimationPath() const {
        return prefabPreviewAnimationPath_;
    }
    bool IsPrefabPreviewAnimPlaying() const {
        return isPrefabPreviewAnimPlaying_;
    }
    bool IsPrefabPreviewVisible() const {
        return isPrefabPreviewVisible_;
    }
    Irufemi::SkinnedMeshRendererComponent* GetPrefabPreviewSkinnedMesh() const;
    ///@}

    /**
     * @brief プレハブ編集用カメラをプレハブ全体が収まる最適な位置へ自動フォーカス（Auto-Framing）する
     */
    void FramePrefabObject();

    /**
     * @brief ビューポートカメラに対するフレーミング・フォーカスを要求する (Unity: SceneView.FrameSelected)
     * @param target 注視点（ピボット）
     * @param radius バウンディング半径
     */
    void RequestCameraFrame(const Irufemi::Vector3& target, float radius = 2.0f) {
        cameraFrameTarget_ = target;
        cameraFrameRadius_ = radius;
        hasCameraFrameRequest_ = true;
    }

    bool ConsumeCameraFrameRequest(Irufemi::Vector3& outTarget, float& outRadius) {
        if (hasCameraFrameRequest_) {
            outTarget = cameraFrameTarget_;
            outRadius = cameraFrameRadius_;
            hasCameraFrameRequest_ = false;
            return true;
        }
        return false;
    }

private:
    Irufemi::IrufemiEngine* engine_ = nullptr;

    PlayState playState_ = PlayState::Stopped;
    EditContext editContext_ = EditContext::Scene;
    bool hasCameraFrameRequest_ = false;
    Irufemi::Vector3 cameraFrameTarget_{0.0f, 0.0f, 0.0f};
    float cameraFrameRadius_ = 2.0f;
    std::string playModeStartSceneName_ = "";
    std::string editingPrefabPath_ = "";
    std::shared_ptr<Irufemi::GameObject> editingPrefabRoot_ =
        nullptr; ///< 編集中のプレハブルートオブジェクト（明示的保持）
    std::shared_ptr<Irufemi::GameObject> prefabPreviewActor_ =
        nullptr; ///< PrefabMode専用非保存プレビューモデルアクター
    std::string prefabPreviewModelPath_ = "";
    std::string prefabPreviewAnimationPath_ = "";
    bool isPrefabPreviewAnimPlaying_ = true;
    bool isPrefabPreviewVisible_ = true;
    std::shared_ptr<Irufemi::Camera> stageCamera_ = nullptr; ///< ステージ専用エディタカメラ（純粋なViewport Camera）
    bool isStepRequested_ = false;                           // コマ送りの予約フラグ
    bool isPickingAllowedInPlayMode_ = false;                // プレイ中のオブジェクト選択（ピッキング）許可フラグ
    bool isExitPlayModeRequested_ = false;                   // ゲーム内からのプレイモード終了遅延リクエストフラグ
    bool isDrawingUI_ = false;                               // OnDrawUI 実行中ガード（描画中のシーン破棄・UAF防止）
    bool isEnterPrefabModeRequested_ = false;                // PrefabMode 突入の遅延リクエストフラグ
    std::string pendingEnterPrefabPath_ = "";                // 遅延実行用の Prefab パス（値コピー保持）
    bool isExitPrefabModeRequested_ = false;                 // PrefabMode 終了の遅延リクエストフラグ
    bool pendingExitPrefabSave_ = false;                     // PrefabMode 終了時の保存有無

    // PrefabMode 突入前のメインシーンカメラ状態の退避・復元
    std::string savedActiveCameraName_ = "";
    Irufemi::Vector3 savedCameraTranslate_{0.0f, 0.0f, -10.0f};
    Irufemi::Vector3 savedCameraRotate_{0.0f, 0.0f, 0.0f};
    float savedCameraFov_ = 0.785398f;
    bool hasSavedCameraState_ = false;

    // レイアウトのリセット用フラグ
    bool resetLayout_ = false;

    std::unique_ptr<EditorActionManager> actionManager_;
    std::unique_ptr<EditorShortcutManager> shortcutManager_;
    std::unique_ptr<ComponentEditorRegistry> componentEditorRegistry_;

    // 複数選択オブジェクトリスト（プライマリ選択は engine_->GetSelectedObject() と同期）
    mutable std::vector<std::weak_ptr<Irufemi::GameObject>> selectedObjects_;

    // 各エディタパネル
    std::vector<std::unique_ptr<IEditorPanel>> panels_;
};

#endif // EditorMode
