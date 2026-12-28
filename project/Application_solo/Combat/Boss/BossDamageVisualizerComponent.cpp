#include "Combat/Boss/BossDamageVisualizerComponent.h"
#include "Combat/Boss/BossComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/Camera/CameraShakeComponent.h"
#include "Framework/Component/Camera/CameraComponent.h"
#include <algorithm>

void BossDamageVisualizerComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    // シェイク強度・時間・周波数と撃破演出カラーをインスペクタへ公開
    RegisterProperty("Damage Shake Intensity", &damageShakeIntensity_);
    RegisterProperty("Damage Shake Duration", &damageShakeDuration_);
    RegisterProperty("Damage Shake Frequency", &damageShakeFrequency_);
    RegisterProperty("Death Shake Intensity", &deathShakeIntensity_);
    RegisterProperty("Death Shake Duration", &deathShakeDuration_);
    RegisterProperty("Death Shake Frequency", &deathShakeFrequency_);
    RegisterProperty("Death Lightning Color", &deathLightningColor_);
    RegisterProperty("Death Blast Color", &deathBlastColor_);
    RegisterProperty("Death Voxel Color", &deathVoxelColor_);
}

BossDamageVisualizerComponent::~BossDamageVisualizerComponent() {
    UnregisterListeners();
}

void BossDamageVisualizerComponent::OnDestroy() {
    UnregisterListeners();
}

void BossDamageVisualizerComponent::UnregisterListeners() {
    // 破棄時のダングリング呼び出しを防ぐため、登録済みイベントリスナーを解除
    if (auto boss = bossComp_.lock()) {
        if (damageListenerId_ != 0) {
            boss->RemoveOnDamageTakenListener(damageListenerId_);
        }
        if (deathListenerId_ != 0) {
            boss->RemoveOnBossDiedListener(deathListenerId_);
        }
    }
    damageListenerId_ = 0;
    deathListenerId_ = 0;
    bossComp_.reset();
}

void BossDamageVisualizerComponent::Initialize() {
    mainCameraObj_.reset();
}

void BossDamageVisualizerComponent::Start() {
    if (!gameObject_) {
        return;
    }

    UnregisterListeners();

    // 同一GameObjectに付与されたBossComponentを探索
    std::shared_ptr<BossComponent> bossShared;
    for (const auto& comp : gameObject_->GetComponents()) {
        if (auto found = std::dynamic_pointer_cast<BossComponent>(comp)) {
            bossShared = found;
            break;
        }
    }

    if (bossShared) {
        bossComp_ = bossShared;
        std::weak_ptr<Irufemi::GameObject> weakObj = gameObject_->shared_from_this();

        // 被弾イベントリスナーを登録
        damageListenerId_ = bossShared->AddOnDamageTakenListener([weakObj](float damage) {
            if (auto obj = weakObj.lock()) {
                if (auto visualizer = obj->GetComponent<BossDamageVisualizerComponent>()) {
                    visualizer->TriggerDamageShake(damage);
                }
            }
        });

        // 撃破イベントリスナーを登録
        deathListenerId_ = bossShared->AddOnBossDiedListener([weakObj]() {
            if (auto obj = weakObj.lock()) {
                if (auto visualizer = obj->GetComponent<BossDamageVisualizerComponent>()) {
                    visualizer->TriggerDeathShake();
                }
            }
        });
    }
}

std::shared_ptr<Irufemi::GameObject> BossDamageVisualizerComponent::GetMainCamera() const {
    // キャッシュ済みであればそのまま返し、未取得・失効時のみシーンから検索して再キャッシュ
    if (auto cam = mainCameraObj_.lock()) {
        return cam;
    }
    if (gameObject_) {
        if (auto scene = gameObject_->GetScene()) {
            if (auto cam = scene->FindGameObject("MainCamera")) {
                mainCameraObj_ = cam;
                return cam;
            }
        }
    }
    return nullptr;
}

Irufemi::CameraComponent* BossDamageVisualizerComponent::GetMainCameraComponent() const {
    if (auto cam = GetMainCamera()) {
        return cam->GetComponent<Irufemi::CameraComponent>();
    }
    return nullptr;
}

Irufemi::CameraShakeComponent* BossDamageVisualizerComponent::GetCameraShake() const {
    if (auto cam = GetMainCamera()) {
        return cam->GetComponent<Irufemi::CameraShakeComponent>();
    }
    return nullptr;
}

void BossDamageVisualizerComponent::TriggerDamageShake(float damage) {
    if (auto shake = GetCameraShake()) {
        // 基準ダメージ(50.0f)に対するスケーリング係数 (0.5倍 〜 2.0倍の範囲でクランプ)
        float factor = std::clamp(damage / 50.0f, 0.5f, 2.0f);
        float intensity = damageShakeIntensity_ * factor;
        float duration = damageShakeDuration_ * factor;
        float frequency = damageShakeFrequency_ * factor;

        shake->PlayShakeSeconds(intensity, duration, frequency);
    }
}

void BossDamageVisualizerComponent::TriggerDeathShake() {
    // ボス撃破専用の強いカメラシェイクを再生
    if (auto shake = GetCameraShake()) {
        shake->PlayShakeSeconds(deathShakeIntensity_, deathShakeDuration_, deathShakeFrequency_);
    }
}

bool BossDamageVisualizerComponent::IsDeathShakePlaying() const {
    if (auto shake = GetCameraShake()) {
        return shake->IsPlaying();
    }
    return false;
}
