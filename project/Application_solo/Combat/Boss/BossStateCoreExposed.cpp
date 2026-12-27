#include "Combat/Boss/BossStateCoreExposed.h"
#include "Combat/Boss/BossStateDestroyed.h"
#include "Combat/Boss/BossComponent.h"
#include "Combat/ScoreManagerComponent.h"
#include "Audio/SoundHelper.h"
#include "Environment/DebrisManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/Log.h"
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>

namespace {
// シールド破壊時の中央バナー演出設定
const Irufemi::Vector4 kShieldBreakBannerColor = {1.0f, 0.85f, 0.2f, 1.0f};
constexpr float kShieldBreakBannerDuration = 1.5f;

// コア露出中のアウトライン演出設定
const Irufemi::Vector4 kCoreExposedColor = {1.5f, 1.2f, 0.2f, 1.0f}; // 超高輝度ゴールド
constexpr float kCoreExposedThickness = 3.0f;                        // 太線強調

// 被弾ヒットフラッシュおよび破片飛散設定
const Irufemi::Vector4 kCoreHitFlashColor = {2.5f, 2.5f, 2.5f, 1.0f}; // 白熱閃光
constexpr float kCoreHitFlashDuration = 0.08f;
constexpr int32_t kHitDebrisCount = 2;
constexpr float kHitDebrisRadius = 4.0f;
} // namespace

Irufemi::EffectMaskComponent* BossStateCoreExposed::GetCoreEffectMask(BossComponent* boss) {
    auto coreObj = cachedCoreObj_.lock();
    if (!coreObj || coreObj->IsDestroyed()) {
        if (!boss || !boss->GetGameObject()) {
            return nullptr;
        }
        if (auto scene = boss->GetGameObject()->GetScene()) {
            coreObj = scene->FindGameObject("BossCore");
            cachedCoreObj_ = coreObj;
        }
    }
    return coreObj ? coreObj->GetComponent<Irufemi::EffectMaskComponent>() : nullptr;
}

void BossStateCoreExposed::Enter(BossComponent* boss) {
    Irufemi::Log::OutPutLog(std::cout, "Boss entered CoreExposed State (Vulnerable)\n");
    hitFlashTimer_ = 0.0f;

    // 【Juice】画面中央に SHIELD BREAK! 特大バナーを通知 ＆ スナップSE
    if (auto scoreMgr = ScoreManagerComponent::GetInstance()) {
        scoreMgr->TriggerCenterBanner(L"SHIELD BREAK!", L"CORE EXPOSED - ATTACK NOW!", kShieldBreakBannerColor,
                                      kShieldBreakBannerDuration);
    }
    SoundHelper::Play(GameSE::HudSnap);

    // ボスコアのEffectMaskComponentを解決・キャッシュ（毎フレーム線形探索を完全排除）
    cachedCoreObj_.reset();
    if (auto coreMask = GetCoreEffectMask(boss)) {
        if (!hasCachedOriginal_) {
            originalCoreColor_ = coreMask->GetCustomParams().color1;
            originalThickness_ = coreMask->GetCustomParams().param1;
            hasCachedOriginal_ = true;
        }
        auto params = coreMask->GetCustomParams();
        params.color1 = kCoreExposedColor;     // 超高輝度ゴールド
        params.param1 = kCoreExposedThickness; // 太線強調
        coreMask->SetCustomParams(params);
    }
}

void BossStateCoreExposed::Update(BossComponent* boss) {
    if (!boss || !boss->GetEngine()) {
        return;
    }
    float dt = boss->GetEngine()->GetGameDeltaTime();
    if (dt <= 0.0f) {
        return;
    }

    // コア露出中もビーム攻撃を継続（DOOM Eternal 型：シールド破壊後も緊張感のある撃ち合いを維持）
    boss->UpdateBeamAttack(dt);

    // 被弾ヒットフラッシュタイマーの減衰
    if (hitFlashTimer_ > 0.0f) {
        hitFlashTimer_ -= dt;
        if (hitFlashTimer_ <= 0.0f) {
            hitFlashTimer_ = 0.0f;
            // ゴールドに復帰
            if (auto coreMask = GetCoreEffectMask(boss)) {
                auto params = coreMask->GetCustomParams();
                params.color1 = kCoreExposedColor;
                coreMask->SetCustomParams(params);
            }
        }
    }
}

void BossStateCoreExposed::Exit(BossComponent* boss) {
    // Enter時に元のパラメータを退避済みの場合のみ復元（未退避時の初期値上書きを防止）
    if (!hasCachedOriginal_) {
        return;
    }
    // コア露出終了時：通常時の深紅・標準太さに完全復元
    if (auto coreMask = GetCoreEffectMask(boss)) {
        auto params = coreMask->GetCustomParams();
        params.color1 = originalCoreColor_;
        params.param1 = originalThickness_;
        coreMask->SetCustomParams(params);
    }
}

void BossStateCoreExposed::OnTakeDamage(BossComponent* boss, float damage) {
    if (!boss) {
        return;
    }

    // コア被弾時の白熱ヒットフラッシュ演出 (Juice)
    if (auto coreMask = GetCoreEffectMask(boss)) {
        auto params = coreMask->GetCustomParams();
        params.color1 = kCoreHitFlashColor; // 白熱閃光
        coreMask->SetCustomParams(params);
        hitFlashTimer_ = kCoreHitFlashDuration;
    }

    // ボス装甲の被弾剥離（破片ドロップ連携）：弾丸ヒット時に破片を2個飛散させる
    boss->SpawnDebrisCluster(kHitDebrisCount, kHitDebrisRadius);

    // ダメージ適用（HP減算、ログ出力、通知、撃破ステート遷移を内部カプセル化）
    boss->ApplyCoreDamage(damage);
}
