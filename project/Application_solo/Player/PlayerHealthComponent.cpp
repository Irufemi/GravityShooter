#include "Player/PlayerHealthComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/Collider/ColliderComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Platform/Input/InputManager.h"
#include "Core/Utility/Log.h"
#include "Core/Utility/JsonUtility.h"
#include <iostream>
#include <algorithm>
#include "Combat/ScoreManagerComponent.h"

void PlayerHealthComponent::LoadStatusFromJson() {
    if (statusDataPath_.empty()) {
        return;
    }

    nlohmann::json j;
    if (!Irufemi::JsonUtility::LoadFromFile(statusDataPath_, j)) {
        Irufemi::Log::OutPutLog(std::cerr, "[PlayerHealth] Failed to load status: " + statusDataPath_ + "\n");
        return;
    }

    // JSONから最大HPを読み込み、現在HPも全快状態で初期化
    if (j.contains("maxHp")) {
        maxHp_ = j["maxHp"].get<int32_t>();
        hp_ = maxHp_;
    }
}

void PlayerHealthComponent::OnRegisterProperties() {
    Irufemi::Component::OnRegisterProperties();
    RegisterProperty("Status Data Path", &statusDataPath_);
    RegisterProperty("Max HP", &maxHp_);
    RegisterProperty("Current HP", &hp_);
    RegisterPropertyRange("Invincibility Time", &maxInvincibilityTime_, 0.0f, 5.0f);
    RegisterProperty("God Mode", &isGodMode_);
    RegisterPropertyRange("Death Sequence Duration", &deathSequenceDuration_, 0.5f, 10.0f);
}

void PlayerHealthComponent::Initialize() {
    // ステータスJSONを再読み込みし、死亡・無敵状態および登録リスナーを初期化
    LoadStatusFromJson();

    isDead_ = false;
    deathTimer_ = 0.0f;
    hasTriggeredDeathSequenceFinished_ = false;
    invincibilityTimer_ = 0.0f;
    evasionInvincibilityTimer_ = 0.0f;
    onDamageTakenListeners_.clear();
    onHealthChangedListeners_.clear();
    onPlayerDiedListeners_.clear();
}

void PlayerHealthComponent::Start() {
    // デバッグ表示用のコライダー色設定と、被弾点滅の復帰先となる通常アウトライン色をキャッシュ
    if (gameObject_) {
        if (auto col = GetCollider()) {
            col->SetDebugCategory(Irufemi::DebugCategory::Combat);
            col->SetDebugCustomColor(Irufemi::Vector4{0.0f, 1.0f, 1.0f, 1.0f});
        }
        effectMask_ = gameObject_->GetComponent<Irufemi::EffectMaskComponent>();
        if (effectMask_) {
            normalOutlineColor_ = effectMask_->GetCustomParams().color1;
            hasCachedNormalOutline_ = true;
        }
    }
}

void PlayerHealthComponent::Update() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }

#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    // デバッグ用: F9キーで無敵モードを切り替え、コライダー色で無敵状態を可視化
    if (engine->GetInputManager() && engine->GetInputManager()->IsKeyPressed(VK_F9)) {
        isGodMode_ = !isGodMode_;
        Irufemi::Log::OutPutLog(std::cout, std::string("[PlayerHealth] God Mode ") + (isGodMode_ ? "ON\n" : "OFF\n"));
    }

    if (auto col = GetCollider()) {
        if (IsInvincible()) {
            col->SetDebugCustomColor(Irufemi::Vector4{1.0f, 1.0f, 1.0f, 1.0f});
        } else {
            col->SetDebugCustomColor(Irufemi::Vector4{0.0f, 1.0f, 1.0f, 1.0f});
        }
    }
