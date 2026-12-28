#include "Framework/Component/Effect/ParticleFieldComponent.h"
#include <cstdint>
#include "Framework/Component/TransformComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include "Core/System/IrufemiEngine.h"

namespace Irufemi {

ParticleFieldComponent::ParticleFieldComponent() {
    // デフォルトはポイントアトラクター型のフィールドパラメータで初期化
    fieldData_.type = 1;
    fieldType_ = static_cast<int32_t>(fieldData_.type);
    fieldData_.strength = 10.0f;
    fieldData_.range = 50.0f;
    fieldData_.falloff = 1.0f;
    fieldData_.direction = {0.0f, -1.0f, 0.0f};
    fieldData_.axis = {0.0f, 1.0f, 0.0f};
}

ParticleFieldComponent::~ParticleFieldComponent() {
    OnDestroy();
}

void ParticleFieldComponent::Initialize() {
    Start();
}

void ParticleFieldComponent::Start() {
    // 未登録の場合のみ GPUParticleManager へフィールドを登録してハンドルを取得
    if (!fieldHandle_.IsValid()) {
        if (auto engine = GetEngine()) {
            gpuParticleManager_ = engine->GetGPUParticleManager();
        }
        if (gpuParticleManager_) {
            fieldHandle_ = gpuParticleManager_->RegisterField();
        }
    }
}

void ParticleFieldComponent::OnDestroy() {
    // 確保済みの GPU パーティクルフィールドハンドルを解放
    if (fieldHandle_.IsValid() && gpuParticleManager_) {
        gpuParticleManager_->UnregisterField(fieldHandle_);
        fieldHandle_ = {};
    }
}

void ParticleFieldComponent::SyncRenderState() {
    if (!fieldHandle_.IsValid()) {
        Start();
    }
    Update();
}

void ParticleFieldComponent::Update() {
    // ワールド座標とマネージャ参照を最新化
    if (GetTransform()) {
        fieldData_.position = GetTransform()->GetWorldPosition();
    }

    if (!gpuParticleManager_) {
        if (auto engine = GetEngine()) {
            gpuParticleManager_ = engine->GetGPUParticleManager();
        }
    }

    fieldData_.type = static_cast<uint32_t>(fieldType_);

    // ダーティチェック: パラメータや位置に変更があった場合のみ GPU へバッファ転送
    const bool isDirty = isFirstUpdate_ || !(lastFieldData_ == fieldData_) || (lastFieldType_ != fieldType_);

    if (isDirty && fieldHandle_.IsValid() && gpuParticleManager_) {
        gpuParticleManager_->UpdateFieldData(fieldHandle_, fieldData_);
        lastFieldData_ = fieldData_;
        lastFieldType_ = fieldType_;
        isFirstUpdate_ = false;
    }
}

void ParticleFieldComponent::OnRegisterProperties() {
    // フィールド種別・強度・影響範囲などのインスペクタ編集項目を登録
    static const std::vector<std::string> fieldTypeNames = {"Directional", "Point Attractor", "Vortex"};
    RegisterEnum("Field Type", &fieldType_, fieldTypeNames);
    RegisterProperty("Strength", &fieldData_.strength).SetMinMax(-1000.0f, 1000.0f);
    RegisterProperty("Effect Range", &fieldData_.range).SetMinMax(0.0f, 10000.0f);
    RegisterProperty("Falloff", &fieldData_.falloff).SetMinMax(0.0f, 10.0f);
    RegisterProperty("Direction", &fieldData_.direction);
    RegisterProperty("Axis", &fieldData_.axis);
}

nlohmann::json ParticleFieldComponent::Serialize() {
    nlohmann::json j;
    j["type"] = fieldData_.type;
    j["strength"] = fieldData_.strength;
    j["range"] = fieldData_.range;
    j["falloff"] = fieldData_.falloff;
    j["direction"] = {fieldData_.direction.x, fieldData_.direction.y, fieldData_.direction.z};
    j["axis"] = {fieldData_.axis.x, fieldData_.axis.y, fieldData_.axis.z};
    return j;
}

void ParticleFieldComponent::Deserialize(const nlohmann::json& j) {
    // JSON からフィールド種別・減衰・方向ベクトル等の各パラメータを復元
    if (j.contains("type") && j["type"].is_number_integer()) {
        fieldData_.type = j["type"].get<uint32_t>();
        fieldType_ = static_cast<int32_t>(fieldData_.type);
    }
    if (j.contains("strength") && j["strength"].is_number()) {
        fieldData_.strength = j["strength"].get<float>();
    }
    if (j.contains("range") && j["range"].is_number()) {
        fieldData_.range = j["range"].get<float>();
    }
    if (j.contains("falloff") && j["falloff"].is_number()) {
        fieldData_.falloff = j["falloff"].get<float>();
    }
    if (j.contains("direction") && j["direction"].is_array() && j["direction"].size() == 3 &&
        j["direction"][0].is_number() && j["direction"][1].is_number() && j["direction"][2].is_number()) {
        fieldData_.direction.x = j["direction"][0].get<float>();
        fieldData_.direction.y = j["direction"][1].get<float>();
        fieldData_.direction.z = j["direction"][2].get<float>();
    }
    if (j.contains("axis") && j["axis"].is_array() && j["axis"].size() == 3 && j["axis"][0].is_number() &&
        j["axis"][1].is_number() && j["axis"][2].is_number()) {
        fieldData_.axis.x = j["axis"][0].get<float>();
        fieldData_.axis.y = j["axis"][1].get<float>();
        fieldData_.axis.z = j["axis"][2].get<float>();
    }
}

std::shared_ptr<Component> ParticleFieldComponent::Clone() {
    auto clone = std::make_shared<ParticleFieldComponent>();
    clone->CopyPropertiesFrom(this);
    clone->fieldData_ = this->fieldData_;
    clone->fieldType_ = this->fieldType_;
    return clone;
}

} // namespace Irufemi
