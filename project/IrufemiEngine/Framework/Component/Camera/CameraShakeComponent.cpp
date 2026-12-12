#include "Framework/Component/Camera/CameraShakeComponent.h"
#include <cstdint>
#include "Framework/Component/Camera/CameraComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/PerlinNoise.h"
#include "Core/Utility/Ease.h"
#include "Core/Math/Random/Random.h"
#include <algorithm>
#include <climits>

namespace Irufemi {

CameraShakeComponent::CameraShakeComponent() {
    perlinNoise_ = std::make_shared<Irufemi::PerlinNoise>(
        static_cast<unsigned int>(Irufemi::Random::GeneratorUint64(0, UINT_MAX)));
}

CameraShakeComponent::~CameraShakeComponent() = default;

void CameraShakeComponent::OnRegisterProperties() {
    RegisterProperty("Global Intensity Multiplier", &globalIntensityMultiplier_);
    RegisterProperty("Global Rotation Intensity Multiplier", &globalRotationIntensityMultiplier_);
    RegisterProperty("Default Rotation Ratio", &defaultRotationRatio_);
}

void CameraShakeComponent::Initialize() {
    OnAwake();
}

void CameraShakeComponent::OnAwake() {
    if (gameObject_) {
        cameraComp_ = gameObject_->GetComponent<CameraComponent>();
    }
}

void CameraShakeComponent::PlayShake(float intensity, int32_t durationFrames, float frequency,
                                     float rotationIntensity) {
    if (durationFrames <= 0) {
        return;
    }
    // 60FPS基準で秒に変換
    float durationSeconds = durationFrames / 60.0f;
    PlayShakeSeconds(intensity, durationSeconds, frequency, rotationIntensity);
}

void CameraShakeComponent::PlayShakeSeconds(float intensity, float durationSeconds, float frequency,
                                            float rotationIntensity) {
    if (durationSeconds <= 0.0f) {
        return; // ゼロ除算（NaN）防止ガード
    }

    ShakeEvent ev;
    ev.maxIntensity = intensity;
    ev.maxRotationIntensity =
        (rotationIntensity >= 0.0f) ? rotationIntensity : (intensity * (std::max)(0.0f, defaultRotationRatio_));
    ev.duration = durationSeconds;
    ev.currentTime = 0.0f;
    ev.frequency = frequency;
    // X, Y, Z の揺れやすさにバラツキを持たせる
    ev.axisIntensity = {1.0f, 1.0f, 0.5f};
    // 回転は映画的なZ軸ロールを主体にし、Pitch/Yawは視界酔い防止のため控えめにする
    ev.rotationAxisIntensity = {0.35f, 0.35f, 1.0f};
    // float 加算時の仮数部精度（2^24 付近での小数部消失）を防ぐため安全な位相オフセット範囲に制限
    constexpr uint64_t kMaxSafeNoiseSeed = 4095;
    ev.seed = static_cast<unsigned int>(Irufemi::Random::GeneratorUint64(0, kMaxSafeNoiseSeed));

    activeShakes_.push_back(ev);
}

void CameraShakeComponent::Update() {
    if (!cameraComp_) {
        if (gameObject_) {
            cameraComp_ = gameObject_->GetComponent<CameraComponent>();
        }
        if (!cameraComp_) {
            return;
        }
    }

    auto engine = GetEngine();
    if (!engine) {
        return;
    }

    float dt = engine->GetGameDeltaTime();

    Irufemi::Vector3 totalOffset = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 totalRotOffset = {0.0f, 0.0f, 0.0f};

    for (auto& ev : activeShakes_) {
        ev.currentTime += dt;
        if (ev.duration <= 0.0f || ev.currentTime > ev.duration) {
            continue; // 終了したイベント
        }

        // 0.0(開始) から 1.0(終了) へ
        float t = ev.currentTime / ev.duration;

        // 減衰計算 (EaseOutQuadでフェードアウト)
        // tが1.0に近づくほど、1.0から0.0へ減衰させる
        float decay = 1.0f - EaseOutQuad(t);

        // パーリンノイズによる滑らかな揺れ (X, Y, Zでシードをずらす)
        float samplePos = ev.currentTime * ev.frequency + ev.seed;
        float nx = perlinNoise_->Noise1D(samplePos);
        float ny = perlinNoise_->Noise1D(samplePos + 100.0f);
        float nz = perlinNoise_->Noise1D(samplePos + 200.0f);

        float currentIntensity = ev.maxIntensity * decay * globalIntensityMultiplier_;

        totalOffset.x += nx * currentIntensity * ev.axisIntensity.x;
        totalOffset.y += ny * currentIntensity * ev.axisIntensity.y;
        totalOffset.z += nz * currentIntensity * ev.axisIntensity.z;

        // 回転シェイク（Pitch / Yaw / Roll：独立位相オフセットで位置揺れとの単調同期を防止）
        float currentRotIntensity = ev.maxRotationIntensity * decay * globalRotationIntensityMultiplier_;
        if (currentRotIntensity > 0.0f) {
            float rPitch = perlinNoise_->Noise1D(samplePos + 300.0f);
            float rYaw = perlinNoise_->Noise1D(samplePos + 400.0f);
            float rRoll = perlinNoise_->Noise1D(samplePos + 500.0f);

            totalRotOffset.x += rPitch * currentRotIntensity * ev.rotationAxisIntensity.x;
            totalRotOffset.y += rYaw * currentRotIntensity * ev.rotationAxisIntensity.y;
            totalRotOffset.z += rRoll * currentRotIntensity * ev.rotationAxisIntensity.z;
        }
    }

    // 終了したイベントを削除 (C++20 std::erase_if)
    std::erase_if(activeShakes_, [](const ShakeEvent& e) { return e.duration <= 0.0f || e.currentTime >= e.duration; });

    cameraComp_->SetPositionOffset(totalOffset);
    cameraComp_->SetRotationOffset(totalRotOffset);
}

} // namespace Irufemi
