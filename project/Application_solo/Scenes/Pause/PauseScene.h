#pragma once

#include "Framework/Scene/BaseScene.h"
#include <cstdint>
#include "Framework/UI/UINavigationController.h"
#include "Core/Math/Vector2.h"
#include "Scenes/Common/ModalTransitionHelper.h"
#include <string>
#include <vector>
#include <memory>
#include <functional>

namespace Irufemi {
class TextRendererComponent;
}
namespace Irufemi {
class SpriteRendererComponent;
}
namespace Irufemi {
class GameObject;
}

/**
 * @class PauseScene
 * @brief ゲーム本編の一時停止画面を管理するシーン
 * @details Irufemi::SceneManager::PushScene で呼び出され、背景ゲームを静止・描画継続しつつ、
 *          半透明暗幕オーバーレイ・各種メニュー（Resume/Retry/Options/Title）を提供します。
 *          キーボード、マウス、ゲームパッドのハイブリッド入力に対応します。
 */
class PauseScene : public Irufemi::BaseScene {
public:
    enum class MenuItem { Resume = 0, Retry, Options, Title, Quit, Count };

    /// @brief コンストラクタ・デストラクタ
    PauseScene();
    ~PauseScene() override;

    /// @brief ポーズシーンを初期化する
    /// @param engine エンジン本体ポインタ
    void Initialize(Irufemi::IrufemiEngine* engine) override;
    /// @brief 毎フレームのトランジション・メニュー入力・選択演出を更新する
    void Update() override;
    /// @brief ポーズUIを描画する
    void Draw() override;
    /// @brief スタック積載時にBGMダッキング・ポストプロセス・オープン演出を開始する
    void OnEnter() override;
    /// @brief スタック離脱時にBGM音量とポストプロセスを復元する
    void OnExit() override;
    /// @brief オプション等の子モーダル表示時に自身のUIを一時非表示にする
    void OnSuspend() override;
    /// @brief 子モーダル終了時に自身のUIを再表示する
    void OnResume() override;

    // --- スタック管理用設定 ---
    /// @brief 下層シーンの更新をブロックするか判定する（常に true）
    bool IsUpdateBlocking() const override {
        return true;
    }
    /// @brief 下層シーンの描画をブロックするか判定する（背景維持のため false）
    bool IsDrawBlocking() const override {
        return false;
    }
    /// @brief マウスカーソルを表示するか判定する（常に true）
    bool IsCursorVisible() const override {
        return true;
    }
    /// @brief 下層シーンのオーディオをブロックするか判定する（ダッキング維持のため false）
    bool IsAudioBlocking() const override {
        return false;
    }
    /// @brief ポップ時にパーティクルを消去するか判定する（ゲーム内演出保護のため false）
    bool ShouldClearParticlesOnPop() const override {
        return false;
    }
    /// @brief 下層シーンのフレームデータを上書きするか判定する（常に false）
    bool OverridesFrameData() const override {
        return false;
    }
    /// @brief ウォームアップ時にグローバルシステムをリセットするか判定する（常に false）
    bool ResetsGlobalSystemsOnWarmUp() const override {
        return false;
    }

private:
    /// @brief 暗幕オーバーレイ・タイトル・各メニュー項目のUIオブジェクトを生成する
    void CreateUIElements();
    /// @brief キーボード・マウス・ゲームパッドによるメニュー選択・決定入力を更新する
    /// @param deltaTime デルタタイム（秒）
    void UpdateInput(float deltaTime);
    /// @brief 選択中メニュー項目のスケール・カラー演出を補間更新する
    /// @param deltaTime デルタタイム（秒）
    void UpdateSelectionVisuals(float deltaTime);
    /// @brief 指定メニュー項目またはインデックスに対応するアクションを実行する
    void ExecuteAction(MenuItem item);
    void ExecuteAction(int32_t index);
    /// @brief ポーズメニューUI全体の表示・非表示を切り替える
    /// @param visible 表示する場合 true
    void SetUIVisible(bool visible);

    /**
     * @brief
     * カーソル座標が指定インデックスのメニュー項目の幾何領域内（動的スケール・バウンディングボックス反映）にあるか判定する
     * @param[in] index 項目インデックス
     * @param[in] cursorPos 判定するカーソル座標
     * @return 領域内にある場合は true
     */
    bool IsCursorOverItem(int32_t index, const Irufemi::Vector2& cursorPos) const;

    bool isSuspended_ = false;

    /**
     * @struct ItemData
     * @brief ポーズメニュー各項目の表示テキスト・種別・Y座標情報
     */
    struct ItemData {
        std::wstring text;
        MenuItem itemType;
        float yPos = 0.0f;
        std::weak_ptr<Irufemi::GameObject> gameObject;
        std::weak_ptr<Irufemi::TextRendererComponent> textComp;
        float currentScale = 1.0f;
        std::function<void()> action;
    };

    std::vector<ItemData> menuItems_;
    int32_t selectedIndex_ = 0;
    int32_t pressedItemIndex_ = -1;
    Irufemi::UINavigationController nav_;

    float openCooldownTimer_ = 0.2f;
    float originalBGMVolume_ = 1.0f;
    bool isBgmDucked_ = false;

    /// @brief ポーズ中のBGM音量ダッキングを適用・復元する
    void ApplyBgmDucking();
    void RestoreBgmVolume();
    /// @brief ポーズ中の画面ビネット・ポストプロセスを適用・解除する
    void ApplyPausePostProcess();
    void RemovePausePostProcess();
    /// @brief 開閉トランジション進行度をポーズUIへ反映する
    /// @param progress 開閉進行度 (0.0〜1.0)
    void ApplyTransition(float progress);

    ModalTransition::Controller transition_{.openDuration = 0.14f, .closeDuration = 0.09f};

    bool isPostProcessActive_ = false;
    bool prevVignetteActive_ = false;
    Irufemi::Vector4 prevVignetteColor_ = {0.0f, 0.0f, 0.0f, 1.0f};
    float prevVignetteRadius_ = 0.8f;
    float prevVignetteSoftness_ = 0.5f;
    std::weak_ptr<Irufemi::GameObject> darkOverlayObj_;
    std::weak_ptr<Irufemi::GameObject> titleObj_;
    std::weak_ptr<Irufemi::SpriteRendererComponent> darkOverlaySprite_;
    std::weak_ptr<Irufemi::TextRendererComponent> titleTextComp_;
};
