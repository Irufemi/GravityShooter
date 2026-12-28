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
    BossStatusHUDComponent();
    ~BossStatusHUDComponent() override;

    void Initialize() override;
    void Start() override;
    void Update() override;
    void OnDestroy() override;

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
    void EnsureUIElements();
    void BindBossComponent();
    void UnbindBossComponent();
    void UpdateLayout();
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
