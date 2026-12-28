#include "Player/PlayerDeathStates.h"
#include "Player/PlayerDamageVisualizerComponent.h"
#include "Player/PlayerThrusterVisualizerComponent.h"
#include "RailMechanics/RailShooterPlayerComponent.h"
#include "Player/GravityPlayerComponent.h"
#include "Combat/EnemyBulletManagerComponent.h"
#include "Combat/BossBulletManagerComponent.h"
#include "Audio/SoundHelper.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Audio/AudioManager.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Renderer/System/Core/BaseModel.h"
#include "Core/Math/MathFunction.h"
#include "Core/Math/Random/Random.h"
#include <algorithm>
#include <cmath>
#include <functional>

#undef min
#undef max

using namespace Irufemi;

namespace {

// --- 演出共通カラー ---
const Irufemi::Vector4 kOverheatPlasmaColor = {0.8f, 1.2f, 3.5f, 1.0f};
const Irufemi::Vector4 kWhiteoutColor = {1.0f, 1.0f, 1.0f, 1.0f};

// --- 1. Meltdown (過熱・振動) ---
constexpr float kBgmFadeOutDuration = 0.25f;
constexpr float kMeltdownDuration = 0.40f;
constexpr float kMeltdownJitterAmplitude = 0.08f;

// --- 2. BlackHole (事象の地平面拡大・急速収縮) ---
constexpr float kBlackHoleDuration = 0.80f;
constexpr float kBlackHoleExpandEndRatio = 0.625f;
constexpr float kBlackHoleImplodeRatio = 1.0f - kBlackHoleExpandEndRatio;
constexpr float kBlackHoleMaxRadius = 0.09f;
constexpr float kSingularityMinRadius = 0.006f;
constexpr float kBlackHoleMaxPullIntensity = 0.30f;
constexpr float kBlackHoleExpandScaleShrink = 0.8f;
constexpr float kBlackHoleExpandMinScale = 0.01f;
constexpr float kBlackHoleImplodeCurvePower = 3.5f;
constexpr float kBlackHoleImplodeStartScale = 0.2f;
constexpr float kBlackHoleImplodeMinScale = 0.001f;

// --- 3. VacuumFreeze (静寂・真空) ---
constexpr float kVacuumFreezeDuration = 0.15f;
constexpr float kVacuumFreezeScale = 0.01f;

// --- 4. SupernovaBurst (臨界突破・最終爆発) ---
constexpr float kSupernovaBurstDuration = 0.75f;
constexpr float kSupernovaBlackHoleStartRadius = 0.018f;
constexpr float kSupernovaBlackHoleRadiusShrink = 0.2f;
constexpr float kSupernovaBlackHolePullIntensity = 0.04f;
constexpr float kSupernovaFlashRatio = 0.10f;
constexpr float kSupernovaPopInRatio = 0.08f;
constexpr float kSupernovaBurstMaxRadius = 2.8f;
constexpr float kSupernovaPeakIntensity = 1.8f;
constexpr float kSupernovaIntensityDecay = 0.20f;
constexpr float kSupernovaBurstChromaticMax = 0.12f;
constexpr float kSupernovaBurstChromaticDecay = 0.40f;

// --- 5. PlasmaAfterglow (白熱残光・ホワイトアウト加速) ---
constexpr float kPlasmaAfterglowDuration = 0.80f;
constexpr float kAfterglowRadiusExpansion = 2.7f;
constexpr float kAfterglowChromaticStart = 0.08f;
constexpr float kAfterglowChromaticDecay = 0.5f;
constexpr float kAfterglowBlackHoleStartRadius = 0.014f;

// --- 6. WhiteoutFade (完全ホワイトアウト維持) ---
constexpr float kWhiteoutFadeDuration = 0.30f;

} // namespace

// ============================================================================
// 1. PlayerDeathStateMeltdown
// ============================================================================

