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
    /// @brief コンストラクタ
    EditorManager();
    /// @brief デストラクタ
    ~EditorManager() override;

    /**
     * @brief EditorManager のシングルトンインスタンスを取得する
     * @return EditorManager のポインタ（未生成時は nullptr）
     */
    static EditorManager* GetInstance();

    /**
     * @brief エディタの初期化を行う
     * @param engine 関連付ける IrufemiEngine のポインタ
     */
    void OnInitialize(Irufemi::IrufemiEngine* engine) override;

    /**
     * @brief エディタの毎フレーム更新処理を行う
     * @param deltaTime 経過時間（秒）
     */
    void OnUpdate(float deltaTime) override;

    /// @brief エディタの ImGui UI を描画する
    void OnDrawUI() override;

    /// @brief エディタ専用の 3D ギズモ等を描画する
    void OnDraw() override;

    /** @name 各パネルからアクセスするための状態管理 Getter/Setter */
    ///@{
    /// @brief 関連付けられた IrufemiEngine を取得する
    Irufemi::IrufemiEngine* GetEngine() const {
        return engine_;
    }

    /// @brief EditorActionManager を取得する
    EditorActionManager* GetActionManager() const {
        return actionManager_.get();
    }
    /// @brief EditorShortcutManager を取得する
    EditorShortcutManager* GetShortcutManager() const {
        return shortcutManager_.get();
    }
    /// @brief ComponentEditorRegistry を取得する
    ComponentEditorRegistry* GetComponentEditorRegistry() const {
        return componentEditorRegistry_.get();
    }

    /// @brief プライマリ選択中の GameObject を取得・設定・解除する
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

    /// @brief 現在のシミュレーション実行状態を取得する
    PlayState GetPlayState() const {
        return playState_;
    }
    /// @brief 現在の編集コンテキスト（Scene / Prefab）を取得する
    EditContext GetEditContext() const {
        return editContext_;
    }

    /// @brief プレイモード中（実行中または一時停止中）かどうかを判定する
    bool IsPlayMode() const {
        return playState_ == PlayState::Playing || playState_ == PlayState::Paused;
    }
    /// @brief シミュレーション実行中かどうかを判定する
    bool IsPlaying() const {
        return playState_ == PlayState::Playing;
    }
    /// @brief シミュレーション一時停止中かどうかを判定する
    bool IsPaused() const {
        return playState_ == PlayState::Paused;
    }
    /// @brief Prefab 編集モード中かどうかを判定する
    bool IsPrefabMode() const {
        return editContext_ == EditContext::Prefab;
    }
    /// @brief 編集中のプレハブルートオブジェクトを取得する
    std::shared_ptr<Irufemi::GameObject> GetEditingPrefabRoot() const {
        return editingPrefabRoot_;
    }
    /// @brief 編集中のプレハブファイルパスを取得する
    const std::string& GetEditingPrefabPath() const {
        return editingPrefabPath_;
    }

    /**
     * @brief 現在の編集コンテキストに応じてシーンまたはプレハブを保存する
     */
    void SaveCurrent();

    /// @brief プレイモード中のオブジェクトピッキング許可フラグを取得・設定する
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
    /**
     * @brief プレビュー用モデルを設定する
     * @param modelPath モデルファイルのパス
     */
    void SetPrefabPreviewModel(const std::string& modelPath);

    /**
     * @brief プレビュー用アニメーションを設定する
     * @param animationPath アニメーションファイルのパス
     */
    void SetPrefabPreviewAnimation(const std::string& animationPath);

    /**
     * @brief プレビューアニメーションの再生・停止を設定する
     * @param playing 再生する場合 true
     */
    void SetPrefabPreviewAnimPlaying(bool playing);

    /**
     * @brief プレビューアクターの表示・非表示を設定する
     * @param visible 表示する場合 true
     */
    void SetPrefabPreviewVisible(bool visible);

    /// @brief プレビューアクターを破棄してクリアする
    void ClearPrefabPreviewActor();

    /// @brief プレビューモデルのパスを取得する
    const std::string& GetPrefabPreviewModelPath() const {
        return prefabPreviewModelPath_;
    }
    /// @brief プレビューアニメーションのパスを取得する
    const std::string& GetPrefabPreviewAnimationPath() const {
        return prefabPreviewAnimationPath_;
    }
    /// @brief プレビューアニメーションが再生中かどうかを判定する
    bool IsPrefabPreviewAnimPlaying() const {
        return isPrefabPreviewAnimPlaying_;
    }
    /// @brief プレビューアクターが表示中かどうかを判定する
    bool IsPrefabPreviewVisible() const {
        return isPrefabPreviewVisible_;
    }
    /// @brief プレビューアクターの SkinnedMeshRendererComponent を取得する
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

    /**
     * @brief 保留中のカメラフレーミング要求を消費して取得する
     * @param[out] outTarget 注視点の出力先
     * @param[out] outRadius バウンディング半径の出力先
     * @return 要求が存在して消費された場合 true
     */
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
