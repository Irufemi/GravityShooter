#pragma once
#include "Framework/Scene/BaseScene.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include "Scenes/Common/ModalTransitionHelper.h"
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <functional>

namespace Irufemi {
class SliderComponent;
}
namespace Irufemi {
class ButtonComponent;
}
namespace Irufemi {
class TextRendererComponent;
}
namespace Irufemi {
class Primitive2DRendererComponent;
}
namespace Irufemi {
class Component;
}
namespace Irufemi {
class GameObject;
}
namespace Irufemi {
class InputManager;
}

/**
 * @class OptionsScene
 * @brief ゲーム内設定(Options)を管理・表示するアプリケーションシーン
 * @details Irufemi::SceneManager::PushScene で呼び出され、背景ゲームをポーズしつつBGMやUI音を維持。
 *          Apex Legends風の仮想カーソル（Virtual
 * Cursor）による左スティック操作とマウス操作のハイブリッド制御に対応します。
 */
class OptionsScene : public Irufemi::BaseScene {
public:
    /// @brief コンストラクタ・デストラクタ
    OptionsScene() = default;
    ~OptionsScene() override = default;

    /// @brief オプションシーンを初期化する
    /// @param engine エンジン本体ポインタ
    void Initialize(Irufemi::IrufemiEngine* engine) override;
    /// @brief 毎フレームのトランジション・仮想カーソル・スライダー操作を更新する
    void Update() override;
    /// @brief シーン終了時の後処理を行う
    void Finalize() override;
    /// @brief スタック積載時の演出開始・UIバインド準備を行う
    void OnEnter() override;
    /// @brief スタック離脱時に変更した設定を保存・クリーンアップする
    void OnExit() override;

    // --- スタック管理用フラグ ---

    // オプション画面を開いている間は下のシーンのUpdateを止める（ゲームをポーズする）
    bool IsUpdateBlocking() const override {
        return true;
    }

    // 背景のゲーム画面は描画し続ける（半透明の背景UIの下に表示させるため）
    bool IsDrawBlocking() const override {
        return false;
    }

    // マウスカーソルは表示する
    bool IsCursorVisible() const override {
        return true;
    }

    /// @brief オーディオをポーズせず継続再生する（BGMやUI音を維持）
    bool IsAudioBlocking() const override {
        return false;
    }

    /// @brief 下層シーンのフレームデータを上書きしない
    bool OverridesFrameData() const override {
        return false;
    }
    /// @brief ウォームアップ時にグローバルシステムをリセットしない
    bool ResetsGlobalSystemsOnWarmUp() const override {
        return false;
    }

private:
    // 動的に取得されるUIレイアウト情報（Transform等から自動抽出）
    struct UIRect {
        float x = 0.0f;
        float y = 0.0f;
        float halfW = 0.0f;
        float halfH = 0.0f;
        /// @brief 指定座標が矩形領域内に含まれるか判定する
        /// @param px 判定するX座標
        /// @param py 判定するY座標
        /// @return 領域内なら true
        bool Contains(float px, float py) const {
            return std::abs(px - x) <= halfW && std::abs(py - y) <= halfH;
        }
    };

    /**
     * @struct SliderBinding
     * @brief スライダーUI要素と設定項目（CVar）をデータ駆動でバインドする定義
     */
    struct SliderBinding {
        const char* objectName = nullptr;
        const char* textName = nullptr;
        Irufemi::SliderComponent** sliderRef = nullptr;
        Irufemi::TextRendererComponent** textRef = nullptr;

        std::function<float()> initialValueGetter;
        std::function<void(float, Irufemi::InputManager*)> applyValue;
    };

    /// @brief 各スライダーと設定項目（CVar）のバインディングテーブルを初期化する
    void InitSliderBindings();
    /// @brief 構築済みのスライダーバインディング一覧を取得する
    const std::vector<SliderBinding>& GetSliderBindings() const {
        return sliderBindings_;
    }

    /// @brief シーン内のUI要素をトランジションアニメーターへキャッシュする
    void CacheUIElements();
    /// @brief 開閉トランジション進行度をUI要素へ適用する
    /// @param progress 開閉進行度 (0.0〜1.0)
    void ApplyTransition(float progress);

    /// @brief シーン内のスライダー・ボタン・テキストコンポーネント参照を解決しバインドする
    void BindUIComponents();
    /// @brief マウスおよびゲームパッド左スティックによる仮想カーソル位置を更新する
    /// @param deltaTime デルタタイム（秒）
    void UpdateVirtualCursor(float deltaTime);
    /// @brief 仮想カーソルによるスライダーのドラッグ操作を更新する
    void UpdateSliderDrag();
    /// @brief 各スライダーの現在値を数値表示テキストへ反映する
    void UpdateValueTexts();

    ModalTransition::Controller transition_;
    ModalTransition::UIAnimator uiAnimator_;

    // キャッシュしたUIコンポーネント参照
    Irufemi::SliderComponent* sliderBGM_ = nullptr;
    Irufemi::SliderComponent* sliderSE_ = nullptr;
    Irufemi::SliderComponent* sliderSensitivity_ = nullptr;
    Irufemi::ButtonComponent* buttonClose_ = nullptr;
    Irufemi::TextRendererComponent* valueTextBGM_ = nullptr;
    Irufemi::TextRendererComponent* valueTextSE_ = nullptr;
    Irufemi::TextRendererComponent* valueTextSensitivity_ = nullptr;

    // 仮想カーソルGameObject参照
    std::shared_ptr<Irufemi::GameObject> virtualCursorObj_;
    Irufemi::Primitive2DRendererComponent* virtualCursorRenderer_ = nullptr;

    // ドラッグ状態
    bool isDraggingSlider_ = false;
    Irufemi::SliderComponent* draggingSlider_ = nullptr;

    // ホバー検出＆SE用
    Irufemi::Component* lastHoveredTarget_ = nullptr;

    // カーソル設定定数
    static constexpr float kStickyFriction = 0.45f; // ホバー時の減速倍率

    // 開いた直後の入力ガードタイマー
    float openCooldownTimer_ = 0.2f;

    // UIの初期化が完了したか
    bool uiBound_ = false;
    std::vector<SliderBinding> sliderBindings_; ///< 毎フレームのヒープ確保を防ぐバインディングキャッシュ
};
