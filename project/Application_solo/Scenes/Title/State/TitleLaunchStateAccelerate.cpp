#include "TitleLaunchStateAccelerate.h"
#include "TitleLaunchStateBreak.h"
#include "Scenes/Title/TitleSceneDirectorComponent.h"
#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include "Framework/Component/Camera/CameraComponent.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Core/System/IrufemiEngine.h"
#include "Audio/AudioManager.h"
#include "Core/Math/MathFunction.h"
#include <algorithm>
#include <cmath>

namespace {
    // 突入モーション遷移時間（秒）
    constexpr float kLaunchPoseTransitionDuration = 0.15f;

    // マイクロフリーズ（予兆）シェイク設定
    constexpr float kFreezeShakeAmplitude = 0.035f;
    constexpr float kFreezeShakeFrequency = 28.0f;

    // マイクロフリーズ中の機体微震動設定
    constexpr float kFreezeJitterFreqX = 160.0f;
    constexpr float kFreezeJitterAmpX = 0.015f;
    constexpr float kFreezeJitterFreqY = 130.0f;
    constexpr float kFreezeJitterAmpY = 0.008f;
    constexpr float kFreezeJitterRollScale = 2.0f;

    // 自機加速軌道パラメータ
    constexpr float kShipPullbackOffsetZ = 0.45f;
    constexpr float kShipBoostDistanceZ = 70.0f;
    constexpr float kShipSingularityTargetY = 0.52f;

    // カメラ・演出パラメータ
    constexpr float kCameraDollyDistanceZ = 28.0f;
    constexpr float kCameraExtraFovDeg = 18.0f;
    constexpr float kThrusterScaleZStart = 1.2f;
    constexpr float kThrusterScaleZEnd = 2.4f;
    constexpr float kNebulaSwirlMaxMultiplier = 2.2f;

    // 小惑星ブラストウェーブ散開・回転パラメータ
    constexpr float kAsteroidBlastVelocityScale = 1.8f;
    constexpr float kAsteroidRotationSpeedX = 3.5f;
    constexpr float kAsteroidRotationSpeedY = 5.0f;
}

void TitleLaunchStateAccelerate::Enter(TitleSceneDirectorComponent* director) {
    if (!director) {
        return;
    }

    // 1. チャージSEの強制停止（真空の静寂を作り出す）
    director->StopChargeVoice();

    // 2. 臨界蓄圧（マイクロフリーズ）開始：直ちにガレキ破砕せず、0.15秒のタメを作る
    director->SetMicroFreezing(true);
    director->SetFreezeTimer(0.0f);
    director->SetTriggeredRelease(false);

    // 足首オフセット完全解除＆飛行ポーズ・前傾100%保証
    director->SetIdleFootFloatWeight(0.0f);
    director->SetLaunchPitchWeight(1.0f);
    director->TransitionToLaunchPose(kLaunchPoseTransitionDuration);

    // 自機スラスターノズル内のGPUパーティクルを瞬間オーバードライブ再点火
    if (auto thruster = director->GetThrusterObject().lock()) {
        auto emitters = thruster->GetComponentsInChildren<Irufemi::ParticleEmitterComponent>();
        for (auto pe : emitters) {
            pe->Restart(false);
        }
    }

    // 予兆としての単発衝撃インパルス（振幅 0.035m の瞬間シェイク）
    if (auto camObj = director->GetCameraObject().lock()) {
        if (auto shake = camObj->GetComponent<Irufemi::CameraShakeComponent>()) {
            shake->PlayShakeSeconds(kFreezeShakeAmplitude, TitleSceneDirectorComponent::kDurationFreeze_, kFreezeShakeFrequency);
        }
    }
}