void PlayerDeathStateMeltdown::Enter(PlayerDamageVisualizerComponent* visualizer) {
    if (!visualizer) {
        return;
    }
    stateTimer_ = 0.0f;

    auto go = visualizer->GetGameObject();
    if (!go) {
        return;
    }

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;

    // スラスターおよび配下のVFXを直ちに完全消火
    if (auto thrusterComp = go->GetComponent<PlayerThrusterVisualizerComponent>()) {
        thrusterComp->SetThrusterActive(false);
    }
    for (auto* pe : go->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>()) {
        if (pe) {
            pe->Stop();
        }
    }
    std::function<void(const Irufemi::GameObject&)> disableVfxNodes = [&](const Irufemi::GameObject& node) {
        for (const auto& child : node.GetChildren()) {
            if (!child || child->IsDestroyed()) {
                continue;
            }
            if (child->GetName() == "PlayerThrusterRoot" || child->GetName() == "PlayerVFXRoot") {
                child->SetIsActive(false);
            } else {
                disableVfxNodes(*child);
            }
        }
    };
    disableVfxNodes(*go);

    // 自機コンポーネントを Dying ステートへ移行（入力遮断・姿勢固定）
    if (auto railPlayer = go->GetComponent<RailShooterPlayerComponent>()) {
        railPlayer->SetState(PlayerFlightState::Dying);
    }

    // 周回ガレキ ＆ 画面内敵弾の特異点一括吸引・回収
    if (auto grav = go->GetComponent<GravityPlayerComponent>()) {
        grav->AbsorbOrbitingDebrisToSingularity();
    }
    if (auto bulletMgr = EnemyBulletManagerComponent::GetInstance()) {
        bulletMgr->AbsorbAndClearAllBullets();
    }
    if (auto scene = go->GetScene()) {
        if (auto bossObj = scene->FindGameObject("Boss")) {
            if (auto bossBulletMgr = bossObj->GetComponent<BossBulletManagerComponent>()) {
                bossBulletMgr->ClearAllBullets();
            }
        }
    }

    // HUD（照準・ロックオン）の即時消去
    visualizer->HideInGameHUD();

    // 点滅解除 ＆ 自機を過熱プラズマ（バイオレット〜シアン過熱発光）
    visualizer->SetIsFlashing(false);
    if (Irufemi::BaseModel* model = visualizer->GetTargetModel()) {
        if (!visualizer->IsColorCached()) {
            visualizer->SetOriginalBaseColor(model->GetColor());
            visualizer->SetColorCached(true);
        }
        model->SetColor(kOverheatPlasmaColor);
    }

    // BGMを急速フェードアウト（0.25秒で完全消音）
    if (engine) {
        if (auto am = engine->GetAudioManager()) {
            am->FadeCategoryVolume(AudioCategory::BGM, 0.0f, kBgmFadeOutDuration);
            SoundHelper::Play(GameSE::LaunchCharge);
        }
    }

    // 専用ポストプロセスモード BlackHoleSupernova を PreUI レイヤーに登録 (RAII管理)
    if (ppm) {
        visualizer->SetBlackHoleHandle(
            ppm->ActivateScoped(PostProcessMode::BlackHoleSupernova, PostProcessManager::Layer::PreUI));
        auto& bh = ppm->EditBlackHoleSupernovaParams();
        bh.center = visualizer->GetDeathScreenUV();
        bh.blackHoleRadius = 0.0f;
        bh.blackHolePullIntensity = 0.0f;
        bh.supernovaRadius = 0.0f;
        bh.supernovaIntensity = 0.0f;
        bh.supernovaChromaticRatio = 0.0f;
        bh.supernovaFlashIntensity = 0.0f;

        // 万が一古いフェードが残っていれば初期化
        ppm->RemoveActiveMode(PostProcessMode::Fade);
        ppm->EditFadeParams().intensity = 0.0f;
    }
}

