#include "Framework/Component/Effect/EffectMaskComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Framework/Component/Renderer/MeshRendererComponent.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"
#include "Framework/Component/Renderer/PrimitiveRendererComponent.h"
#include "Core/System/IrufemiEngine.h"
#include <atomic>

namespace Irufemi {

namespace {
// GameObject 未紐付け時に使用する一意なフォールバックID生成器（ポインタキャストによる衝突防止）
uint64_t GenerateFallbackOwnerId() {
    static std::atomic<uint64_t> sNextFallbackId{0x8000000000000000ULL};
    return sNextFallbackId.fetch_add(1, std::memory_order_relaxed);
}
} // namespace

EffectMaskComponent::~EffectMaskComponent() {
    OnDestroy();
}

void EffectMaskComponent::Initialize() {
    OnAwake();
    OnSpawned();
}

void EffectMaskComponent::OnAwake() {}

void EffectMaskComponent::OnSpawned() {
    if (auto* engine = GetEngine()) {
        cachedPostProcessManager_ = engine->GetPostProcessManager();
    }
}

void EffectMaskComponent::OnDisable() {
    // 非アクティブ化時に確保済みのカスタムエフェクトスロットを解放し、再有効化時に再登録させる
    if (cachedPostProcessManager_ && ownerId_ != 0) {
        cachedPostProcessManager_->UnregisterCustomEffectParams(ownerId_);
        ownerId_ = 0;
        assignedSlot_ = 0;
        cachedEffectParam_ = 0.0f;
        isParamsDirty_ = true;
    }
}

void EffectMaskComponent::OnDestroy() {
    if (cachedPostProcessManager_ && ownerId_ != 0) {
        cachedPostProcessManager_->UnregisterCustomEffectParams(ownerId_);
        ownerId_ = 0;
        assignedSlot_ = 0;
        cachedEffectParam_ = 0.0f;
    }
}

void EffectMaskComponent::SetCustomParams(const PostProcessManager::CustomEffectParams& params) {
    customParams_ = params;
    isParamsDirty_ = true;
    // 有効かつカスタムエフェクト指定時は、ポストプロセスマネージャへ即時登録してスロット番号を正規化値へ変換
    if (enableEffectMask_ && customEffectType_ > 0) {
        if (!cachedPostProcessManager_) {
            if (auto* engine = GetEngine()) {
                cachedPostProcessManager_ = engine->GetPostProcessManager();
            }
        }
        if (cachedPostProcessManager_) {
            if (ownerId_ == 0) {
                ownerId_ = gameObject_ ? gameObject_->GetInstanceID() : GenerateFallbackOwnerId();
            }
            assignedSlot_ = cachedPostProcessManager_->RegisterCustomEffectParams(ownerId_, customParams_);
            cachedEffectParam_ = static_cast<float>(assignedSlot_) / 255.0f;
            lastCustomParams_ = customParams_;
            isParamsDirty_ = false;
        }
    }
}

void EffectMaskComponent::SetEnableEffectMask(bool enable) {
    enableEffectMask_ = enable;
    if (!enable) {
        // 無効化時はカスタムエフェクトスロットを即時解放（プール再利用時のスロット枯渇を防止）
        if (cachedPostProcessManager_ && ownerId_ != 0) {
            cachedPostProcessManager_->UnregisterCustomEffectParams(ownerId_);
            ownerId_ = 0;
            assignedSlot_ = 0;
            cachedEffectParam_ = 0.0f;
        }
        isParamsDirty_ = true;
    } else {
        isParamsDirty_ = true;
    }
    // 同一 GameObject 上の各レンダラーコンポーネントへエフェクトマスク有効状態を反映
    if (gameObject_) {
        if (auto meshRenderer = gameObject_->GetComponent<MeshRendererComponent>()) {
            meshRenderer->SetEnableEffectMask(enable);
        }
        if (auto skinnedRenderer = gameObject_->GetComponent<SkinnedMeshRendererComponent>()) {
            skinnedRenderer->SetEnableEffectMask(enable);
        }
        if (auto primRenderer = gameObject_->GetComponent<PrimitiveRendererComponent>()) {
            primRenderer->SetEnableEffectMask(enable);
        }
    }
}

void EffectMaskComponent::SyncEffectParams() {
    if (enableEffectMask_ && customEffectType_ > 0) {
        if (!cachedPostProcessManager_) {
            if (auto* engine = GetEngine()) {
                cachedPostProcessManager_ = engine->GetPostProcessManager();
            }
        }

        // パラメータが変化した時のみ再登録
        const bool needRegister = isParamsDirty_ || (lastCustomParams_ != customParams_) ||
                                  (lastEnable_ != enableEffectMask_) || (lastType_ != customEffectType_);
        if (needRegister && cachedPostProcessManager_) {
            if (ownerId_ == 0) {
                ownerId_ = gameObject_ ? gameObject_->GetInstanceID() : GenerateFallbackOwnerId();
            }
            assignedSlot_ = cachedPostProcessManager_->RegisterCustomEffectParams(ownerId_, customParams_);
            cachedEffectParam_ = static_cast<float>(assignedSlot_) / 255.0f;
            lastCustomParams_ = customParams_;
            isParamsDirty_ = false;
        }
    } else {
        cachedEffectParam_ = 0.0f;
    }
}

void EffectMaskComponent::Update() {
    SyncEffectParams();

    // 有効フラグ・種別・スロットパラメータのいずれかが変化した場合のみ各レンダラーへ同期
    const bool isDirty =
        (lastEnable_ != enableEffectMask_ || lastType_ != customEffectType_ || lastParam_ != cachedEffectParam_);
    if (isDirty && gameObject_) {
        if (auto meshRenderer = gameObject_->GetComponent<MeshRendererComponent>()) {
            meshRenderer->SetEnableEffectMask(enableEffectMask_);
            meshRenderer->SetCustomEffectType(customEffectType_);
            meshRenderer->SetCustomEffectParam(cachedEffectParam_);
        }
        if (auto skinnedRenderer = gameObject_->GetComponent<SkinnedMeshRendererComponent>()) {
            skinnedRenderer->SetEnableEffectMask(enableEffectMask_);
            skinnedRenderer->SetCustomEffectType(customEffectType_);
            skinnedRenderer->SetCustomEffectParam(cachedEffectParam_);
        }
        if (auto primRenderer = gameObject_->GetComponent<PrimitiveRendererComponent>()) {
            primRenderer->SetEnableEffectMask(enableEffectMask_);
            primRenderer->SetCustomEffectType(customEffectType_);
            primRenderer->SetCustomEffectParam(cachedEffectParam_);
        }
        lastEnable_ = enableEffectMask_;
        lastType_ = customEffectType_;
        lastParam_ = cachedEffectParam_;
    }
}

void EffectMaskComponent::OnRegisterProperties() {
    // エフェクトマスクの有効フラグ・種別およびカスタムパラメータ群をプロパティ登録
    RegisterProperty("Enable Effect Mask", &enableEffectMask_);
    RegisterProperty("Custom Effect Type", &customEffectType_);
    RegisterProperty("Color 1", &customParams_.color1);
    RegisterProperty("Color 2", &customParams_.color2);
    RegisterProperty("Param 1", &customParams_.param1);
    RegisterProperty("Param 2", &customParams_.param2);
    RegisterProperty("Param 3", &customParams_.param3);
    RegisterProperty("Param 4", &customParams_.param4);
}

nlohmann::json EffectMaskComponent::Serialize() {
    nlohmann::json j;
    j["enableEffectMask"] = enableEffectMask_;
    j["customEffectType"] = customEffectType_;
    j["customParams"]["color1"] = {customParams_.color1.x, customParams_.color1.y, customParams_.color1.z,
                                   customParams_.color1.w};
    j["customParams"]["color2"] = {customParams_.color2.x, customParams_.color2.y, customParams_.color2.z,
                                   customParams_.color2.w};
    j["customParams"]["param1"] = customParams_.param1;
    j["customParams"]["param2"] = customParams_.param2;
    j["customParams"]["param3"] = customParams_.param3;
    j["customParams"]["param4"] = customParams_.param4;
    return j;
}

void EffectMaskComponent::Deserialize(const nlohmann::json& j) {
    if (j.contains("enableEffectMask") && j["enableEffectMask"].is_boolean()) {
        enableEffectMask_ = j["enableEffectMask"].get<bool>();
    }
    if (j.contains("customEffectType") && j["customEffectType"].is_number_integer()) {
        customEffectType_ = j["customEffectType"].get<int32_t>();
    }
    // 旧フォーマット（単一 float の customEffectParam）との後方互換読み込み
    if (j.contains("customEffectParam") && j["customEffectParam"].is_number()) {
        customParams_.param1 = j["customEffectParam"].get<float>();
    }

    // 現行フォーマットの customParams オブジェクトからカラー・パラメータ群を復元
    if (j.contains("customParams") && j["customParams"].is_object()) {
        const auto& p = j["customParams"];
        if (p.contains("color1") && p["color1"].is_array() && p["color1"].size() >= 4) {
            const auto& c1 = p["color1"];
            if (c1[0].is_number() && c1[1].is_number() && c1[2].is_number() && c1[3].is_number()) {
                customParams_.color1 = {c1[0].get<float>(), c1[1].get<float>(), c1[2].get<float>(), c1[3].get<float>()};
            }
        }
        if (p.contains("color2") && p["color2"].is_array() && p["color2"].size() >= 4) {
            const auto& c2 = p["color2"];
            if (c2[0].is_number() && c2[1].is_number() && c2[2].is_number() && c2[3].is_number()) {
                customParams_.color2 = {c2[0].get<float>(), c2[1].get<float>(), c2[2].get<float>(), c2[3].get<float>()};
            }
        }
        if (p.contains("param1") && p["param1"].is_number()) {
            customParams_.param1 = p["param1"].get<float>();
        }
        if (p.contains("param2") && p["param2"].is_number()) {
            customParams_.param2 = p["param2"].get<float>();
        }
        if (p.contains("param3") && p["param3"].is_number()) {
            customParams_.param3 = p["param3"].get<float>();
        }
        if (p.contains("param4") && p["param4"].is_number()) {
            customParams_.param4 = p["param4"].get<float>();
        }
    }
}

std::shared_ptr<Component> EffectMaskComponent::Clone() {
    auto clone = std::make_shared<EffectMaskComponent>();
    clone->CopyPropertiesFrom(this);
    clone->enableEffectMask_ = this->enableEffectMask_;
    clone->customEffectType_ = this->customEffectType_;
    clone->customParams_ = this->customParams_;
    clone->cachedEffectParam_ = this->cachedEffectParam_;
    return clone;
}

} // namespace Irufemi