void TitleLaunchStateAccelerate::Update(TitleSceneDirectorComponent* director, float dt) {
    if (!director) {
        return;
    }

    float stateTimer = director->GetLaunchStateTimer();
    auto shipTransform = director->GetShipTransform();
    auto cameraTransform = director->GetCameraTransform();
    auto camComp = director->GetCameraComponent();
    const auto& initialShipPos = director->GetInitialShipPos();
    const auto& initialCameraPos = director->GetInitialCameraPos();

    // --- 臨界蓄圧（マイクロフリーズ・身震い）制御 ---
    if (director->IsMicroFreezing()) {
        director->AddFreezeTimer(dt);

        // 0.15秒間はすでに画面中央(X=0.0)で奥を向き切った飛行フォームのまま、超推力解放直前の微細な身震いのみを重畳
        if (director->GetFreezeTimer() < TitleSceneDirectorComponent::kDurationFreeze_) {
            if (shipTransform) {
                float timer = director->GetFreezeTimer();
                float jitterX = std::sin(timer * kFreezeJitterFreqX) * kFreezeJitterAmpX;
                float jitterY = std::cos(timer * kFreezeJitterFreqY) * kFreezeJitterAmpY;
                shipTransform->SetPosition({jitterX, initialShipPos.y + jitterY, initialShipPos.z - kShipPullbackOffsetZ});
                shipTransform->SetRotationQuat(Irufemi::Math::ToQuaternionFromEuler({0.0f, 0.0f, jitterX * kFreezeJitterRollScale}));
            }
            return; // フリーズ待機（前進加速・破砕展開を一時保留）
        }

        // 臨界解放マイルストーンを発火（爆発・Voxel破砕・重力パルス・多重SE・カメラシェイク）
        director->TriggerImpactRelease();
        director->TriggerShipGravityPulse();
    }

    // フリーズ解除後の実効加速時間
    float effectiveTimer = stateTimer - TitleSceneDirectorComponent::kDurationFreeze_;
    float p2 = std::clamp(effectiveTimer / (TitleSceneDirectorComponent::kDurationAccelerate_ -
                                            TitleSceneDirectorComponent::kDurationFreeze_),
                          0.0f, 1.0f);
    float accelCurve = p2 * p2 * p2 * p2; // 4次急加速曲線（初速ゼロから猛烈な爆発的射出）

    // 自機の超推力突進（画面中央 X=0.0 から奥の特異点 Y=0.52 へ向けて一直線に急加速突入）
    if (shipTransform) {
        float boostZ = initialShipPos.z - kShipPullbackOffsetZ + accelCurve * kShipBoostDistanceZ;
        float targetY = std::lerp(initialShipPos.y, kShipSingularityTargetY, accelCurve);
        shipTransform->SetPosition({0.0f, targetY, boostZ});
        shipTransform->SetRotationQuat(Irufemi::Math::IdentityQuaternion());
    }

    // カメラ滑らかドリーイン（自機を見送りつつ衝撃波に乗って前進）
    if (cameraTransform) {
        float camDollyZ = initialCameraPos.z + accelCurve * kCameraDollyDistanceZ;
        cameraTransform->SetPosition({initialCameraPos.x, initialCameraPos.y, camDollyZ});
    }

    // 動的FOV（ワープスピード効果）: 加速に合わせて自然にワイドに広がる
    if (camComp) {
        float extraFov = Irufemi::Math::ToRadian(kCameraExtraFovDeg) * (p2 * p2);
        camComp->SetFovAngleY(director->GetInitialCameraFov() + extraFov);
    }

    // スラスター急伸長
    director->SetTargetThrusterScaleZ(std::lerp(kThrusterScaleZStart, kThrusterScaleZEnd, p2));

    // 星雲渦の連動加速（自機の加速に伴い、角運動量注入で渦の回転が立ち上がる）
    if (auto nebulaComp = director->GetNebulaComponent()) {
        nebulaComp->SetSwirlMultiplier(std::lerp(1.0f, kNebulaSwirlMaxMultiplier, accelCurve));
    }

    // 遠景・中景小惑星群のスラスター衝撃波散開（Blast Wave）更新
    for (auto& ast : director->GetAsteroidInstances()) {
        if (ast.blastVelocity.x != 0.0f || ast.blastVelocity.y != 0.0f || ast.blastVelocity.z != 0.0f) {
            ast.currentPos.x += ast.blastVelocity.x * dt * p2 * kAsteroidBlastVelocityScale;
            ast.currentPos.y += ast.blastVelocity.y * dt * p2 * kAsteroidBlastVelocityScale;
            ast.currentPos.z += ast.blastVelocity.z * dt * p2 * kAsteroidBlastVelocityScale;
            ast.rotation.x += dt * kAsteroidRotationSpeedX;
            ast.rotation.y += dt * kAsteroidRotationSpeedY;
        }
    }

    // 状態遷移判定
    if (stateTimer >= TitleSceneDirectorComponent::kDurationAccelerate_) {
        director->ChangeState(std::make_unique<TitleLaunchStateBreak>());
    }
}