void PlayerDeathStateMeltdown::Update(PlayerDamageVisualizerComponent* visualizer, float dt) {
    if (!visualizer) {
        return;
    }
    stateTimer_ += dt;

    // 【第1幕】0.00s〜0.40s: 装甲の過熱振動と微小Voxel剥離
    float t = std::clamp(stateTimer_ / kMeltdownDuration, 0.0f, 1.0f);

    auto go = visualizer->GetGameObject();
    if (go) {
        if (auto transform = go->GetComponent<Irufemi::TransformComponent>()) {
            float jitter = (1.0f - t) * kMeltdownJitterAmplitude;
            Irufemi::Vector3 shake{Irufemi::Random::GeneratorFloat(-jitter, jitter),
                                   Irufemi::Random::GeneratorFloat(-jitter, jitter),
                                   Irufemi::Random::GeneratorFloat(-jitter, jitter)};
            transform->SetPosition(visualizer->GetOriginalLocalPos() + shake);
        }
    }

    if (stateTimer_ >= kMeltdownDuration) {
        visualizer->ChangeDeathState(std::make_unique<PlayerDeathStateBlackHole>());
    }
}

// ============================================================================
// 2. PlayerDeathStateBlackHole
// ============================================================================

void PlayerDeathStateBlackHole::Enter(PlayerDamageVisualizerComponent* /*visualizer*/) {
    stateTimer_ = 0.0f;
}

void PlayerDeathStateBlackHole::Update(PlayerDamageVisualizerComponent* visualizer, float dt) {
    if (!visualizer) {
        return;
    }
    stateTimer_ += dt;

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;

    // 【第2幕】0.35s〜1.15s (0.80秒間): 事象の地平面拡大 ➔ 急速重力収縮（インプロージョン）
    float t = std::clamp(stateTimer_ / kBlackHoleDuration, 0.0f, 1.0f);

    auto go = visualizer->GetGameObject();

    // 前半（0.00s〜0.50s / t: 0.0〜0.625）: ブラックホール拡大
    if (t <= kBlackHoleExpandEndRatio) {
        float tExpand = t / kBlackHoleExpandEndRatio;
        if (ppm) {
            auto& bh = ppm->EditBlackHoleSupernovaParams();
            bh.center = visualizer->GetDeathScreenUV();
            bh.blackHoleRadius = kBlackHoleMaxRadius * std::sin(tExpand * Irufemi::Math::PIDiv2);
            bh.blackHolePullIntensity = kBlackHoleMaxPullIntensity * tExpand;
        }

        if (go) {
            if (auto transform = go->GetComponent<Irufemi::TransformComponent>()) {
                float scaleFactor = std::pow(1.0f - tExpand * kBlackHoleExpandScaleShrink, 2.0f);
                transform->SetScale(visualizer->GetOriginalScale() * (std::max)(scaleFactor, kBlackHoleExpandMinScale));
            }
        }
    }
    // 後半（0.50s〜0.80s / t: 0.625〜1.0）: 極小特異点へ急激に凝縮（インプロージョン）
    else {
        float tImplode = (t - kBlackHoleExpandEndRatio) / kBlackHoleImplodeRatio;
        float implodeCurve = std::pow(1.0f - tImplode, kBlackHoleImplodeCurvePower);
        if (ppm) {
            auto& bh = ppm->EditBlackHoleSupernovaParams();
            bh.center = visualizer->GetDeathScreenUV();
            bh.blackHoleRadius = kSingularityMinRadius + (kBlackHoleMaxRadius - kSingularityMinRadius) * implodeCurve;
            bh.blackHolePullIntensity = kBlackHoleMaxPullIntensity * implodeCurve;
        }

        if (go) {
            if (auto transform = go->GetComponent<Irufemi::TransformComponent>()) {
                float scaleFactor = (1.0f - tImplode) * kBlackHoleImplodeStartScale;
                transform->SetScale(visualizer->GetOriginalScale() *
                                    (std::max)(scaleFactor, kBlackHoleImplodeMinScale));
            }
        }
    }

    if (stateTimer_ >= kBlackHoleDuration) {
        visualizer->ChangeDeathState(std::make_unique<PlayerDeathStateVacuumFreeze>());
    }
}

