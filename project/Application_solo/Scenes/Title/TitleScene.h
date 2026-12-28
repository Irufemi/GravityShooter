#pragma once

#include "Framework/Scene/BaseScene.h"

namespace Irufemi {
class IrufemiEngine;
}

/**
 * @class TitleScene
 * @brief タイトル画面を管理するクラス
 */
class TitleScene : public Irufemi::BaseScene {
public: // メンバ関数(システム)
    /// @brief デストラクタ
    ~TitleScene() override;

    /**
     * @brief 初期化処理
     * @param engine IrufemiEngineのポインタ
     */
    void Initialize(Irufemi::IrufemiEngine* engine) override;

    /**
     * @brief 毎フレームの更新処理
     */
    void Update() override;

    /**
     * @brief 描画処理
     */
    void Draw() override;

    /**
     * @brief 上に別のシーンがPushされた（バックグラウンド退避）時の処理
     */
    void OnSuspend() override;

    /**
     * @brief 上のシーンがPopされ、最前面に復帰した時の処理
     */
    void OnResume() override;

    /**
     * @brief
     * 出撃演出時のシームレスなジェット音（3.55秒）の突入同期を保護・維持するため、シーン遷移時のSE停止をバイパスする
     */
    bool ShouldStopSEOnTransition() const override {
        return false;
    }
};