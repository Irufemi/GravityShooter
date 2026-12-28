#pragma once

#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include <memory>

namespace Irufemi {
class IrufemiEngine;
}

/**
 * @class GameScene
 * @brief ゲーム本編を管理するクラス
 */
class GameScene : public Irufemi::BaseScene {
public: // メンバ関数(システム)
    /// @brief デストラクタ
    ~GameScene() override;

    /// @brief ゲームシーンを初期化する
    /// @param engine エンジン本体ポインタ
    void Initialize(Irufemi::IrufemiEngine* engine) override;
    /// @brief 毎フレームのゲーム更新・ポーズ入力チェックを行う
    void Update() override;
    /// @brief ゲームシーンを描画する
    void Draw() override;
    /// @brief 他シーン重畳による一時停止時にHUD表示状態を退避・非表示化する
    void OnSuspend() override;
    /// @brief 一時停止からの復帰時にHUD表示状態を復元する
    void OnResume() override;

    /**
     * @brief 指定シーンに存在する全インゲームHUDの表示・非表示を一括切り替えする
     * @param scene 対象シーン
     * @param active true で表示、false で非表示
     */
    static void SetHUDActiveForScene(Irufemi::BaseScene* scene, bool active);

private:
    /// @brief 自シーン内の全インゲームHUDの表示・非表示を切り替える
    /// @param active true で表示、false で非表示
    void SetHUDActive(bool active);
    /// @brief 自シーン内のインゲームHUDが現在表示中か判定する
    /// @return 表示中なら true
    bool IsHUDCurrentlyActive();

    bool wasHudActiveBeforeSuspend_ = true;
    bool wasTutorialHudActiveBeforeSuspend_ = false;
    bool wasSpotlightActiveBeforeSuspend_ = false;
};
