#pragma once

#include <cstdint>

#include <memory>
#include <vector>
#include "Core/Utility/JsonUtility.h"

namespace Irufemi {

class IrufemiEngine;
class GameObject;

/// <summary>
/// Scene系クラスに継承する基底クラス
/// </summary>
class IScene {
public:
    virtual ~IScene() = default;

    // --- 基本サイクル関数 ---

    /**
     * @brief シーンの初期化処理。シーン生成直後に1度だけ呼ばれます。
     * @param[in] engine エンジンのポインタ
     */
    virtual void Initialize(IrufemiEngine* engine) = 0;

    /**
     * @brief シーンの毎フレームの更新処理。
     */
    virtual void Update() = 0;

    /**
     * @brief シーンの毎フレームの描画処理。
     */
    virtual void Draw() = 0;

    /**
     * @brief 描画ステート・コンピュートタスクの事前構築（ウォームアップ）。
     * @details
     * シーン遷移完了時、ゲームロジック（Update）を回さずに行列計算・GPUスキニング予約・カメラデータ提出等のみを安全に行います。
     */
    virtual void WarmUpRenderState() {}

    /**
     * @brief シーン内の未初期化オブジェクトを時分割（タイムスライス）で順次初期化（Start）する
     * @param maxTimeMs 1フレームあたりの最大許容時間（ミリ秒）。これを超えたら次回フレームへ持ち越す。
     * @return すべてのオブジェクトの初期化が完了していれば true、未完了なら false
     */
    virtual bool StepPriming(float maxTimeMs = 4.0f) {
        return true;
    }

    /**
     * @brief シーン内のすべてのオブジェクトの初期化（Start）が完了しているか判定
     * @return 完了していれば true
     */
    virtual bool IsPrimingCompleted() const {
        return true;
    }

    /**
     * @brief シーンが保持する GameObject のリストへの内部参照を取得する
     * @warning 非スレッドセーフ（ロックなし）。外部からの反復走査には GetGameObjectsSnapshot() を使用してください。
     */
    virtual const std::vector<std::shared_ptr<GameObject>>& GetGameObjects() const;

    /**
     * @brief シーンが保持する GameObject リストのスレッドセーフなスナップショットを取得する
     * @return GameObject の所有ポインタ配列コピー
     */
    virtual std::vector<std::shared_ptr<GameObject>> GetGameObjectsSnapshot() const {
        return GetGameObjects();
    }

    /**
     * @brief エンジンのポインタを取得する
     */
    virtual IrufemiEngine* GetEngine() const {
        return nullptr;
    }

    // --- シリアライズ機能 ---

    /**
     * @brief シーンの情報をJSONとしてシリアライズする
     */
    virtual nlohmann::json Serialize() const;

    /**
     * @brief JSONからシーンの情報をデシリアライズする
     */
    virtual void Deserialize(const nlohmann::json& j) {}

    // --- ライフサイクル管理機能 ---

    /**
     * @brief シーンの終了処理。シーンが破棄される直前に1度だけ呼ばれます。
     * @details メモリ解放や外部リソースのクリーンアップなどを行います。
     */
    virtual void Finalize() {}

    /**
     * @brief シーンがスタックに積まれ、最前面でアクティブになった時に呼ばれます。
     */
    virtual void OnEnter() {}

    /**
     * @brief シーンが破棄される直前、または完全に非アクティブになる時に呼ばれます。
     */
    virtual void OnExit() {}

    /**
     * @brief 上に別のシーンがPushされ、このシーンがバックグラウンドに回った時に呼ばれます。
     * @details 一時停止（Pause）時の状態保存などに利用します。
     */
    virtual void OnSuspend() {}

    /**
     * @brief 上のシーンがPopされ、このシーンが再び最前面に復帰した時に呼ばれます。
     * @details 一時停止からの復帰や、必要な状態の再設定などに利用します。
     */
    virtual void OnResume() {}

    // --- デバッグ機能 ---
    /**
     * @brief 統合デバッガー内にシーン固有のデバッグタブを描画する
     * @details ImGui::BeginTabBar の内側から呼ばれ、ImGui::BeginTabItem() を使用して描画します。
     *          基底（BaseScene）では共通の「Camera & Lights」調整タブが描画されます。
     */
    virtual void DrawDebugTabItem() {}

    /**
     * @brief シーン固有の独立デバッグウィンドウを描画する
     * @details 独立した別ウィンドウとしてImGui描画を行いたい場合に使用します。
     */
    virtual void DrawStandaloneDebugWindows() {}

    // --- スタック管理機能 ---
    // このシーンが下のシーンの更新(Update)をブロックするか（デフォルトはブロックする）
    /**
     * @brief IsUpdateBlocking かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    virtual bool IsUpdateBlocking() const {
        return true;
    }

    // このシーンが下のシーンの描画(Draw)をブロックするか（デフォルトはブロックしない）
    /**
     * @brief IsDrawBlocking かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    virtual bool IsDrawBlocking() const {
        return false;
    }

    // このシーンでマウスカーソルを表示するか（デフォルトは表示する）
    /**
     * @brief IsCursorVisible かどうかを判定する。
     * @return 判定結果 (true/false)
     */
    virtual bool IsCursorVisible() const {
        return true;
    }

    /**
     * @brief このシーンが重なった時に、下のシーンのオーディオ（SE等）をポーズするか
     * @return trueの場合は指定カテゴリをポーズする
     */
    virtual bool IsAudioBlocking() const {
        return true;
    }

    /**
     * @brief 上に別シーンが重なった時（PushScene時）のオーディオ一時停止処理
     * @param engine エンジンポインタ
     */
    virtual void OnSuspendAudio(IrufemiEngine* engine) {}

    /**
     * @brief 上のシーンがPopされて最前面に復帰した時のオーディオ再開処理
     * @param engine エンジンポインタ
     */
    virtual void OnResumeAudio(IrufemiEngine* engine) {}

    /**
     * @brief シーンがPopされた際に、エンジン内のパーティクル（Voxel / GPU）を破棄するか
     * @return true の場合のみパーティクルをクリアする（デフォルトは背景維持のため false）
     */
    virtual bool ShouldClearParticlesOnPop() const {
        return false;
    }

    /**
     * @brief 別シーンへの非同期遷移開始時に、再生中の特定オーディオカテゴリ（SE等）を停止するかどうか
     * @return true: 停止する（デフォルト・他シーンへの音漏れ防止）
     *         false: 停止せず維持する（出撃シームレスSEなど、シーン間を跨ぐ演出音を保護）
     */
    virtual bool ShouldStopSEOnTransition() const {
        return true;
    }

    /**
     * @brief このシーン独自のカメラ・ライティングで下層の描画フレームデータを上書きするかどうか
     * @return true: 独自の3Dカメラ・ライトで上書きする（通常の3Dワールドシーン）
     *         false: 下層シーンのカメラ・ライトをそのまま維持する（2Dオーバーレイ、UI、ポーズ画面など）
     */
    virtual bool OverridesFrameData() const {
        return true;
    }

    /**
     * @brief シーン開始時（WarmUpRenderState）にパーティクル等のグローバル演出システムをクリア・リセットするかどうか
     * @return true: リセットする（通常シーン切り替え）
     *         false: リセットしない（スタックシーン、オーバーレイシーンなど）
     */
    virtual bool ResetsGlobalSystemsOnWarmUp() const {
        return true;
    }
};

} // namespace Irufemi
