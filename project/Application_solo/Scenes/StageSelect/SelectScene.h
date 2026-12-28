#pragma once

#include "Framework/Scene/BaseScene.h"

namespace Irufemi {
class IrufemiEngine;
}

/**
 * @class SelectScene
 * @brief セレクト画面を管理するクラス
 */
class SelectScene : public Irufemi::BaseScene {
public: // メンバ関数(システム)
    /// @brief デストラクタ
    ~SelectScene() override;

    /// @brief セレクトシーンを初期化する
    /// @param engine エンジン本体ポインタ
    void Initialize(Irufemi::IrufemiEngine* engine) override;
    /// @brief 毎フレーム更新処理を行う
    void Update() override;
    /// @brief 描画処理を行う
    void Draw() override;
};
