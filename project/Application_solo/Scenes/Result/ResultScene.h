#pragma once
#include "Framework/Scene/BaseScene.h"

/**
 * @brief ゲームクリアおよびゲームオーバー時の結果表示シーン
 * @details Irufemi::SceneManager の PushScene() を利用してインゲームシーンの上に被せる（オーバーレイする）設計。
 * IsUpdateBlocking = false, IsDrawBlocking = false
 * とすることで、背景でゲーム世界が等倍速で動き続ける余韻演出を実現します。
 */
class ResultScene : public Irufemi::BaseScene {
public:
    /// @brief コンストラクタ・デストラクタ
    ResultScene() = default;
    ~ResultScene() override;
    /// @brief シーン退出時の後処理を行う
    void OnExit() override;
    /// @brief 今回のリザルトがクリア結果か判定する
    /// @return クリアの場合 true
    bool IsClearResult() const {
        return isClearResult_;
    }

    /// @brief リザルトシーンを初期化する
    /// @param engine エンジン本体ポインタ
    void Initialize(Irufemi::IrufemiEngine* engine) override;

    // --- シーンスタック・オーバーレイの設定 ---
    // 下のシーン（GameScene）を等倍速で動かし続けるため、UpdateBlockingはfalse
    bool IsUpdateBlocking() const override {
        return false;
    }
    // 下のシーン（GameScene）を描画し続けるため、DrawBlockingはfalse
    bool IsDrawBlocking() const override {
        return false;
    }
    // 音楽は止めない（または余韻を残す）ため、AudioBlockingもfalse
    bool IsAudioBlocking() const override {
        return false;
    }

    // 2Dオーバーレイのため、下層シーンの3Dカメラ・ライティングをそのまま維持
    bool OverridesFrameData() const override {
        return false;
    }
    // 下層シーンの演出パーティクル（ボスの爆散や余韻）を保護するためリセットしない
    bool ResetsGlobalSystemsOnWarmUp() const override {
        return false;
    }

    // --- クリア結果受け渡し用のフラグ ---
    /// @brief 次回表示するリザルトのクリア状態を設定・取得する
    static void SetIsClear(bool isClear) {
        sIsClearPending = isClear;
    }
    static bool IsClear() {
        return sCurrentSessionClear;
    }

private:
    inline static bool sIsClearPending = false;
    inline static bool sCurrentSessionClear = false;
    bool isClearResult_ = false;
};
