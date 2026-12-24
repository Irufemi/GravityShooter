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
    ~GameScene() override;

    void Initialize(Irufemi::IrufemiEngine* engine) override;
    void Update() override;
    void Draw() override;
    void OnSuspend() override;
    void OnResume() override;

    /**
     * @brief 指定シーンに存在する全インゲームHUDの表示・非表示を一括切り替えする
     * @param scene 対象シーン
     * @param active true で表示、false で非表示
     */
    static void SetHUDActiveForScene(Irufemi::BaseScene* scene, bool active);

private:
    void SetHUDActive(bool active);
    bool IsHUDCurrentlyActive();

    bool wasHudActiveBeforeSuspend_ = true;
    bool wasTutorialHudActiveBeforeSuspend_ = false;
    bool wasSpotlightActiveBeforeSuspend_ = false;
};
