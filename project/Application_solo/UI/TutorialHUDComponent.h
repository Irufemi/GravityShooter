#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector4.h"
#include <memory>
#include <string>

namespace Irufemi {
class BaseScene;
class GameObject;
class SpriteRendererComponent;
class TextRendererComponent;
} // namespace Irufemi

/**
 * @class TutorialHUDComponent
 * @brief チュートリアルの現在ステップ・操作指示・進捗・スキップバーを表示する最前面HUDコンポーネント
 * @details 全要素を UILayer::SystemOverlay (sortingOrder = 10) に配置するため、
 *          SpotlightFocusUIComponent (sortingOrder = 0) の暗転演出よりも手前に明るく表示されます。
 */
class TutorialHUDComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    TutorialHUDComponent() = default;
    ~TutorialHUDComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にHUD要素生成とチュートリアル用フォントのプリキャッシュを行う
    void Start() override;
    /// @brief 毎フレームの達成フラッシュ・プロンプト点滅・スキップバー表示を更新する
    void Update() override;

    /**
     * @brief ポーズ中（TimeScale == 0.0f）もHUD演出・入力案内を実時間で更新する
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "TutorialHUDComponent";
    }

    /// @brief シーン上に存在する TutorialHUDComponent を取得（未存在時は自動生成）
    static TutorialHUDComponent* GetOrCreate(Irufemi::BaseScene* scene);

    /**
     * @brief 現在のステップ表示内容を更新する
     * @param header ステップ見出し（例: L"// TUTORIAL 01 / 03 : 瓦礫の回収"）
     * @param instruction 操作指示メインテキスト
     * @param progress 進捗サブテキスト
     */
    void SetStepInfo(const std::wstring& header, const std::wstring& instruction, const std::wstring& progress);

    /**
     * @brief ステップ達成時のネオングリーン閃光・パンチ演出を発火する
     * @param clearMessage 達成メッセージ（例: L"STEP CLEAR!"）
     */
    void TriggerStepClearFlash(const std::wstring& clearMessage);

    /**
     * @brief 進捗・プロンプト行の点滅演出を切り替える（キー入力待ちの視覚誘導用）
     * @param enabled 点滅を有効にする場合 true
     */
    void SetPromptBlink(bool enabled);

    /**
     * @brief スキップ長押し進捗率 (0.0〜1.0) を更新する
     */
    void SetSkipProgress(float progress);

    /**
     * @brief HUD全体の表示/非表示を切り替える
     */
    void SetVisible(bool visible);

    /**
     * @brief 右下のスキップ案内表示を切り替える（本編戦術アラート時は false）
     */
    void SetSkipHintVisible(bool visible);

private:
    /// @brief パネル背景・テキスト・スキップ進捗バーのUI要素生成を保証する
    void EnsureUIElements();
    /// @brief チュートリアル中に使用する日本語グリフを事前にフォントキャッシュへ登録する
    void PrecacheTutorialFonts();
    /// @brief テキスト長に応じてパネル幅と各要素の配置を動的調整する
    void UpdateDynamicLayout();

    std::weak_ptr<Irufemi::GameObject> containerObj_;
    std::shared_ptr<Irufemi::GameObject> plateObj_;
    std::shared_ptr<Irufemi::GameObject> topBorderObj_;
    std::shared_ptr<Irufemi::GameObject> leftBarObj_;
    std::shared_ptr<Irufemi::GameObject> skipFillObj_;

    std::shared_ptr<Irufemi::GameObject> headerTextObj_;
    std::shared_ptr<Irufemi::GameObject> instructionTextObj_;
    std::shared_ptr<Irufemi::GameObject> progressTextObj_;
    std::shared_ptr<Irufemi::GameObject> skipHintTextObj_;

    Irufemi::SpriteRendererComponent* plateSprite_ = nullptr;
    Irufemi::SpriteRendererComponent* topBorderSprite_ = nullptr;
    Irufemi::SpriteRendererComponent* leftBarSprite_ = nullptr;
    Irufemi::SpriteRendererComponent* skipFillSprite_ = nullptr;

    Irufemi::TextRendererComponent* headerText_ = nullptr;
    Irufemi::TextRendererComponent* instructionText_ = nullptr;
    Irufemi::TextRendererComponent* progressText_ = nullptr;
    Irufemi::TextRendererComponent* skipHintText_ = nullptr;

    std::string fontId_ = "NotoSansJP-Bold";
    float clearFlashTimer_ = 0.0f;
    float promptBlinkTimer_ = 0.0f;
    bool isPromptBlinking_ = false;
    bool isSkipHintVisible_ = true;
    static constexpr float kClearFlashDuration_ = 0.55f;
    static constexpr float kMinPanelWidth_ = 640.0f;
    static constexpr float kPanelHeight_ = 112.0f;
    float currentPanelWidth_ = kMinPanelWidth_;

    float skipProgress_ = 0.0f;
    bool isElementsCreated_ = false;
    bool isVisible_ = true;
};
