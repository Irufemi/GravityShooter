#include "Framework/Component/Effect/ScreenEffectComponent.h"
#include <cstdint>
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/Ease.h"
#include <algorithm>

namespace Irufemi {

namespace {
// 互換性フォールバック用ダミー静的インスタンス
PostProcessManager::GlitchParams sDummyGlitch{};
PostProcessManager::VignetteParams sDummyVignette{};
PostProcessManager::ChromaticAberrationParams sDummyChromatic{};
PostProcessManager::RadialBlurParams sDummyRadialBlur{};
} // namespace

ScreenEffectComponent::ScreenEffectComponent() {}

ScreenEffectComponent::~ScreenEffectComponent() {
    OnDestroy();
}

void ScreenEffectComponent::OnDestroy() {
    Stop();
}

void ScreenEffectComponent::Initialize() {
    EnsureDriver();
}

void ScreenEffectComponent::EnsureDriver() {
    if (!driver_ && mode_ != PostProcessMode::None) {
        driver_ = ScreenEffectDriverFactory::CreateDriver(mode_);
    }
}

void ScreenEffectComponent::SetMode(PostProcessMode mode) {
    // モード切り替え時は再生中のエフェクトを停止してから対応ドライバを生成
    if (mode_ != mode || !driver_) {
        if (isPlaying_) {
            Stop();
        }
        mode_ = mode;
        driver_ = ScreenEffectDriverFactory::CreateDriver(mode_);
    }
}

void ScreenEffectComponent::Play() {
    auto engine = GetEngine();
    if (!engine || !engine->GetPostProcessManager()) {
        return;
    }

    EnsureDriver();
    if (isPlaying_) {
        // 既に再生中の再呼び出し時は、元のベースパラメータとモード状態を保持したままウェイトのみ再点火する
        currentWeight_ = 1.0f;
        return;
    }

    auto* ppm = engine->GetPostProcessManager();

    // 停止時に元へ戻せるよう現在のベースパラメータを退避し、未有効ならモードを追加
    if (driver_) {
        driver_->CacheBaseParams(ppm);
    }

    currentWeight_ = 1.0f;
    isPlaying_ = true;

    wasModeActiveBeforePlay_ = ppm->HasActiveMode(mode_, PostProcessManager::Layer::PreUI);
    if (!wasModeActiveBeforePlay_ && mode_ != PostProcessMode::None) {
        ppm->AddActiveMode(mode_, PostProcessManager::Layer::PreUI);
    }
}

void ScreenEffectComponent::Stop() {
    if (!isPlaying_) {
        return;
    }
    isPlaying_ = false;
    currentWeight_ = 0.0f;

    // 再生開始前に退避したベースパラメータを復元し、一時追加したモードを解除
    auto engine = GetEngine();
    if (engine && engine->GetPostProcessManager()) {
        auto* ppm = engine->GetPostProcessManager();
        if (driver_) {
            driver_->RestoreBaseParams(ppm);
        }
        if (!wasModeActiveBeforePlay_ && mode_ != PostProcessMode::None) {
            ppm->RemoveActiveMode(mode_, PostProcessManager::Layer::PreUI);
        }
    }
}

void ScreenEffectComponent::Update() {
    if (!isPlaying_) {
        return;
    }

    auto engine = GetEngine();
    if (!engine || !engine->GetPostProcessManager()) {
        return;
    }

    if (duration_ <= 0.0f) {
        Stop();
        return;
    }

    // 経過時間に応じてウェイトを減衰させ、0以下で終了
    float dt = engine->GetGameDeltaTime();
    currentWeight_ -= dt / duration_;

    if (currentWeight_ <= 0.0f) {
        Stop();
        return;
    }

    auto* ppm = engine->GetPostProcessManager();

    // Weightに基づいたEaseOut補間処理
    float t = EaseOutQuad(currentWeight_);
    if (driver_) {
        driver_->ApplyInterpolation(ppm, t); // ドライバを介した多態的な補間適用
    }
}

nlohmann::json ScreenEffectComponent::Serialize() {
    nlohmann::json j = Component::Serialize();
    j["mode"] = static_cast<int32_t>(mode_);
    j["duration"] = duration_;

    // アクティブなドライバ固有のパラメータをトップレベルへマージ
    if (driver_) {
        nlohmann::json driverJson = driver_->Serialize();
        j.update(driverJson);
    }

    return j;
}

void ScreenEffectComponent::Deserialize(const nlohmann::json& j) {
    Component::Deserialize(j);
    // モードと再生時間を復元し、対応するドライバを生成して固有パラメータを読み込む
    if (j.contains("mode") && j["mode"].is_number_integer()) {
        SetMode(static_cast<PostProcessMode>(j["mode"].get<int32_t>()));
    }
    if (j.contains("duration") && j["duration"].is_number()) {
        duration_ = j["duration"].get<float>();
    }

    EnsureDriver();
    if (driver_) {
        driver_->Deserialize(j);
    }
}

std::shared_ptr<Component> ScreenEffectComponent::Clone() {
    auto clone = std::make_shared<ScreenEffectComponent>();
    clone->CopyPropertiesFrom(this);
    clone->mode_ = this->mode_;
    clone->duration_ = this->duration_;
    if (this->driver_) {
        clone->driver_ = this->driver_->Clone();
    }
    return clone;
}

// ============================================================================
// 既存 API 互換レイヤー
// ============================================================================
void ScreenEffectComponent::SetTargetGlitchParams(const PostProcessManager::GlitchParams& params) {
    if (!driver_ || mode_ != PostProcessMode::Glitch) {
        SetMode(PostProcessMode::Glitch);
    }
    if (auto* d = dynamic_cast<GlitchEffectDriver*>(driver_.get())) {
        d->SetTargetParams(params);
    }
}

PostProcessManager::GlitchParams& ScreenEffectComponent::EditTargetGlitchParams() {
    if (!driver_ || mode_ != PostProcessMode::Glitch) {
        SetMode(PostProcessMode::Glitch);
    }
    if (auto* d = dynamic_cast<GlitchEffectDriver*>(driver_.get())) {
        return d->EditTargetParams();
    }
    return sDummyGlitch;
}

const PostProcessManager::GlitchParams& ScreenEffectComponent::GetTargetGlitchParams() const {
    if (auto* d = dynamic_cast<GlitchEffectDriver*>(driver_.get())) {
        return d->GetTargetParams();
    }
    return sDummyGlitch;
}

void ScreenEffectComponent::SetTargetVignetteParams(const PostProcessManager::VignetteParams& params) {
    if (!driver_ || mode_ != PostProcessMode::Vignette) {
        SetMode(PostProcessMode::Vignette);
    }
    if (auto* d = dynamic_cast<VignetteEffectDriver*>(driver_.get())) {
        d->SetTargetParams(params);
    }
}

PostProcessManager::VignetteParams& ScreenEffectComponent::EditTargetVignetteParams() {
    if (!driver_ || mode_ != PostProcessMode::Vignette) {
        SetMode(PostProcessMode::Vignette);
    }
    if (auto* d = dynamic_cast<VignetteEffectDriver*>(driver_.get())) {
        return d->EditTargetParams();
    }
    return sDummyVignette;
}

const PostProcessManager::VignetteParams& ScreenEffectComponent::GetTargetVignetteParams() const {
    if (auto* d = dynamic_cast<VignetteEffectDriver*>(driver_.get())) {
        return d->GetTargetParams();
    }
    return sDummyVignette;
}

void ScreenEffectComponent::SetTargetChromaticAberrationParams(
    const PostProcessManager::ChromaticAberrationParams& params) {
    if (!driver_ || mode_ != PostProcessMode::ChromaticAberration) {
        SetMode(PostProcessMode::ChromaticAberration);
    }
    if (auto* d = dynamic_cast<ChromaticAberrationEffectDriver*>(driver_.get())) {
        d->SetTargetParams(params);
    }
}

PostProcessManager::ChromaticAberrationParams& ScreenEffectComponent::EditTargetChromaticAberrationParams() {
    if (!driver_ || mode_ != PostProcessMode::ChromaticAberration) {
        SetMode(PostProcessMode::ChromaticAberration);
    }
    if (auto* d = dynamic_cast<ChromaticAberrationEffectDriver*>(driver_.get())) {
        return d->EditTargetParams();
    }
    return sDummyChromatic;
}

const PostProcessManager::ChromaticAberrationParams& ScreenEffectComponent::GetTargetChromaticAberrationParams() const {
    if (auto* d = dynamic_cast<ChromaticAberrationEffectDriver*>(driver_.get())) {
        return d->GetTargetParams();
    }
    return sDummyChromatic;
}

void ScreenEffectComponent::SetTargetRadialBlurParams(const PostProcessManager::RadialBlurParams& params) {
    if (!driver_ || mode_ != PostProcessMode::RadialBlur) {
        SetMode(PostProcessMode::RadialBlur);
    }
    if (auto* d = dynamic_cast<RadialBlurEffectDriver*>(driver_.get())) {
        d->SetTargetParams(params);
    }
}

PostProcessManager::RadialBlurParams& ScreenEffectComponent::EditTargetRadialBlurParams() {
    if (!driver_ || mode_ != PostProcessMode::RadialBlur) {
        SetMode(PostProcessMode::RadialBlur);
    }
    if (auto* d = dynamic_cast<RadialBlurEffectDriver*>(driver_.get())) {
        return d->EditTargetParams();
    }
    return sDummyRadialBlur;
}

const PostProcessManager::RadialBlurParams& ScreenEffectComponent::GetTargetRadialBlurParams() const {
    if (auto* d = dynamic_cast<RadialBlurEffectDriver*>(driver_.get())) {
        return d->GetTargetParams();
    }
    return sDummyRadialBlur;
}

} // namespace Irufemi
