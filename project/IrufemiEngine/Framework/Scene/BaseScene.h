#pragma once
#include "Framework/Scene/IScene.h"
#include <memory>
#include <vector>
#include <deque>
#include <functional>
#include <cstdint>
#include <string>
#include <mutex>
#include <unordered_map>
#include "Core/Math/Vector3.h"
#include "Renderer/Camera/OrbitCameraController.h"

namespace Irufemi {

class IrufemiEngine;
class DebugCamera;
class Camera;
class CameraManager;
struct DirectionalLight;
struct PointLight;
struct SpotLight;
struct AreaLight;
class GameObject;
class SceneObjectRegistry;

/**
 * @class BaseScene
 * @brief すべてのゲームシーンの基底クラス。必須オブジェクト（カメラ、ライト等）を統合管理する。
 */
class BaseScene : public IScene {
public:
    BaseScene();
    virtual ~BaseScene();

    // --- 基本サイクル関数 ---

    /**
     * @brief シーンの初期化。継承先で必ず基底クラスの Initialize を呼んでください。
     */
    virtual void Initialize(IrufemiEngine* engine) override;

    /**
     * @brief 毎フレームの更新。継承先はこれを呼び出すことで、カメラ等の共通更新が行われます。
     */
    virtual void Update() override;

    /**
     * @brief 毎フレームの描画処理。継承先から呼び出すと GameObject の Draw が自動実行されます。
     */
    virtual void Draw() override;

    /**
     * @brief 描画ステート・コンピュートタスクの事前構築（ウォームアップ）。
     * @details ゲームロジックを進めずに行列計算・GPUスキニング予約・初回フレームデータ提出のみを安全に行います。
     */
    virtual void WarmUpRenderState() override;

    /**
     * @brief シーン内の未初期化オブジェクトを時分割（タイムスライス）で順次初期化（Start）する
     * @param maxTimeMs 1フレームあたりの最大許容時間（ミリ秒）。これを超えたら次回フレームへ持ち越す。
     * @return すべてのオブジェクトの初期化が完了していれば true、未完了なら false
     */
    virtual bool StepPriming(float maxTimeMs = 4.0f) override;

    /**
     * @brief シーン内のすべてのオブジェクトの初期化（Start）が完了しているか判定
     * @return 完了していれば true
     */
    virtual bool IsPrimingCompleted() const override;

    /**
     * @brief ロード画面中のタイムスライス（StepPriming）で段階的に実行するプリウォームタスクを登録する
     * @details ObjectPool::Prewarm(1) 等の重い事前生成をフレーム予算内（例: 4ms/frame）に分散実行し、
     *          ローディング画面の60fps維持とゲームプレイ中のゼロアロケーションを両立します。
     * @param stepFunc 1ステップ実行し、タスク全体が完了したら true、継続が必要なら false を返す関数
     */
    void EnqueuePrimingTask(std::function<bool()> stepFunc);

    /**
     * @brief シーンに GameObject を追加する
     */
    void AddGameObject(std::shared_ptr<GameObject> obj);

    /**
     * @brief シーンの指定した位置に GameObject を挿入する (Undo用)
     */
    void InsertGameObject(std::shared_ptr<GameObject> obj, size_t index);

    /**
     * @brief シーンから GameObject を削除する
     */
    void RemoveGameObject(std::shared_ptr<GameObject> obj);

    /**
     * @brief シーン内のすべての GameObject をクリアする（Playモード終了時などの復元用）
     */
    void ClearGameObjects();

    /**
     * @brief プレハブ（JSON）からオブジェクトを動的に生成し、シーンに追加する
     * @param prefabPath プレハブのファイルパス
     * @param position 初期座標
     * @return 生成された GameObject のポインタ
     */
    std::shared_ptr<GameObject> InstantiatePrefab(const std::string& prefabPath,
                                                  const Irufemi::Vector3& position = {0, 0, 0});

    /**
     * @brief シーンが保持する GameObject のリストへの内部参照を取得する
     * @warning 非スレッドセーフ（ロックなし）。外部からの反復走査には GetGameObjectsSnapshot() を使用してください。
     */
    const std::vector<std::shared_ptr<GameObject>>& GetGameObjects() const override {
        return gameObjects_;
    }

