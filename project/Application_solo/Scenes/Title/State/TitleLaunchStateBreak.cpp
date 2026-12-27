#include "TitleLaunchStateBreak.h"
#include "TitleLaunchStateAfterglow.h"
#include "Scenes/Title/TitleSceneDirectorComponent.h"
#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include "Framework/Component/Camera/CameraComponent.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Math/MathFunction.h"
#include "Audio/AudioManager.h"
#include <algorithm>
#include <cmath>

using namespace Irufemi;

namespace {

// 衝撃波・星雲パラメータ
const Irufemi::Vector2 kWallImpactCenterUV{0.5f, 0.42f};
constexpr float kWallImpactShockwavePower = 1.35f;
constexpr float kNebulaSwirlMultiplierStart = 2.2f;
constexpr float kNebulaSwirlMultiplierEnd = 5.0f;

// カメラシェイクパラメータ
constexpr float kImpactShakeIntensity = 0.035f;
constexpr float kImpactShakeDuration = 0.45f;
constexpr float kImpactShakeFrequency = 24.0f;

// 重力波突破SEパラメータ
constexpr float kWarpSeSustainDuration = 0.9f;
constexpr float kWarpSeFadeOutDuration = 0.5f;
constexpr float kWarpSeVolume = 0.95f;

// 特異点座標
constexpr float kSingularityPosX = 0.0f;
constexpr float kSingularityPosY = 0.52f;

// 自機・カメラ・演出進行パラメータ
constexpr float kShipPullbackOffsetZ = 0.45f;
constexpr float kShipApproachEndOffsetZ = 70.0f;
constexpr float kShipBoostDistanceZ = 160.0f;
constexpr float kCameraStartOffsetZ = 28.0f;
constexpr float kCameraDollyDistanceZ = 30.0f;
constexpr float kWarpBaseFovOffsetDeg = 18.0f;
constexpr float kWarpAdditionalFovDeg = 6.0f;
constexpr float kTargetThrusterScaleZ = 2.8f;
constexpr float kSceneTransitionTriggerProgress = 0.70f;

// アステロイド演出パラメータ
constexpr float kAsteroidWakeThresholdZ = 10.0f;
constexpr float kMinAsteroidRadialLen = 0.1f;
constexpr float kAsteroidPushOutSpeed = 4.8f; ///< 60FPS時の 0.08/frame 相当の速度係数
constexpr float kAsteroidImplosionStartProgress = 0.85f;
constexpr float kAsteroidImplosionProgressSpan = 0.15f;
constexpr float kAsteroidImplosionPullRate = 15.0f; ///< 指数減衰ベースの求心収束レート
constexpr float kAsteroidMinScale = 0.001f;
constexpr float kAsteroidMaxShrinkRate = 0.85f;

} // namespace

void TitleLaunchStateBreak::Enter(TitleSceneDirectorComponent* director) {
    if (!director) {
        return;
    }

    // 1. 自機が正面の重力界面（中心特異点）へ到達
    // GPGPU流体場（FluidSimulation2D）へスワール・8方向放射状外力・シアン染料を注入
    if (auto nebulaComp = director->GetNebulaComponent()) {
        nebulaComp->TriggerWallImpactShockwave(kWallImpactCenterUV, kWallImpactShockwavePower);
    }

    // 2. 激突瞬間の空間インパルス（振幅 0.035m の正面衝撃波シェイク）
    if (auto camObj = director->GetCameraObject().lock()) {
        if (auto shake = camObj->GetComponent<Irufemi::CameraShakeComponent>()) {
            shake->PlayShakeSeconds(kImpactShakeIntensity, kImpactShakeDuration, kImpactShakeFrequency);
        }
    }

    // 3. 空間歪曲・重力波突破音 (低音ドローン＋空間スウォッシュ) を発火
    if (auto engine = director->GetEngine()) {
        if (auto am = engine->GetAudioManager()) {
            if (!director->GetGravityWarpSePath().empty()) {
                am->PlayByFileWithFade(director->GetGravityWarpSePath(), kWarpSeSustainDuration, kWarpSeFadeOutDuration,
                                       kWarpSeVolume, AudioCategory::SE);
            }
        }
    }
}