// ============================================================================
// 3. PlayerDeathStateVacuumFreeze
// ============================================================================

void PlayerDeathStateVacuumFreeze::Enter(PlayerDamageVisualizerComponent* visualizer) {
    stateTimer_ = 0.0f;
    if (!visualizer) {
        return;
    }

    // 極小スケールで完全固定（完全な静寂・真空）
    auto go = visualizer->GetGameObject();
    if (go) {
        if (auto transform = go->GetComponent<Irufemi::TransformComponent>()) {
            transform->SetScale(visualizer->GetOriginalScale() * kVacuumFreezeScale);
        }
    }
}

void PlayerDeathStateVacuumFreeze::Update(PlayerDamageVisualizerComponent* visualizer, float dt) {
    if (!visualizer) {
        return;
    }
    stateTimer_ += dt;

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;
    if (ppm) {
        auto& bh = ppm->EditBlackHoleSupernovaParams();
        bh.center = visualizer->GetDeathScreenUV();
        bh.blackHoleRadius = kSingularityMinRadius;
        bh.blackHolePullIntensity = 0.0f;
    }

    // 【幕間】0.15秒間: 極小特異点での完全な静寂・タメ
    if (stateTimer_ >= kVacuumFreezeDuration) {
        visualizer->ChangeDeathState(std::make_unique<PlayerDeathStateSupernovaBurst>());
    }
}

// ============================================================================
// 4. PlayerDeathStateSupernovaBurst
// ============================================================================

void PlayerDeathStateSupernovaBurst::Enter(PlayerDamageVisualizerComponent* visualizer) {
    stateTimer_ = 0.0f;
    if (visualizer) {
        visualizer->TriggerSupernovaExplosion();
    }
}

void PlayerDeathStateSupernovaBurst::Update(PlayerDamageVisualizerComponent* visualizer, float dt) {
    if (!visualizer) {
        return;
    }
    stateTimer_ += dt;

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;

    // [Phase 3] 0.75秒間: 臨界突破・最終爆発演出
    if (ppm) {
        auto& bh = ppm->EditBlackHoleSupernovaParams();
        bh.center = visualizer->GetDeathScreenUV();

        float t = std::clamp(stateTimer_ / kSupernovaBurstDuration, 0.0f, 1.0f);

        bh.blackHoleRadius = kSupernovaBlackHoleStartRadius * (1.0f - t * kSupernovaBlackHoleRadiusShrink);
        bh.blackHolePullIntensity = kSupernovaBlackHolePullIntensity;

        // ホワイトフラッシュ
        bh.supernovaFlashIntensity = (t < kSupernovaFlashRatio) ? (1.0f - t / kSupernovaFlashRatio) : 0.0f;
        float popInCurve = (t < kSupernovaPopInRatio) ? (t / kSupernovaPopInRatio) : 1.0f;

        bh.supernovaRadius = t * kSupernovaBurstMaxRadius;
        bh.supernovaIntensity = kSupernovaPeakIntensity * popInCurve * (1.0f - t * kSupernovaIntensityDecay);
        bh.supernovaChromaticRatio =
            kSupernovaBurstChromaticMax * popInCurve * (1.0f - t * kSupernovaBurstChromaticDecay);
    }

    if (stateTimer_ >= kSupernovaBurstDuration) {
        visualizer->ChangeDeathState(std::make_unique<PlayerDeathStatePlasmaAfterglow>());
    }
}

// ============================================================================
// 5. PlayerDeathStatePlasmaAfterglow
// ============================================================================