    /**
     * @brief シーンが保持する GameObject リストのスレッドセーフなスナップショットを取得する
     * @return sceneMutex_ で保護された GameObject 配列のコピー
     */
    std::vector<std::shared_ptr<GameObject>> GetGameObjectsSnapshot() const override {
        std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
        return gameObjects_;
    }

    /**
     * @brief オブジェクトの現在のインデックスを取得する (Undo用)
     */
    size_t GetGameObjectIndex(std::shared_ptr<GameObject> obj) const;

    /**
     * @brief 生ポインタから該当する shared_ptr の GameObject を探して返す
     */
    std::shared_ptr<GameObject> FindGameObject(GameObject* ptr) {
        std::lock_guard<std::recursive_mutex> lock(sceneMutex_);
        for (auto& obj : gameObjects_) {
            if (obj.get() == ptr) {
                return obj;
            }
        }
        return nullptr;
    }

    /**
     * @brief オブジェクトの名前から該当する shared_ptr の GameObject
     * を探して返す（O(1)検索・最初に見つかったものを返す）
     */
    std::shared_ptr<GameObject> FindGameObject(const std::string& name);

    /**
     * @brief オブジェクトのインスタンスIDから該当する shared_ptr の GameObject を探して返す（O(1)検索）
     */
    std::shared_ptr<GameObject> FindGameObjectByID(uint64_t id);

    /**
     * @brief 指定した名前を持つすべての GameObject を返す
     */
    std::vector<std::shared_ptr<GameObject>> FindGameObjects(const std::string& name);

    /**
     * @brief 指定したタグを持つ全てのGameObjectを取得する
     */
    std::vector<std::shared_ptr<GameObject>> FindGameObjectsWithTag(const std::string& tag);

    /**
     * @brief シーン内で一意となるGameObject名を生成する (エディタ・複製用)
     */
    std::string GetUniqueObjectName(const std::string& baseName);

    /**
     * @brief GameObjectの名前が変更された際にインデックスを更新するためのコールバック
     */
    void OnGameObjectNameChanged(const std::shared_ptr<GameObject>& obj, const std::string& oldName,
                                 const std::string& newName);

    // --- ライフサイクル関数 ---

    /**
     * @brief シーンの終了処理。リソースの明示的な解放などを行います。
     */
    virtual void Finalize() override;

    /**
     * @brief シーンが最前面でアクティブになった時に呼ばれます。
     */
    virtual void OnEnter() override {}

    /**
     * @brief シーンが破棄される直前、または完全に非アクティブになる時に呼ばれます。
     */
    virtual void OnExit() override {}

    /**
     * @brief 上に別のシーンがPushされ、このシーンがバックグラウンドに回った時に呼ばれます。
     */
    virtual void OnSuspend() override {}

    /**
     * @brief 上のシーンがPopされ、このシーンが再び最前面に復帰した時に呼ばれます。
     */
    virtual void OnResume() override {}

    /// @brief 別シーンの重畳時／復帰時にシーン内のオーディオを一時停止・再開する
    void OnSuspendAudio(IrufemiEngine* engine) override;
    void OnResumeAudio(IrufemiEngine* engine) override;

    /**
     * @brief IrufemiEngine のインスタンスを取得する
     */
    IrufemiEngine* GetEngine() const override {
        return engine_;
    }

    // --- デバッグ機能 ---

    /**
     * @brief 共通のデバッグタブ描画（Camera & Lights）。
     */
    virtual void DrawDebugTabItem() override;

    // --- シリアライズ機能 ---
    /**
     * @brief Serialize を実行する。
     */
    virtual nlohmann::json Serialize() const override;
    /**
     * @brief Deserialize を実行する。
     */
    virtual void Deserialize(const nlohmann::json& j) override;

    /**
     * @brief オブジェクトレジストリを取得する
     */
    SceneObjectRegistry* GetObjectRegistry() const {
        return objectRegistry_.get();
    }

    /**
     * @brief 平行光源を取得する
     */
    Irufemi::DirectionalLight* GetDirectionalLight() const;

    /**
     * @brief 平行光源を設定する
     */
    void SetDirectionalLight(std::unique_ptr<Irufemi::DirectionalLight> light);