#endif

    // 死亡演出中はスロー・停止の影響を受けない実時間で完了タイマーを進行
    if (isDead_) {
        if (!hasTriggeredDeathSequenceFinished_) {
            deathTimer_ += engine->GetRealDeltaTime();
            if (deathTimer_ >= deathSequenceDuration_) {
                hasTriggeredDeathSequenceFinished_ = true;
                NotifyDeathSequenceFinished();
            }
        }
        return;
    }

    float dt = engine->GetGameDeltaTime();
    if (dt <= 0.0f) {
        return;
    }

    // 能動回避による無敵タイマーの更新（被弾赤点滅は発火させない）
    if (evasionInvincibilityTimer_ > 0.0f) {
        evasionInvincibilityTimer_ = (std::max)(0.0f, evasionInvincibilityTimer_ - dt);
    }

    // 無敵タイマーの更新 & ブリンク演出 (Juice)
    if (invincibilityTimer_ > 0.0f) {
        invincibilityTimer_ -= dt;

        if (!effectMask_ && gameObject_) {
            effectMask_ = gameObject_->GetComponent<Irufemi::EffectMaskComponent>();
        }

        if (effectMask_) {
            if (!hasCachedNormalOutline_) {
                normalOutlineColor_ = effectMask_->GetCustomParams().color1;
                hasCachedNormalOutline_ = true;
            }
            // 0.1秒周期で警告レッドと通常シアンを交互に切り替え
            bool blinkState = static_cast<int32_t>(invincibilityTimer_ * 10.0f) % 2 == 0;
            auto params = effectMask_->GetCustomParams();
            params.color1 = blinkState ? warningOutlineColor_ : normalOutlineColor_;
            effectMask_->SetCustomParams(params);
        }

        if (invincibilityTimer_ <= 0.0f) {
            invincibilityTimer_ = 0.0f;
            // 無敵終了時に通常カラーへ完全復帰
            if (effectMask_) {
                auto params = effectMask_->GetCustomParams();
                params.color1 = normalOutlineColor_;
                effectMask_->SetCustomParams(params);
            }
        }
    }
}

void PlayerHealthComponent::GrantEvasionInvincibility(float duration) {
    if (isDead_ || duration <= 0.0f) {
        return;
    }
    evasionInvincibilityTimer_ = (std::max)(evasionInvincibilityTimer_, duration);
}

void PlayerHealthComponent::TakeDamage(int32_t damage) {
    // 死亡済み・デバッグ無敵・被弾/回避無敵中はダメージを無効化
    if (isDead_) {
        return;
    }

    if (isGodMode_) {
        Irufemi::Log::OutPutLog(std::cout, "[PlayerHealth] TakeDamage ignored (God Mode)\n");
        return;
    }

    if (IsInvincible()) {
        Irufemi::Log::OutPutLog(std::cout, "[PlayerHealth] TakeDamage ignored (Invincible)\n");
        return;
    }

    // HPを減算し、コールバック内でのリスナー解除に備えてコピー経由で変更を通知
    hp_ -= damage;
    Irufemi::Log::OutPutLog(std::cout, "[PlayerHealth] Took Damage! HP: " + std::to_string(hp_) + "\n");

    auto healthListenersCopy = onHealthChangedListeners_;
    for (const auto& entry : healthListenersCopy) {
        if (entry.callback) {
            entry.callback((std::max)(0, hp_), maxHp_);
        }
    }

    // HPが0以下になった場合は死亡状態へ移行して死亡イベントを発火
    if (hp_ <= 0) {
        hp_ = 0;
        isDead_ = true;
        deathTimer_ = 0.0f;
        hasTriggeredDeathSequenceFinished_ = false;

        NotifyPlayerDied();

        Irufemi::Log::OutPutLog(std::cout, "[PlayerHealth] Player Died!\n");
        return;
    }

    // 生存時は被弾無敵を開始し、スコア減点と被弾リスナーへ通知
    invincibilityTimer_ = maxInvincibilityTime_;

    if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
        scoreMgr->NotifyPlayerDamaged();
    }

    auto listenersCopy = onDamageTakenListeners_;
    for (const auto& entry : listenersCopy) {
        if (entry.callback) {
            entry.callback(damage);
        }
    }
}

void PlayerHealthComponent::NotifyPlayerDied() {
    auto listenersCopy = onPlayerDiedListeners_;
    for (const auto& entry : listenersCopy) {
        if (entry.callback) {
            entry.callback();
        }
    }
}

bool PlayerHealthComponent::RemoveOnDamageTakenListener(ListenerId id) {
    return std::erase_if(onDamageTakenListeners_,
                         [id](const DamageTakenListenerEntry& entry) { return entry.id == id; }) > 0;
}

bool PlayerHealthComponent::RemoveOnHealthChangedListener(ListenerId id) {
    return std::erase_if(onHealthChangedListeners_,
                         [id](const HealthChangedListenerEntry& entry) { return entry.id == id; }) > 0;
}

bool PlayerHealthComponent::RemoveOnPlayerDiedListener(ListenerId id) {
    return std::erase_if(onPlayerDiedListeners_,
                         [id](const PlayerDiedListenerEntry& entry) { return entry.id == id; }) > 0;
}

void PlayerHealthComponent::NotifyDeathSequenceFinished() {
    if (onDeathSequenceFinished_) {
        onDeathSequenceFinished_();
    }
}

Irufemi::ColliderComponent* PlayerHealthComponent::GetCollider() const {
    if (gameObject_) {
        return gameObject_->GetComponentByInterface<Irufemi::ColliderComponent>();
    }
    return nullptr;
}
