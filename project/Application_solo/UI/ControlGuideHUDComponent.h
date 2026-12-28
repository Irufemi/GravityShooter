#pragma once
#include "Framework/Component/Component.h"
#include <memory>
#include <string>

namespace Irufemi {
class SpriteRendererComponent;
}
namespace Irufemi {
class TextRendererComponent;
}
namespace Irufemi {
class GameObject;
}
namespace Irufemi {
class BaseScene;
}

/**
 * @class ControlGuideHUDComponent
 * @brief 画面左下にキーボード/マウスおよびゲームパッドの操作ガイドを日本語で常時表示するViewコンポーネント
 */
class ControlGuideHUDComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    ControlGuideHUDComponent();
    ~ControlGuideHUDComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時に操作ガイドUI要素を生成・配置する
    void Start() override;
    /// @brief 毎フレームのレイアウトおよび入力デバイスに応じたガイド表示を更新する
    void Update() override;

    /// @brief 操作ガイドHUD全体の表示・非表示を切り替える
    /// @param visible 表示する場合 true
    void SetVisible(bool visible);

    /// @brief シーン上に存在する ControlGuideHUDComponent を取得（未存在時は自動プロビジョニング）
    static ControlGuideHUDComponent* GetOrCreate(Irufemi::BaseScene* scene);

private:
    /// @brief 操作ガイドを構成する背景プレート・テキスト要素の生成を保証する
    void EnsureUIElements();
    /// @brief 画面解像度に合わせて操作ガイドの配置を更新する
    void UpdateLayout();

    std::weak_ptr<Irufemi::GameObject> containerObj_;
    std::shared_ptr<Irufemi::GameObject> plateObj_;
    std::shared_ptr<Irufemi::GameObject> topBorderObj_;
    std::shared_ptr<Irufemi::GameObject> leftBarObj_;
    std::shared_ptr<Irufemi::GameObject> headerTextObj_;
    std::shared_ptr<Irufemi::GameObject> row1TextObj_;
    std::shared_ptr<Irufemi::GameObject> row2TextObj_;

    Irufemi::SpriteRendererComponent* plateSprite_ = nullptr;
    Irufemi::SpriteRendererComponent* topBorderSprite_ = nullptr;
    Irufemi::SpriteRendererComponent* leftBarSprite_ = nullptr;
    Irufemi::TextRendererComponent* headerText_ = nullptr;
    Irufemi::TextRendererComponent* row1Text_ = nullptr;
    Irufemi::TextRendererComponent* row2Text_ = nullptr;

    bool isElementsCreated_ = false;
    bool isVisible_ = true;
    std::string fontId_ = "NotoSansJP-Bold";
};
