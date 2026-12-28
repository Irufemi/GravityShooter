#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector4.h"
#include <cstdint>
#include <memory>
#include <string>

namespace Irufemi {
class BaseScene;
class GameObject;
class SpriteRendererComponent;
class TextRendererComponent;
} // namespace Irufemi

class BossComponent;

/**
 * @class BossStatusHUDComponent
 * @brief ボス戦闘中に画面上部へボスHPバー（後追いGhost
 * Bar・被弾フラッシュ付）およびシールド状態を表示するHUDコンポーネント
 */
class BossStatusHUDComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    BossStatusHUDComponent();
    ~BossStatusHUDComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にHUD要素の生成とボス参照のバインドを行う
    void Start() override;
    /// @brief 毎フレームのHPゲージ補間・シールド状態表示を更新する
    void Update() override;
    /// @brief 破棄時にボスイベントリスナーを解除する
    void OnDestroy() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "BossStatusHUDComponent";
    }

    /**
     * @brief シーン上に存在する BossStatusHUDComponent を取得（未存在時は自動生成）
     * @param[in] scene 対象シーン
     * @return コンポーネントへのポインタ
     */
    static BossStatusHUDComponent* GetOrCreate(Irufemi::BaseScene* scene);

private:
    /// @brief ボスHUDを構成するスプライト・テキスト要素の生成を保証する
    void EnsureUIElements();
    /// @brief シーン内のボスコンポーネントを検索してダメージ通知リスナーを登録する
    void BindBossComponent();
    /// @brief 登録済みのボスダメージ通知リスナーを安全に解除する
    void UnbindBossComponent();
    /// @brief 画面解像度に合わせてボスHUDの配置・サイズを更新する
    void UpdateLayout();
    /// @brief HPバー・後追いGhostバー・被弾フラッシュ・シールド表示を更新する
    /// @param dt デルタタイム（秒）
    void UpdateHealthAndShieldVisuals(float dt);

private:
    std::shared_ptr<Irufemi::GameObject> rootContainerObj_;
    std::shared_ptr<Irufemi::GameObject> headerObj_;
    std::shared_ptr<Irufemi::GameObject> hpBarBgObj_;
    std::shared_ptr<Irufemi::GameObject> hpGhostBarObj_;
    std::shared_ptr<Irufemi::GameObject> hpFrontBarObj_;
    std::shared_ptr<Irufemi::GameObject> statusSubObj_;

    Irufemi::TextRendererComponent* headerText_ = nullptr;
    Irufemi::SpriteRendererComponent* hpBarBgSprite_ = nullptr;
    Irufemi::SpriteRendererComponent* hpGhostBarSprite_ = nullptr;
    Irufemi::SpriteRendererComponent* hpFrontBarSprite_ = nullptr;
    Irufemi::TextRendererComponent* statusSubText_ = nullptr;

    std::weak_ptr<Irufemi::GameObject> bossObj_;
    BossComponent* cachedBossComp_ = nullptr;
    uint32_t damageListenerId_ = 0;

    float currentHpRatio_ = 1.0f;
    float targetHpRatio_ = 1.0f;
    float ghostHpRatio_ = 1.0f;
    float ghostDelayTimer_ = 0.0f;
    float hitFlashTimer_ = 0.0f;
    bool wasCoreExposed_ = false;
    int32_t lastShieldCount_ = -1;
    int32_t lastHpPercent_ = -1;

    static constexpr float kBarWidth_ = 480.0f;
    static constexpr float kBarHeight_ = 12.0f;
    static constexpr float kGhostDelayDuration_ = 0.35f;

    bool isElementsCreated_ = false;
};
