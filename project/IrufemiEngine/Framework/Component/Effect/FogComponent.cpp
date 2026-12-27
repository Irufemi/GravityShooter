#include "Framework/Component/Effect/FogComponent.h"
#include <cstdint>
#include <iostream>
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/Log.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Renderer/DrawManager.h"
#include "Renderer/Data/FogParams.h"

namespace Irufemi {

void FogComponent::OnRegisterProperties() {
    RegisterProperty("Enabled", &enabled_).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("Color", &fogColor_).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("Start Distance", &fogStart_).SetMinMax(0.0f, 5000.0f).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("End Distance", &fogEnd_).SetMinMax(0.0f, 10000.0f).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("Density", &fogDensity_).SetMinMax(0.0f, 5.0f).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("Type (0:Lin, 1:Exp)", &fogType_).SetMinMax(0.0f, 1.0f).OnChanged([this]() { isDirty_ = true; });
}

void FogComponent::Start() {
    if (gameObject_) {
        if (auto* scene = gameObject_->GetScene()) {
            for (const auto& obj : scene->GetGameObjectsSnapshot()) {
                if (!obj || obj.get() == gameObject_ || obj->IsDestroyed() || !obj->GetIsActive()) {
                    continue;
                }
                if (auto* otherFog = obj->GetComponent<FogComponent>(); otherFog && otherFog->IsFogEnabled()) {
                    Log::OutPutLog(
                        std::cerr,
                        "[FogComponent] Warning: Multiple active FogComponents detected in the same scene ('" +
                            gameObject_->GetName() + "' and '" + obj->GetName() +
                            "'). Global fog settings may conflict.\n");
                    break;
                }
            }
        }
    }
    SyncToEngine();
}

void FogComponent::Update() {
    if (isDirty_) {
        SyncToEngine();
    }
}

void FogComponent::OnDisable() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    auto dm = engine->GetDrawManager();
    if (!dm) {
        return;
    }
    FogParams params = dm->GetFogParams();
    params.enabled = 0;
    dm->SetFogParams(params);
    isDirty_ = false;
}

void FogComponent::OnDestroy() {
    OnDisable();
}

void FogComponent::SyncToEngine() {
    auto engine = GetEngine();
    if (!engine) {
        return;
    }
    auto dm = engine->GetDrawManager();
    if (!dm) {
        return;
    }

    FogParams params{};
    params.fogColor = fogColor_;
    params.fogStart = fogStart_;
    params.fogEnd = fogEnd_;
    params.fogDensity = fogDensity_;
    params.fogType = static_cast<uint32_t>(fogType_);
    params.enabled = enabled_ ? 1 : 0;

    dm->SetFogParams(params);
    isDirty_ = false;
}

std::shared_ptr<Component> FogComponent::Clone() {
    auto clone = std::make_shared<FogComponent>();
    clone->CopyPropertiesFrom(this);
    clone->fogColor_ = fogColor_;
    clone->fogStart_ = fogStart_;
    clone->fogEnd_ = fogEnd_;
    clone->fogDensity_ = fogDensity_;
    clone->fogType_ = fogType_;
    clone->enabled_ = enabled_;
    return clone;
}

nlohmann::json FogComponent::Serialize() {
    nlohmann::json j = Component::Serialize();
    j["enabled"] = enabled_;
    j["fogColor"] = {fogColor_.x, fogColor_.y, fogColor_.z};
    j["fogStart"] = fogStart_;
    j["fogEnd"] = fogEnd_;
    j["fogDensity"] = fogDensity_;
    j["fogType"] = fogType_;
    return j;
}

void FogComponent::Deserialize(const nlohmann::json& j) {
    Component::Deserialize(j);
    if (j.contains("enabled") && j["enabled"].is_boolean()) {
        enabled_ = j["enabled"].get<bool>();
    }
    if (j.contains("fogColor") && j["fogColor"].is_array() && j["fogColor"].size() >= 3 &&
        j["fogColor"][0].is_number() && j["fogColor"][1].is_number() && j["fogColor"][2].is_number()) {
        fogColor_.x = j["fogColor"][0].get<float>();
        fogColor_.y = j["fogColor"][1].get<float>();
        fogColor_.z = j["fogColor"][2].get<float>();
    }
    if (j.contains("fogStart") && j["fogStart"].is_number()) {
        fogStart_ = j["fogStart"].get<float>();
    }
    if (j.contains("fogEnd") && j["fogEnd"].is_number()) {
        fogEnd_ = j["fogEnd"].get<float>();
    }
    if (j.contains("fogDensity") && j["fogDensity"].is_number()) {
        fogDensity_ = j["fogDensity"].get<float>();
    }
    if (j.contains("fogType") && j["fogType"].is_number_integer()) {
        fogType_ = j["fogType"].get<int32_t>();
    }
    isDirty_ = true;
}

} // namespace Irufemi
