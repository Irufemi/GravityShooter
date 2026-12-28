#include "Framework/Component/Renderer/MeshRendererComponent.h"

#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Renderer/Object/3D/StaticModelObject/StaticModelObject.h"
#include "Physics/Collision/Collision.h"
#include "Core/Math/Geometry/OBB.h"
#include "Resource/Model/Data/ObjModel.h"
#include <cmath>

namespace Irufemi {

MeshRendererComponent::MeshRendererComponent() {}
MeshRendererComponent::~MeshRendererComponent() {}

void MeshRendererComponent::LoadModel(const std::string& filename) {
    modelName_ = filename;
    currentLoadedFilename_ = filename;
    // 描画本体を初期化し、現在のライティング・シャドウ・スカイドーム設定を反映
    if (!obj_) {
        obj_ = std::make_unique<StaticModelObject>();
    }
    if (auto* engine = GetEngine()) {
        obj_->SetEngineInstance(engine);
    }
    obj_->Initialize(modelName_);
    obj_->SetEnableLightingToAllMeshes(enableLighting_);
    obj_->SetCastShadows(isSkydome_ ? false : castShadows_);
    if (isSkydome_) {
        SetIsSkydome(true);
    }
}

Irufemi::IRenderable* MeshRendererComponent::GetRenderable() {
    return obj_.get();
}

void MeshRendererComponent::OnRegisterProperties() {
    // インスペクタ変更時にモデル再ロードや描画設定の再適用を行うコールバックを紐付け
    RegisterProperty("Model File", &modelName_)
        .SetTooltip("The path to the GLTF or OBJ file to load")
        .OnChanged([this]() {
            if (modelName_ != currentLoadedFilename_) {
                LoadModel(modelName_);
            }
        });
    RegisterProperty("Visible", &isVisible_);
    RegisterProperty("Cast Shadows", &castShadows_).OnChanged([this]() {
        if (obj_ && !isSkydome_) {
            obj_->SetCastShadows(castShadows_);
        }
    });
    RegisterProperty("Enable Lighting", &enableLighting_).OnChanged([this]() { SetEnableLighting(enableLighting_); });
    RegisterProperty("Is Skydome", &isSkydome_).OnChanged([this]() { SetIsSkydome(isSkydome_); });
}

void MeshRendererComponent::Initialize() {
    OnAwake();
    OnSpawned();
}

void MeshRendererComponent::OnAwake() {
    if (!obj_) {
        obj_ = std::make_unique<StaticModelObject>();
    }
    if (auto* engine = GetEngine()) {
        obj_->SetEngineInstance(engine);
    }
    if (!modelName_.empty()) {
        LoadModel(modelName_);
    }
}

void MeshRendererComponent::OnSpawned() {
    SyncRenderState();
}

void MeshRendererComponent::SetEnableEffectMask(bool enable) {
    if (obj_) {
        obj_->SetEnableEffectMask(enable);
    }
}

void MeshRendererComponent::SetCustomEffectType(int32_t type) {
    if (obj_) {
        obj_->SetCustomEffectType(type);
    }
}

void MeshRendererComponent::SetCustomEffectParam(float param) {
    if (obj_) {
        obj_->SetCustomEffectParam(param);
    }
}

void MeshRendererComponent::SetCustomPSO(const std::string& psoName, Irufemi::BlendMode blend,
                                         PSOManager::DepthWrite depth, PSOManager::CullMode cull) {
    if (obj_) {
        obj_->SetCustomPSO(psoName, blend, depth, cull);
    }
}

void MeshRendererComponent::ClearCustomPSO() {
    if (obj_) {
        obj_->ClearCustomPSO();
    }
}

void MeshRendererComponent::SetCustomCBVAddress(D3D12_GPU_VIRTUAL_ADDRESS addr) {
    if (obj_) {
        obj_->SetCustomCBVAddress(addr);
    }
}

void MeshRendererComponent::SetEnableLighting(bool enable) {
    enableLighting_ = enable;
    if (obj_) {
        obj_->SetEnableLightingToAllMeshes(enableLighting_);
        obj_->SetCastShadows(castShadows_);
    }
}

void MeshRendererComponent::SetIsSkydome(bool isSkydome) {
    isSkydome_ = isSkydome;
    if (obj_) {
        if (isSkydome_) {
            // Skydome専用PSO（最奥深度.xyww、前面カリング、深度書き込み無効）を全メッシュに適用
            obj_->SetCustomPSO("Skydome", Irufemi::BlendMode::kBlendModeNone, PSOManager::DepthWrite::Disable,
                               PSOManager::CullMode::Front);
            obj_->SetCastShadows(false);
            obj_->SetCullingEnabled(false);
            obj_->SetEnableLightingToAllMeshes(false); // 自己発光Unlit
        } else {
            obj_->ClearCustomPSO();
            obj_->SetCastShadows(castShadows_);
            obj_->SetCullingEnabled(true);
            obj_->SetEnableLightingToAllMeshes(enableLighting_);
        }
    }
}

void MeshRendererComponent::Update() {
    SyncRenderState();
}

void MeshRendererComponent::SyncRenderState() {
    // Transform のワールド姿勢を StaticModelObject へ転写し、定数バッファ等を更新
    if (GetTransform() && obj_) {
        obj_->SetTranslate(GetTransform()->GetWorldPosition());
        obj_->SetRotate(GetTransform()->GetWorldRotation());
        obj_->SetScale(GetTransform()->GetWorldScale());
    }
    if (obj_) {
        obj_->Update();
    }
}

void MeshRendererComponent::Draw() {
    if (!isVisible_ || !gameObject_ || !gameObject_->GetIsActive()) {
        return;
    }
    // RenderGraph に向けて描画パケットを積む
    if (obj_) {
        obj_->Draw();
    }
}

Irufemi::Sphere MeshRendererComponent::GetWorldSphere() const {
    // CPU モデルのバウンディング球半径に最大ワールドスケールを掛けてカリング用球を算出
    Irufemi::Sphere result = {Irufemi::Vector3{0, 0, 0}, 1.0f};
    if (GetTransform()) {
        result.center = GetTransform()->GetWorldPosition();
        float baseRadius = 1.0f;
        if (obj_) {
            if (auto cpuModel = obj_->GetCpuModel(); cpuModel && cpuModel->boundingSphere.radius > 0.0f) {
                baseRadius = cpuModel->boundingSphere.radius;
            }
        }
        Irufemi::Vector3 worldScale = GetTransform()->GetWorldScale();
        float maxScale = std::fmax(worldScale.x, std::fmax(worldScale.y, worldScale.z));
        result.radius = baseRadius * maxScale;
    }
    return result;
}

bool MeshRendererComponent::Raycast(const Irufemi::Ray& ray, float& outDistance) const {
    if (!obj_ || !GetTransform()) {
        return false;
    }
    auto cpuModel = obj_->GetCpuModel();
    if (!cpuModel) {
        return false;
    }

    // ローカルAABBから中心とサイズを取得し、ワールド行列で OBB を構築してレイ交差判定
    Irufemi::Vector3 localCenter = (cpuModel->boundingBox.min + cpuModel->boundingBox.max) * 0.5f;
    Irufemi::Vector3 localHalfSize = (cpuModel->boundingBox.max - cpuModel->boundingBox.min) * 0.5f;

    const Irufemi::Matrix4x4& wmat = GetTransform()->GetWorldMatrix();
    Irufemi::OBB obb = Irufemi::OBB::FromLocalBounds(localCenter, localHalfSize, wmat);

    return Irufemi::Collision::IsCollision(ray, obb, outDistance);
}

nlohmann::json MeshRendererComponent::Serialize() {
    nlohmann::json j;
    j["modelName"] = modelName_; // 正規キーに統一

    // デフォルト値(true)と異なる場合のみ出力（プレハブオーバーライド最小化・疎シリアライズ）
    if (!isVisible_) {
        j["isVisible"] = false;
    }
    if (!castShadows_) {
        j["castShadows"] = false;
    }
    if (!enableLighting_) {
        j["enableLighting"] = false;
    }
    if (isSkydome_) {
        j["isSkydome"] = true;
    }
    return j;
}

void MeshRendererComponent::Deserialize(const nlohmann::json& j) {
    // modelName または Model File の両対応（後方互換性維持）
    if (j.contains("modelName")) {
        modelName_ = j["modelName"].get<std::string>();
        LoadModel(modelName_);
    } else if (j.contains("Model File")) {
        modelName_ = j["Model File"].get<std::string>();
        LoadModel(modelName_);
    }

    // 表示・シャドウ・ライティング・スカイドームの各フラグを復元（未指定時はデフォルト適用）
    if (j.contains("isVisible")) {
        isVisible_ = j["isVisible"].get<bool>();
    } else {
        isVisible_ = true;
    }
    if (j.contains("castShadows")) {
        castShadows_ = j["castShadows"].get<bool>();
    } else {
        castShadows_ = true;
    }
    if (j.contains("enableLighting")) {
        enableLighting_ = j["enableLighting"].get<bool>();
    } else if (j.contains("Enable Lighting")) {
        enableLighting_ = j["Enable Lighting"].get<bool>();
    } else {
        enableLighting_ = true;
    }
    if (obj_) {
        obj_->SetEnableLightingToAllMeshes(enableLighting_);
        obj_->SetCastShadows(castShadows_);
    }
    if (j.contains("isSkydome")) {
        isSkydome_ = j["isSkydome"].get<bool>();
    } else if (j.contains("Is Skydome")) {
        isSkydome_ = j["Is Skydome"].get<bool>();
    } else {
        isSkydome_ = false;
    }
    if (isSkydome_) {
        SetIsSkydome(true);
    }
}

std::shared_ptr<Component> MeshRendererComponent::Clone() {
    auto clone = std::make_shared<MeshRendererComponent>();
    clone->CopyPropertiesFrom(this);
    clone->castShadows_ = this->castShadows_;
    clone->isVisible_ = this->isVisible_;
    clone->enableLighting_ = this->enableLighting_;
    clone->isSkydome_ = this->isSkydome_;
    if (!this->modelName_.empty()) {
        clone->LoadModel(this->modelName_);
    }
    return clone;
}

} // namespace Irufemi