void PlayerDeathStatePlasmaAfterglow::Enter(PlayerDamageVisualizerComponent* visualizer) {
    stateTimer_ = 0.0f;
    if (!visualizer) {
        return;
    }

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;
    if (ppm) {
        visualizer->SetDeathFadeHandle(ppm->ActivateScoped(PostProcessMode::Fade, PostProcessManager::Layer::PreUI));
        ppm->EditFadeParams().color = kWhiteoutColor;
        ppm->EditFadeParams().intensity = 0.0f;
    }
}

void PlayerDeathStatePlasmaAfterglow::Update(PlayerDamageVisualizerComponent* visualizer, float dt) {
    if (!visualizer) {
        return;
    }
    stateTimer_ += dt;

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;

    // 【第4幕】0.80秒間: 白熱流体が画面を飲み込みホワイトアウトへ加速
    if (ppm) {
        auto& bh = ppm->EditBlackHoleSupernovaParams();
        bh.center = visualizer->GetDeathScreenUV();

        float t = std::clamp(stateTimer_ / kPlasmaAfterglowDuration, 0.0f, 1.0f);

        bh.supernovaRadius = kSupernovaBurstMaxRadius + t * kAfterglowRadiusExpansion;
        bh.supernovaIntensity = kSupernovaPeakIntensity;
        bh.supernovaChromaticRatio = kAfterglowChromaticStart * (1.0f - t * kAfterglowChromaticDecay);
        bh.blackHoleRadius = kAfterglowBlackHoleStartRadius * (1.0f - t);
        bh.supernovaFlashIntensity = 0.0f;

        ppm->EditFadeParams().color = kWhiteoutColor;
        ppm->EditFadeParams().intensity = t;
    }

    if (stateTimer_ >= kPlasmaAfterglowDuration) {
        visualizer->ChangeDeathState(std::make_unique<PlayerDeathStateWhiteoutFade>());
    }
}

// ============================================================================
// 6. PlayerDeathStateWhiteoutFade
// ============================================================================

void PlayerDeathStateWhiteoutFade::Enter(PlayerDamageVisualizerComponent* visualizer) {
    stateTimer_ = 0.0f;
    if (!visualizer) {
        return;
    }

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;
    if (ppm) {
        visualizer->SetDeathFadeHandle(ppm->ActivateScoped(PostProcessMode::Fade, PostProcessManager::Layer::PreUI));
        ppm->EditFadeParams().color = kWhiteoutColor;
    }
}

void PlayerDeathStateWhiteoutFade::Update(PlayerDamageVisualizerComponent* visualizer, float dt) {
    if (!visualizer) {
        return;
    }
    stateTimer_ += dt;

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;
    if (ppm) {
        ppm->EditFadeParams().color = kWhiteoutColor;
        ppm->EditFadeParams().intensity = 1.0f;

        auto& bh = ppm->EditBlackHoleSupernovaParams();
        bh.center = visualizer->GetDeathScreenUV();
        bh.supernovaIntensity = 0.0f;
        bh.blackHoleRadius = 0.0f;
        bh.supernovaFlashIntensity = 0.0f;
    }

    if (stateTimer_ >= kWhiteoutFadeDuration) {
        visualizer->ChangeDeathState(std::make_unique<PlayerDeathStateCompleted>());
    }
}

// ============================================================================
// 7. PlayerDeathStateCompleted
// ============================================================================

void PlayerDeathStateCompleted::Enter(PlayerDamageVisualizerComponent* visualizer) {
    if (!visualizer) {
        return;
    }

    auto engine = visualizer->GetEngine();
    auto ppm = engine ? engine->GetPostProcessManager() : nullptr;
    if (ppm) {
        ppm->EditFadeParams().intensity = 1.0f;
        visualizer->ReleaseBlackHoleHandle();
    }

    visualizer->InvokeDeathCompletedCallback();
}

void PlayerDeathStateCompleted::Update(PlayerDamageVisualizerComponent* /*visualizer*/, float /*dt*/) {
    // 完了後は静止
}
