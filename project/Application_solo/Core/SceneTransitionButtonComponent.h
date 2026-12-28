#pragma once
#include "Framework/Component/Component.h"
#include <string>
#include "Framework/UI/UIAnimator.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"

namespace Irufemi {
class ButtonComponent;
class TransformComponent;
class SpriteRendererComponent;
} // namespace Irufemi

/**
 * @class SceneTransitionButtonComponent
 * @brief ButtonComponentのクリックを検知し、アニメーションとシーン遷移を行うゲーム固有コンポーネント
 */
class SceneTransitionButtonComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    SceneTransitionButtonComponent() = default;
    ~SceneTransitionButtonComponent() override = default;

    /// @brief 覚醒時の参照キャッシュ初期化を行う
    void OnAwake() override;
    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 有効化時に内部状態をリセットする
    void OnEnable() override;
    /// @brief 毎フレームのクリック検知および遷移アニメーション更新を行う
    void Update() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "SceneTransitionButtonComponent";
    }
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;

    /**
     * @enum TransitionType
     * @brief シーン遷移エフェクトの種別
     */
    enum class TransitionType : int32_t { Fade = 0, Dissolve = 1, Slide = 2, RadialBlur = 3 };

private:
    std::string onClickLoadScene_ = ""; // クリック時に自動で遷移するシーン名
    TransitionType transitionType_ = TransitionType::Fade;
    float transitionDuration_ = 1.0f; // トランジションにかける時間
    float transitionDelay_ = 0.8f;    // シーン遷移開始までの待機時間（デフォルトはアニメと同じ）
    float clickAnimDuration_ = 0.8f;  // クリックアニメーションの長さ（フラッシュなど）

    // --- 内部状態 ---
    Irufemi::UIAnimator animator_;

    bool isTransitionPending_ = false;
    bool isTransitionCommitted_ = false; ///< LoadScene発行済みロック（フェード中の二重押下防止）
    float transitionTimer_ = 0.0f;
    Irufemi::Vector3 originalScale_ = {1.0f, 1.0f, 1.0f};
    Irufemi::Vector4 originalColor_ = {1.0f, 1.0f, 1.0f, 1.0f};
    bool hasOriginalColor_ = false;

    Irufemi::ButtonComponent* button_ = nullptr;
    Irufemi::SpriteRendererComponent* sprite_ = nullptr;
};
