#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Renderer/Object/Batch/ModelBatch.h"
#include "Physics/Collision/Collision.h"
#include "Core/Math/Geometry/OBB.h"
#include "Core/System/IrufemiEngine.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Framework/Scene/SceneManager.h"
#include <cmath>

namespace Irufemi {

ModelBatchRendererComponent::ModelBatchRendererComponent() = default;
ModelBatchRendererComponent::~ModelBatchRendererComponent() = default;

void ModelBatchRendererComponent::LoadModel(const std::string& filename) {
    modelName_ = filename;
    if (batch_ && !modelName_.empty()) {
        if (auto* engine = GetEngine()) {
            auto* dx = engine->GetDirectXCommon();
            batch_->SetDirectXCommonInstance(dx);
            batch_->SetTextureManagerInstance(engine->GetTextureManager());
            batch_->SetDrawManagerInstance(engine->GetDrawManager());
            batch_->SetSrvAllocatorInstance(dx ? dx->GetSrvPool() : nullptr);
            batch_->SetModelManagerInstance(engine->GetObjModelManager());
        }
        batch_->Initialize(modelName_);
        batch_->SetColor(color_);
        batch_->SetSaturation(saturation_);
    }
}

void ModelBatchRendererComponent::Initialize() {
    OnAwake();
}

void ModelBatchRendererComponent::OnAwake() {
    if (!batch_) {
        batch_ = std::make_unique<ModelBatch>();
    }
    if (auto* engine = GetEngine()) {
        auto* dx = engine->GetDirectXCommon();
        batch_->SetDirectXCommonInstance(dx);
        batch_->SetTextureManagerInstance(engine->GetTextureManager());
        batch_->SetDrawManagerInstance(engine->GetDrawManager());
        batch_->SetSrvAllocatorInstance(dx ? dx->GetSrvPool() : nullptr);
        batch_->SetModelManagerInstance(engine->GetObjModelManager());
    }
    if (!modelName_.empty()) {
        batch_->Initialize(modelName_);
    }

    batch_->SetColor(color_);
    batch_->SetSaturation(saturation_);
    // キャッシュされたGPUカリング設定を反映
    batch_->SetUseGPUCulling(useGPUCulling_);
}

void ModelBatchRendererComponent::Update() {
    // ModelBatchは個別ではなく、複数描画を管理するため
    // Transform更新はここでは行わない、または親の座標自体も一つのInstanceとして扱うかになります。
    // 基本的には外部から AddInstance() を呼ばれることを想定するため、ここでは何もしません。
}

void ModelBatchRendererComponent::SyncRenderState() {
    if (batch_) {
        batch_->SyncResources();
    }
}

void ModelBatchRendererComponent::Draw() {
    // VirtualEntityManagerComponent 等から今フレーム分として登録された全インスタンスを
    // ModelBatch 経由で一括描画（Submit）し、通常再生時は次フレームに備えて登録リストをクリアする。
    if (!gameObject_ || !gameObject_->GetIsActive()) {
        return;
    }
    if (batch_) {
        batch_->Draw();
        // シミュレーション停止中（ポーズ中）またはシーンフェードイン中（Opening: Update凍結中）は
        // 再描画のためにインスタンスを保持し、クリアをスキップ
        bool isUpdateFrozen = false;
        if (auto engine = GetEngine()) {
            isUpdateFrozen = engine->IsSimulationPaused();
            if (!isUpdateFrozen) {
                if (auto* sm = engine->GetSceneManager()) {
                    isUpdateFrozen = sm->IsOpening();
                }
            }
        }
        if (autoClearEveryFrame_ && !isUpdateFrozen) {
            batch_->ClearInstances();
        }
    }
}

Irufemi::IRenderable* ModelBatchRendererComponent::GetRenderable() {
    return batch_.get();
}

Irufemi::Sphere ModelBatchRendererComponent::GetWorldSphere() const {
    Irufemi::Sphere result = {Irufemi::Vector3{0, 0, 0}, 1.0f}; // default
    if (GetTransform()) {
        result.center = GetTransform()->GetWorldPosition();
        Irufemi::Vector3 worldScale = GetTransform()->GetWorldScale();
        float maxScale = std::fmax(worldScale.x, std::fmax(worldScale.y, worldScale.z));
        result.radius = maxScale;
    }
    return result;
}

bool ModelBatchRendererComponent::Raycast(const Irufemi::Ray& ray, float& outDistance) const {
    if (!batch_ || !GetTransform()) {
        return false;
    }

    // プレイモード中は、バッチ親オブジェクトのダミー当たり判定による誤選択を防止する
    if (auto engine = GetEngine()) {
        if (engine->IsPlayMode()) {
            return false;
        }
    }

    // バッチ全体のAABBや個々のインスタンスとのRaycastは重いため、
    // エディタ等での簡易選択用として親のTransformにのみ当たり判定を付ける
    Irufemi::Vector3 localHalfSize = {0.5f, 0.5f, 0.5f};

    const Irufemi::Matrix4x4& wmat = GetTransform()->GetWorldMatrix();
    Irufemi::OBB obb = Irufemi::OBB::FromLocalBounds({0.0f, 0.0f, 0.0f}, localHalfSize, wmat);
    obb.center = GetTransform()->GetWorldPosition();

    return Irufemi::Collision::IsCollision(ray, obb, outDistance);
}

nlohmann::json ModelBatchRendererComponent::Serialize() {
    nlohmann::json j = Component::Serialize();
    j["modelName"] = modelName_;
    j["autoClearEveryFrame"] = autoClearEveryFrame_;
    j["useGPUCulling"] = useGPUCulling_;
    j["color"] = {color_.x, color_.y, color_.z, color_.w};
    return j;
}

void ModelBatchRendererComponent::Deserialize(const nlohmann::json& j) {
    Component::Deserialize(j);
    if (j.contains("modelName") && j["modelName"].is_string()) {
        std::string modelName = j["modelName"].get<std::string>();
        LoadModel(modelName);
    }
    if (j.contains("autoClearEveryFrame") && j["autoClearEveryFrame"].is_boolean()) {
        autoClearEveryFrame_ = j["autoClearEveryFrame"].get<bool>();
    }
    if (j.contains("useGPUCulling") && j["useGPUCulling"].is_boolean()) {
        SetUseGPUCulling(j["useGPUCulling"].get<bool>());
    }
    if (j.contains("color")) {
        const auto& c = j["color"];
        if (c.is_array() && c.size() >= 4 && c[0].is_number() && c[1].is_number() && c[2].is_number() &&
            c[3].is_number()) {
            SetColor({c[0].get<float>(), c[1].get<float>(), c[2].get<float>(), c[3].get<float>()});
        }
    }
}

void ModelBatchRendererComponent::OnRegisterProperties() {
    RegisterProperty("Color", &color_).SetTooltip("Base material color multiplier (RGBA)");
}

void ModelBatchRendererComponent::SetColor(const Irufemi::Vector4& color) {
    color_ = color;
    if (batch_) {
        batch_->SetColor(color_);
    }
}

void ModelBatchRendererComponent::SetSaturation(float saturation) {
    saturation_ = saturation;
    if (batch_) {
        batch_->SetSaturation(saturation_);
    }
}

void ModelBatchRendererComponent::AddInstance(const Irufemi::Transform& t, int32_t effectType, float effectParam,
                                              bool enableMask, float saturationOverride) {
    // 未昇格の仮想インスタンスなど、ローカルTRSからバッチ描画へ登録するエントリーポイント
    if (batch_) {
        batch_->AddInstance(t, color_, effectType, effectParam, enableMask, saturationOverride);
    }
}

void ModelBatchRendererComponent::AddInstanceWorld(const Irufemi::Matrix4x4& world, int32_t effectType,
                                                   float effectParam, bool enableMask, float saturationOverride) {
    // 昇格済み GameObject など、既に計算済みのワールド行列をそのままバッチ描画へ登録するエントリーポイント
    if (batch_) {
        batch_->AddInstanceWorld(world, color_, effectType, effectParam, enableMask, saturationOverride);
    }
}

void ModelBatchRendererComponent::AddInstanceWorld(const Irufemi::Matrix4x4& world, const Irufemi::Vector4& color,
                                                   int32_t effectType, float effectParam, bool enableMask) {
    if (batch_) {
        batch_->AddInstanceWorld(world, color, effectType, effectParam, enableMask);
    }
}

void ModelBatchRendererComponent::ClearInstances() {
    if (batch_) {
        batch_->ClearInstances();
    }
}

void ModelBatchRendererComponent::ReserveInstances(size_t capacity) {
    if (batch_) {
        batch_->ReserveInstances(capacity);
    }
}

void ModelBatchRendererComponent::ReserveWorldInstances(size_t capacity) {
    if (batch_) {
        batch_->ReserveWorldInstances(capacity);
    }
}

void ModelBatchRendererComponent::SetUseGPUCulling(bool use) {
    useGPUCulling_ = use;
    if (batch_) {
        batch_->SetUseGPUCulling(use);
    }
}

} // namespace Irufemi
