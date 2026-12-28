#pragma once
#include "Framework/Component/Component.h"
#include <memory>
#include <string>

namespace Irufemi {
class TextRendererComponent;
}
class ScoreManagerComponent;
namespace Irufemi {
class GameObject;
}
namespace Irufemi {
class BaseScene;
}

/**
 * @class ScoreHUDComponent
 * @brief スコア（右上固定）およびマルチキル撃破ポップアップ（照準追従・瞬間表示）を描画するViewコンポーネント
 */
class ScoreHUDComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    ScoreHUDComponent();
    ~ScoreHUDComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にスコア・ポップアップ・バナーUI要素を生成する
    void Start() override;
    /// @brief 毎フレームのスコア補間表示・マルチキルポップアップ・中央バナーを更新する
    void Update() override;

    /// @brief シーン上に存在する ScoreHUDComponent を取得（未存在時は自動プロビジョニング）
    static ScoreHUDComponent* GetOrCreate(Irufemi::BaseScene* scene);

private:
    /// @brief スコア・ポップアップ・中央バナーを構成するテキストUI要素の生成を保証する
    void EnsureUIElements();
    /// @brief スコアカウンタ補間およびポップアップ・バナーのフェード表示を更新する
    /// @param dt デルタタイム（秒）
    void UpdateDisplay(float dt);

    // 右上固定：トータルスコア ＆ 撃破総数
    std::shared_ptr<Irufemi::GameObject> scoreHeaderObj_;
    std::shared_ptr<Irufemi::GameObject> scoreObj_;
    std::shared_ptr<Irufemi::GameObject> killsObj_;
    Irufemi::TextRendererComponent* scoreHeaderText_ = nullptr;
    Irufemi::TextRendererComponent* scoreText_ = nullptr;
    Irufemi::TextRendererComponent* killsText_ = nullptr;

    // 照準周辺：戦闘ポップアップ（普段は完全非表示）
    std::shared_ptr<Irufemi::GameObject> popObj_;
    std::shared_ptr<Irufemi::GameObject> popScoreObj_;
    Irufemi::TextRendererComponent* popText_ = nullptr;
    Irufemi::TextRendererComponent* popScoreText_ = nullptr;

    // 画面中央：特大バナー通知（SHIELD BREAK! 等）
    std::shared_ptr<Irufemi::GameObject> centerBannerObj_;
    std::shared_ptr<Irufemi::GameObject> centerSubBannerObj_;
    Irufemi::TextRendererComponent* centerBannerText_ = nullptr;
    Irufemi::TextRendererComponent* centerSubBannerText_ = nullptr;

    float displayedScore_ = 0.0f;
    float popAnimT_ = 0.0f; // 0.0f 〜 1.0f (浮き上がり＆フェード用)
    bool isElementsCreated_ = false;
};