    /**
     * @brief ポイントライトリストを取得する
     */
    const std::vector<std::unique_ptr<Irufemi::PointLight>>& GetPointLights() const;

    /**
     * @brief ポイントライトを追加する
     */
    void AddPointLight(std::unique_ptr<Irufemi::PointLight> light);

    /**
     * @brief スポットライトリストを取得する
     */
    const std::vector<std::unique_ptr<Irufemi::SpotLight>>& GetSpotLights() const;

    /**
     * @brief スポットライトを追加する
     */
    void AddSpotLight(std::unique_ptr<Irufemi::SpotLight> light);

    /**
     * @brief エリアライトリストを取得する
     */
    const std::vector<std::unique_ptr<Irufemi::AreaLight>>& GetAreaLights() const;

    /**
     * @brief エリアライトを追加する
     */
    void AddAreaLight(std::unique_ptr<Irufemi::AreaLight> light);

protected:
    IrufemiEngine* engine_ = nullptr;

private:
    // --- オブジェクト管理 ---
    // NOTE: シーン更新・描画・破棄ループ中にオブジェクトの動的生成や再帰的削除が
    // 発生するため、同一スレッドでの再入を安全に許可する std::recursive_mutex を意図して使用しています。
    mutable std::recursive_mutex sceneMutex_;
    std::vector<std::shared_ptr<GameObject>> gameObjects_;
    std::vector<std::shared_ptr<GameObject>> pendingAdds_;
    std::vector<std::shared_ptr<GameObject>> pendingRemoves_;
    size_t primingIndex_ = 0;                        ///< タイムスライス初期化（StepPriming）の進行カーソル
    std::deque<std::function<bool()>> primingTasks_; ///< 時分割プリウォームタスクキュー（StepPriming で消化）

    // オブジェクトインデックス管理レジストリ
    std::unique_ptr<SceneObjectRegistry> objectRegistry_;

    // デバッグ用カメラフラグ
    bool isDebugCameraMode_ = false;
    std::string previousActiveCameraName_ = "Main";

    // デバッグ用の独立したカメラインスタンスとそのコントローラー
    std::shared_ptr<Irufemi::Camera> debugCamera_;
    std::unique_ptr<Irufemi::OrbitCameraController> debugCameraController_;

    // --- ライティング ---
    std::unique_ptr<Irufemi::DirectionalLight> directionalLight_;
    std::vector<std::unique_ptr<Irufemi::PointLight>> pointLights_;
    std::vector<std::unique_ptr<Irufemi::SpotLight>> spotLights_;
    std::vector<std::unique_ptr<Irufemi::AreaLight>> areaLights_;

    // --- フレームデータの自動送信 ---
    /// @brief カメラ・ライト情報を現在の描画フレームデータとしてエンジンへ送信する
    void SubmitFrameData();

    /// @brief 遅延登録・削除キュー内の GameObject を確定反映する
    void FlushPendingObjects();

protected:
    // ── 入力ヘルパ ──
    // InputManager をラップした安全なヘルパー
    /**
     * @brief DownVK を実行する。
     */
    bool DownVK(uint8_t vk) const;
    /**
     * @brief PressedVK を実行する。
     */
    bool PressedVK(uint8_t vk) const;
    /**
     * @brief ReleasedVK を実行する。
     */
    bool ReleasedVK(uint8_t vk) const;

    /**
     * @brief DownDIK を実行する。
     */
    bool DownDIK(uint8_t dik) const;
    /**
     * @brief PressedDIK を実行する。
     */
    bool PressedDIK(uint8_t dik) const;
    /**
     * @brief ReleasedDIK を実行する。
     */
    bool ReleasedDIK(uint8_t dik) const;

    // 互換性のため（既存の IsKeyPressed 等も呼び出しやすくする）
    /**
     * @brief IsKeyDown かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsKeyDown(uint8_t vk) const {
        return DownVK(vk);
    }
    /**
     * @brief IsKeyPressed かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsKeyPressed(uint8_t vk) const {
        return PressedVK(vk);
    }
    /**
     * @brief IsButtonDown かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsButtonDown(unsigned short button) const;
    /**
     * @brief IsButtonPressed かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    bool IsButtonPressed(unsigned short button) const;
};

} // namespace Irufemi
