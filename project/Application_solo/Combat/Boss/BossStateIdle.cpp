#include "Combat/Boss/BossStateIdle.h"
#include "Combat/Boss/BossStateCoreExposed.h"
#include "Combat/Boss/BossComponent.h"
#include "Combat/EnemyBeamComponent.h"
#include "Audio/SoundHelper.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/Log.h"
#include <iostream>
#include <memory>

Irufemi::EffectMaskComponent* BossStateIdle::GetCoreEffectMask(BossComponent* boss) {
    if (cachedCoreMask_) {
        return cachedCoreMask_;
    }
    if (!boss || !boss->GetGameObject()) {
        return nullptr;
    }
    if (auto scene = boss->GetGameObject()->GetScene()) {
        if (auto coreObj = scene->FindGameObject("BossCore")) {
            cachedCoreMask_ = coreObj->GetComponent<Irufemi::EffectMaskComponent>();
            return cachedCoreMask_;
        }
    }
    return nullptr;
}

void BossStateIdle::Enter(BossComponent* boss) {
    Irufemi::Log::OutPutLog(std::cout, "Boss entered Idle State (Shield Active)\n");
    cachedCoreMask_ = nullptr;
    deflectFlashTimer_ = 0.0f;
    if (auto coreMask = GetCoreEffectMask(boss)) {
        if (!hasCachedOriginal_) {
            originalCoreColor_ = coreMask->GetCustomParams().color1;
            hasCachedOriginal_ = true;
        }
    }
}

void BossStateIdle::Update(BossComponent* boss) {
    if (!boss || !boss->GetGameObject()) {
        return;
    }

    // --- ビーム攻撃の更新 ---
    auto engine = boss->GetEngine();
    if (!engine) {
        return;
    }
    float deltaTime = engine->GetGameDeltaTime();
    if (deltaTime <= 0.0f) {
        return;
    }

    // シールド弾きフラッシュの減衰復帰
    if (deflectFlashTimer_ > 0.0f) {
        deflectFlashTimer_ -= deltaTime;
        if (deflectFlashTimer_ <= 0.0f) {
            deflectFlashTimer_ = 0.0f;
            if (auto coreMask = GetCoreEffectMask(boss)) {
                auto params = coreMask->GetCustomParams();
                params.color1 = originalCoreColor_;
                coreMask->SetCustomParams(params);
            }
        }
    }

    boss->UpdateBeamAttack(deltaTime);

    // CoreExposed への遷移チェック
    if (boss->IsShieldDepleted()) {
        boss->ChangeState(std::make_unique<BossStateCoreExposed>());
    }
}

void BossStateIdle::Exit(BossComponent* boss) {
    if (deflectFlashTimer_ > 0.0f) {
        deflectFlashTimer_ = 0.0f;
        if (auto coreMask = GetCoreEffectMask(boss)) {
            auto params = coreMask->GetCustomParams();
            params.color1 = originalCoreColor_;
            coreMask->SetCustomParams(params);
        }
    }
}

void BossStateIdle::OnTakeDamage(BossComponent* boss, float /*damage*/) {
    Irufemi::Log::OutPutLog(std::cout, "Boss blocked damage with shield!\n");

    // シールド展開中の防御弾き演出（シアンフラッシュ＋低ピッチリフレクト音）
    if (auto coreMask = GetCoreEffectMask(boss)) {
        if (!hasCachedOriginal_) {
            originalCoreColor_ = coreMask->GetCustomParams().color1;
            hasCachedOriginal_ = true;
        }
        auto params = coreMask->GetCustomParams();
        params.color1 = Irufemi::Vector4{0.35f, 1.8f, 2.5f, 1.0f};
        coreMask->SetCustomParams(params);
        deflectFlashTimer_ = 0.08f;
    }
    SoundHelper::Play(GameSE::HudSnap, 0.5f, 0.75f);
}
