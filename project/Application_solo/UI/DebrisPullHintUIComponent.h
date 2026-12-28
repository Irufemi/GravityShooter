#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector2.h"
#include <memory>
#include <string>

namespace Irufemi {
class BaseScene;
class GameObject;
class Primitive2DRendererComponent;
class TextRendererComponent;
} // namespace Irufemi

class DebrisManagerComponent;
class GravityPlayerComponent;
class PlayerTargetingComponent;
class RailShooterPlayerComponent;
class PlayerHealthComponent;
class SpotlightFocusUIComponent;

/**
 * @class DebrisPullHintUIComponent
 * @brief 通常プレイ中に「次に [E / LT] で捕捉される最優先ガレキ」へ
 *        FCS質量スキャン枠（極細ひし形＋[E]ラベル）を表示するコックピットセンサーUI
 * @details 丸系のレティクル・ロックオンマーカーと図形言語を分離し、
 *          未回収ガレキの3Dモデル自体は発光させずに視認性と優しさを両立します。
 */
class DebrisPullHintUIComponent : public Irufemi::Component {
public:
    DebrisPullHintUIComponent() = default;
    ~DebrisPullHintUIComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;

    std::string GetComponentName() const override {
        return "DebrisPullHintUIComponent";
    }

    /// @brief シーン上に存在する DebrisPullHintUIComponent を取得（未存在時は自動生成）
    static DebrisPullHintUIComponent* GetOrCreate(Irufemi::BaseScene* scene);

private:
    void EnsureUIElements();
    void CacheSceneRefs();
    void SetVisualActive(bool active);

    std::weak_ptr<Irufemi::GameObject> containerObj_;
    std::shared_ptr<Irufemi::GameObject> diamondObj_;
    std::shared_ptr<Irufemi::GameObject> keyLabelObj_;

    Irufemi::Primitive2DRendererComponent* diamondRenderer_ = nullptr;
    Irufemi::TextRendererComponent* keyLabelText_ = nullptr;

    std::weak_ptr<Irufemi::GameObject> playerObj_;
    std::weak_ptr<Irufemi::GameObject> debrisMgrObj_;
    std::weak_ptr<Irufemi::GameObject> spotlightObj_;
    DebrisManagerComponent* debrisMgr_ = nullptr;
    GravityPlayerComponent* gravityPlayer_ = nullptr;
    PlayerTargetingComponent* targetingComp_ = nullptr;
    RailShooterPlayerComponent* railPlayer_ = nullptr;
    PlayerHealthComponent* healthComp_ = nullptr;
    SpotlightFocusUIComponent* spotlight_ = nullptr;

    Irufemi::Vector2 smoothedUiPos_{0.0f, 0.0f};
    bool hasSmoothedPos_ = false;
    float pulseTime_ = 0.0f;
    bool isElementsCreated_ = false;
    bool isVisualActive_ = false;
    bool isShowingStealHint_ = false;
};
