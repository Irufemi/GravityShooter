#include "TitleLaunchStateCharge.h"
#include "TitleLaunchStateAccelerate.h"
#include "Scenes/Title/TitleSceneDirectorComponent.h"
#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include "Framework/Component/Audio/AudioSourceComponent.h"
#include "Framework/Component/Camera/CameraComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Math/MathFunction.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundHelper.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/GameObject/GameObject.h"
#include <algorithm>
#include <cmath>

using namespace Irufemi;

namespace {

constexpr float kLaunchPoseBlendDuration = 0.70f;
constexpr float kChargeSeVolume = 0.95f;
constexpr float kInitialBgmVolume = 0.70f;
constexpr float kChargeBackDistanceZ = 0.45f;
constexpr float kChargeArcHeightY = 0.12f;
constexpr float kChargeJitterMaxAmplitude = 0.004f;
constexpr float kChargeJitterFreqX = 90.0f;
constexpr float kChargeJitterFreqY = 110.0f;
constexpr float kIdleFootFadeEndRatio = 0.60f;
constexpr float kLaunchPitchEndRatio = 0.78f;
constexpr float kTargetThrusterScaleZ = 0.35f;
constexpr float kBgmFadeExponent = 1.5f;

} // namespace

void TitleLaunchStateCharge::Enter(TitleSceneDirectorComponent* director) {
    if (!director) {
        return;
    }

    auto shipTransform = director->GetShipTransform();
    if (shipTransform) {
        director->SetLaunchStartRot(shipTransform->GetRotation());
        director->SetLaunchStartRotQuat(shipTransform->GetRotationQuat());
    } else {
        director->SetLaunchStartRot(director->GetInitialShipRot());
        director->SetLaunchStartRotQuat(director->GetInitialShipRotQuat());
    }

    // 決定直後から Standing Idle -> Flying.gltf へのロング・クロスフェードを開始し、
    // 旋回・前傾・手足展開を一繋がりの自然な動作として同期させる
    director->SetLaunchPitchWeight(0.0f);
    director->TransitionToLaunchPose(kLaunchPoseBlendDuration);

    // 出撃SE再生（Springin' Sound Stock 製「気を溜める1」によるエネルギー充填・タメ）
    if (auto engine = director->GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            if (!director->GetChargeSePath().empty()) {
                const auto* fbDesc = SoundHelper::GetDescriptor(GameSE::PlayerBoost);
                std::string fallbackPath = fbDesc ? fbDesc->path : "";
                auto voice =
                    am->PlayByFile(director->GetChargeSePath(), kChargeSeVolume, 1.0f, AudioCategory::SE, fallbackPath);
                director->SetChargeVoiceInstance(voice);
            }
        }
    }

    // タイトルBGMの音量をキャッシュ（即座に停止せず、Charge進行に合わせて対数フェードアウト）
    if (auto scene = director->GetScene()) {
        if (auto bgmObj = scene->FindGameObject("BGMPlayer")) {
            if (auto audioSource = bgmObj->GetComponent<Irufemi::AudioSourceComponent>()) {
                director->SetInitialBgmVolume(kInitialBgmVolume);
            }
        }
    }
}

void TitleLaunchStateCharge::Update(TitleSceneDirectorComponent* director, float dt) {
    (void)dt;
    if (!director) {
        return;
    }

    float stateTimer = director->GetLaunchStateTimer();
    float p1 = std::clamp(stateTimer / TitleSceneDirectorComponent::kDurationCharge_, 0.0f, 1.0f);
    // EaseInOutSine で開始から完了(p1=1.0)までに100%奥の特異点方向へ滑らかに向き切る
    float sineEase = 0.5f - 0.5f * std::cos(p1 * Irufemi::Math::PI);

    auto shipTransform = director->GetShipTransform();
    const auto& initialShipPos = director->GetInitialShipPos();
    const auto& launchStartRotQuat = director->GetLaunchStartRotQuat();

    // カメラ目線待機から奥の特異点方向(IdentityQuaternion)へ純粋SLERPで振り返りつつ、
    // 旋回と一体で画面中央(X=0.0)へふわっと弧を描いて回り込みながらタメを作る
    if (shipTransform) {
        float curX = std::lerp(initialShipPos.x, 0.0f, sineEase);
        float backZ = initialShipPos.z - sineEase * kChargeBackDistanceZ;
        float arcY = std::sin(p1 * Irufemi::Math::PI) * kChargeArcHeightY;
        // 終盤の臨界点直前のみ微細なエネルギー凝縮ジッターを付与
        float jitterAmp = p1 * p1 * p1 * kChargeJitterMaxAmplitude;
        float jitterX = std::sin(stateTimer * kChargeJitterFreqX) * jitterAmp;
        float jitterY = std::cos(stateTimer * kChargeJitterFreqY) * jitterAmp;

        shipTransform->SetPosition({curX + jitterX, initialShipPos.y + arcY + jitterY, backZ});
        shipTransform->SetRotationQuat(
            Irufemi::Math::Slerp(launchStartRotQuat, Irufemi::Math::IdentityQuaternion(), sineEase));
    }

    // 待機時の足首オフセットを前半でスーッと抜きつつ、Hips前傾をクロスフェード(0.70s)と完全同期して滑らかに補間
    director->SetIdleFootFloatWeight(1.0f - std::clamp(p1 / kIdleFootFadeEndRatio, 0.0f, 1.0f));
    float pitchT = std::clamp(p1 / kLaunchPitchEndRatio, 0.0f, 1.0f);
    float pitchWeight = pitchT * pitchT * (3.0f - 2.0f * pitchT); // SmoothStep
    director->SetLaunchPitchWeight(pitchWeight);

    director->SetTargetThrusterScaleZ(kTargetThrusterScaleZ);

    if (auto camComp = director->GetCameraComponent()) {
        camComp->SetFovAngleY(director->GetInitialCameraFov());
    }

    // BGMシネマティック・フェードアウト（1.5乗の対数減衰で美しく消去）
    if (auto scene = director->GetScene()) {
        if (auto bgmObj = scene->FindGameObject("BGMPlayer")) {
            if (auto audioSource = bgmObj->GetComponent<Irufemi::AudioSourceComponent>()) {
                float fadeT = std::pow(1.0f - p1, kBgmFadeExponent);
                audioSource->SetVolume(director->GetInitialBgmVolume() * fadeT);
                if (p1 >= 1.0f) {
                    audioSource->Stop();
                }
            }
        }
    }

    // 状態遷移判定
    if (stateTimer >= TitleSceneDirectorComponent::kDurationCharge_) {
        director->ChangeState(std::make_unique<TitleLaunchStateAccelerate>());
    }
}
