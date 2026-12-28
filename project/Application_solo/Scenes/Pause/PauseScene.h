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

    PauseScene();
    ~PauseScene() override;

    void Initialize(Irufemi::IrufemiEngine* engine) override;
    void Update() override;
    void Draw() override;
    void OnEnter() override;
    void OnExit() override;
    void OnSuspend() override;
    void OnResume() override;

    // --- スタック管理用設定 ---
    bool IsUpdateBlocking() const override {
        return true;
    }
    bool IsDrawBlocking() const override {
        return false;
    }
    bool IsCursorVisible() const override {
        return true;
    }
    bool IsAudioBlocking() const override {
        return false;
    }
    bool ShouldClearParticlesOnPop() const override {
        return false;
    }
    bool OverridesFrameData() const override {
        return false;
    }
    bool ResetsGlobalSystemsOnWarmUp() const override {
        return false;
    }

private:
    void CreateUIElements();
    void UpdateInput(float deltaTime);
    void UpdateSelectionVisuals(float deltaTime);
    void ExecuteAction(MenuItem item);
    void ExecuteAction(int32_t index);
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

    void ApplyBgmDucking();
    void RestoreBgmVolume();
    void ApplyPausePostProcess();
    void RemovePausePostProcess();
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