void TitleLaunchStateBreak::Update(TitleSceneDirectorComponent* director, float dt) {
    if (!director) {
        return;
    }

    float stateTimer = director->GetLaunchStateTimer();
    float p3 = std::clamp(stateTimer / TitleSceneDirectorComponent::kDurationBreak, 0.0f, 1.0f);

    auto shipTransform = director->GetShipTransform();
    auto cameraTransform = director->GetCameraTransform();
    auto camComp = director->GetCameraComponent();
    const auto& initialShipPos = director->GetInitialShipPos();
    const auto& initialCameraPos = director->GetInitialCameraPos();

    // 1. 自機は正面の重力の壁（画面中央の特異点 X=0.0, Y=0.52）へ向かって猛スピードでダイブ
    float startShipZ = initialShipPos.z - kShipPullbackOffsetZ + kShipApproachEndOffsetZ;
    float boostZ = startShipZ + p3 * kShipBoostDistanceZ;
    if (shipTransform) {
        shipTransform->SetPosition({kSingularityPosX, kSingularityPosY, boostZ});
        shipTransform->SetScale({1.0f, 1.0f, 1.0f});
    }

    // 2. カメラは前進の勢いをそのまま維持し、重力波の膜の目前までドリーイン
    if (cameraTransform) {
        float startCamZ = initialCameraPos.z + kCameraStartOffsetZ;
        float camDollyZ = startCamZ + p3 * kCameraDollyDistanceZ;
        cameraTransform->SetPosition({initialCameraPos.x, initialCameraPos.y, camDollyZ});
    }

    // 3. ハイパースペース動的FOV
    if (camComp) {
        float initialFov = director->GetInitialCameraFov();
        float warpFov = initialFov + Irufemi::Math::ToRadian(kWarpBaseFovOffsetDeg) +
                        Irufemi::Math::ToRadian(kWarpAdditionalFovDeg) * p3;
        camComp->SetFovAngleY(warpFov);
    }

    director->SetTargetThrusterScaleZ(kTargetThrusterScaleZ);

    // 4. 重力特異点跳躍（暗転）の発火
    // スラスター遠ざかり音（3.55s）のテールが宇宙の彼方に消え入る瞬間（p3 >= 0.70）に暗転へ移行
    if (p3 >= kSceneTransitionTriggerProgress && !director->HasTriggeredSceneTransition()) {
        director->TriggerSceneTransition();
    }

    // 5. 自機突入に呼応する星雲特異点のインプロージョン（事象の地平線爆発的拡大＆渦超加速）
    if (auto nebulaComp = director->GetNebulaComponent()) {
        nebulaComp->SetCollapseProgress(p3);
        nebulaComp->SetSwirlMultiplier(std::lerp(kNebulaSwirlMultiplierStart, kNebulaSwirlMultiplierEnd, p3));
    }

    // 6. アステロイドベルト・フライスルー連動（自機超高速通過・通過後スラスター巻き込み・終盤特異点インプロージョン）
    for (auto& ast : director->GetAsteroidInstances()) {
        // OnImpactRelease() で破砕・非表示化済みの小惑星はスキップ（再出現防止）
        if (ast.currentScale.x <= 0.0f) {
            continue;
        }

        // 自機が小惑星を通過した（または追い抜き至近の）場合
        float distToShipZ = ast.currentPos.z - boostZ;
        if (distToShipZ < kAsteroidWakeThresholdZ) {
            // 自機後流のスラスター衝撃波で外側へ激しく弾かれる（dt基準のフレームレート非依存）
            float radialLen = std::hypot(ast.currentPos.x, ast.currentPos.y - kSingularityPosY);
            if (radialLen > kMinAsteroidRadialLen) {
                float pushOut = (kAsteroidWakeThresholdZ - distToShipZ) * kAsteroidPushOutSpeed * dt;
                ast.currentPos.x += (ast.currentPos.x / radialLen) * pushOut;
                ast.currentPos.y += ((ast.currentPos.y - kSingularityPosY) / radialLen) * pushOut;
            }
        }

        // 終盤（p3 >= 0.85: 特異点到達時）にのみ事象の地平線への求心収束と消失を適用
        if (p3 >= kAsteroidImplosionStartProgress) {
            float finalP = (p3 - kAsteroidImplosionStartProgress) / kAsteroidImplosionProgressSpan;
            float pullAlpha = 1.0f - std::exp(-finalP * kAsteroidImplosionPullRate * dt);
            ast.currentPos.x = std::lerp(ast.currentPos.x, kSingularityPosX, pullAlpha);
            ast.currentPos.y = std::lerp(ast.currentPos.y, kSingularityPosY, pullAlpha);

            float shrink = (std::max)(kAsteroidMinScale, 1.0f - finalP * kAsteroidMaxShrinkRate);
            ast.currentScale = ast.initialScale * shrink;
        }
    }

    // 状態遷移判定
    if (stateTimer >= TitleSceneDirectorComponent::kDurationBreak) {
        director->ChangeState(std::make_unique<TitleLaunchStateAfterglow>());
    }
}
