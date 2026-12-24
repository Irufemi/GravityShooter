#include "Framework/Component/Renderer/PrimitiveRendererComponent.h"
#include <cstdint>

#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Renderer/Object/3D/Primitive/Primitive3DObject.h"
#include "Renderer/Object/PrimitiveManager.h"
#include "Core/Type/PrimitiveType.h"
#include "Physics/Collision/Collision.h"
#include "Core/Math/Geometry/OBB.h"
#include "Core/System/IrufemiEngine.h"
#include <cmath>

namespace Irufemi {

PrimitiveRendererComponent::PrimitiveRendererComponent() {}
PrimitiveRendererComponent::~PrimitiveRendererComponent() {}

void PrimitiveRendererComponent::Initialize() {
    OnAwake();
    OnSpawned();
}

void PrimitiveRendererComponent::OnAwake() {
    if (!primitive_) {
        primitive_ = std::make_unique<Primitive3DObject>();
        if (auto engine = GetEngine()) {
            primitive_->SetTextureManagerInstance(engine->GetTextureManager());
            primitive_->SetDrawManagerInstance(engine->GetDrawManager());
            primitive_->SetEngineInstance(engine);
        }
        // 設定された形状（デフォルトはCube）で初期化
        primitive_->Initialize(static_cast<Irufemi::PrimitiveType>(currentTypeIndex_));
        primitive_->SetIsTransparent(isTransparent_);
        if (enableEffectMask_) {
            primitive_->SetEnableEffectMask(enableEffectMask_);
            primitive_->SetCustomEffectType(customEffectType_);
            primitive_->SetCustomEffectParam(customEffectParam_);
        }
        ApplyCustomRenderState();
    }
}

void PrimitiveRendererComponent::OnSpawned() {
    lastTransformVersion_ = 0;
    SyncRenderState();
}

void PrimitiveRendererComponent::SyncRenderState() {
    auto transform = GetTransform();
    if (!transform || !primitive_) {
        return;
    }

    const uint64_t currentVersion = transform->GetTransformVersion();
    if (currentVersion != lastTransformVersion_) {
        primitive_->SetPosition(transform->GetWorldPosition());
        primitive_->SetRotate(transform->GetWorldRotation());
        primitive_->SetScale(transform->GetWorldScale());
        lastTransformVersion_ = currentVersion;
    }

    // カメラ移動時のWVP更新やマテリアル変更反映のため Update() は継続呼び出しする
    // （Transform未変更時は primitive_ 側の transform_.isDirty が立たないため World行列再計算はスキップされる）
    primitive_->Update();
}

void PrimitiveRendererComponent::Update() {
    SyncRenderState();
}

void PrimitiveRendererComponent::Draw() {
    if (!gameObject_ || !gameObject_->GetIsActive()) {
        return;
    }
    if (primitive_) {
        primitive_->Draw();
    }
}

Irufemi::IRenderable* PrimitiveRendererComponent::GetRenderable() {
    return primitive_.get();
}

void PrimitiveRendererComponent::SetShape(Irufemi::PrimitiveType type) {
    currentTypeIndex_ = static_cast<int32_t>(type);
    if (primitive_) {
        primitive_->SetShape(type);
    }
}

void PrimitiveRendererComponent::SetColor(const Irufemi::Vector4& color) {
    if (primitive_) {
        primitive_->SetColor(color);
    }
}

void PrimitiveRendererComponent::SetTexture(const std::string& texturePath) {
    if (primitive_) {
        primitive_->SetTexture(texturePath);
    }
}

void PrimitiveRendererComponent::SetEnableLighting(bool enable) {
    if (primitive_) {
        primitive_->EditMaterial().enableLighting = enable;
    }
}

void PrimitiveRendererComponent::SetLightingMode(int32_t mode) {
    if (primitive_) {
        primitive_->EditMaterial().lightingMode = mode;
    }
}

void PrimitiveRendererComponent::SetMetallic(float metallic) {
    if (primitive_) {
        primitive_->EditMaterial().metallic = metallic;
    }
}

void PrimitiveRendererComponent::SetRoughness(float roughness) {
    if (primitive_) {
        primitive_->EditMaterial().roughness = roughness;
    }
}

void PrimitiveRendererComponent::SetAlphaReference(float alphaRef) {
    if (primitive_) {
        primitive_->EditMaterial().alphaReference = alphaRef;
    }
}

void PrimitiveRendererComponent::SetUseClampSampler(int32_t useClamp) {
    if (primitive_) {
        primitive_->EditMaterial().useClampSampler = useClamp;
    }
}

void PrimitiveRendererComponent::SetIsTransparent(bool isTransparent) {
    isTransparent_ = isTransparent;
    if (primitive_) {
        primitive_->SetIsTransparent(isTransparent);
    }
}

void PrimitiveRendererComponent::SetEnableEffectMask(bool enable) {
    enableEffectMask_ = enable;
    if (primitive_) {
        primitive_->SetEnableEffectMask(enable);
    }
}

void PrimitiveRendererComponent::SetCustomEffectType(int32_t type) {
    customEffectType_ = type;
    if (primitive_) {
        primitive_->SetCustomEffectType(type);
    }
}

void PrimitiveRendererComponent::SetCustomEffectParam(float param) {
    customEffectParam_ = param;
    if (primitive_) {
        primitive_->SetCustomEffectParam(param);
    }
}

void PrimitiveRendererComponent::SetCustomPSO(const std::string& psoName, Irufemi::BlendMode blend,
                                              PSOManager::DepthWrite depth, PSOManager::CullMode cull) {
    customPSOName_ = psoName;
    customBlend_ = blend;
    customDepth_ = depth;
    customCull_ = cull;
    ApplyCustomRenderState();
}

void PrimitiveRendererComponent::ClearCustomPSO() {
    customPSOName_.clear();
    ApplyCustomRenderState();
}

void PrimitiveRendererComponent::SetCustomCBVAddress(D3D12_GPU_VIRTUAL_ADDRESS addr) {
    customCBVAddress_ = addr;
    if (primitive_) {
        primitive_->SetCustomCBVAddress(addr);
    }
}

void PrimitiveRendererComponent::ApplyCustomRenderState() {
    if (!primitive_) {
        return;
    }
    if (!customPSOName_.empty()) {
        primitive_->SetCustomPSO(customPSOName_, customBlend_, customDepth_, customCull_);
    } else {
        primitive_->ClearCustomPSO();
    }
    primitive_->SetCustomCBVAddress(customCBVAddress_);
}

void PrimitiveRendererComponent::RebuildMesh() {
    if (!primitive_) {
        return;
    }

    Irufemi::PrimitiveType type = static_cast<Irufemi::PrimitiveType>(currentTypeIndex_);
    PrimitiveData data;

    switch (type) {
    case Irufemi::PrimitiveType::Sphere:
    case Irufemi::PrimitiveType::IcoSphere:
        data = PrimitiveManager::CreateSphere(radius_, subdivisions_);
        break;
    case Irufemi::PrimitiveType::Cylinder:
        data = PrimitiveManager::CreateCylinder(bottomRadius_, topRadius_, height_, subdivisions_, hasTop_, hasBottom_);
        break;
    case Irufemi::PrimitiveType::Cone:
        data = PrimitiveManager::CreateCone(radius_, height_, subdivisions_);
        break;
    case Irufemi::PrimitiveType::Torus:
        data = PrimitiveManager::CreateTorus(torusMajorRadius_, torusMinorRadius_, torusMajorSegments_,
                                             torusMinorSegments_);
        break;
    case Irufemi::PrimitiveType::Circle:
        data = PrimitiveManager::CreateCircle(radius_, subdivisions_);
        break;
    case Irufemi::PrimitiveType::Cube:
    case Irufemi::PrimitiveType::Plane:
    case Irufemi::PrimitiveType::Triangle:
    case Irufemi::PrimitiveType::Tetra:
    default:
        // これらの基本図形は標準リソースに戻す
        primitive_->SetShape(type);
        ApplyCustomRenderState();
        return;
    }

    primitive_->ReinitializeMesh(data);
    ApplyCustomRenderState();
}

nlohmann::json PrimitiveRendererComponent::Serialize() {
    nlohmann::json j;
    j["currentTypeIndex"] = currentTypeIndex_;
    if (isTransparent_) {
        j["isTransparent"] = true;
    }

    // それぞれのデフォルト値と異なる場合のみ出力
    if (radius_ != 1.0f) {
        j["radius"] = radius_;
    }
    if (subdivisions_ != 16) {
        j["subdivisions"] = subdivisions_;
    }
    if (height_ != 1.0f) {
        j["height"] = height_;
    }
    if (topRadius_ != 1.0f) {
        j["topRadius"] = topRadius_;
    }
    if (bottomRadius_ != 1.0f) {
        j["bottomRadius"] = bottomRadius_;
    }
    if (hasTop_ != true) {
        j["hasTop"] = hasTop_;
    }
    if (hasBottom_ != true) {
        j["hasBottom"] = hasBottom_;
    }
    if (torusMajorRadius_ != 1.0f) {
        j["torusMajorRadius"] = torusMajorRadius_;
    }
    if (torusMinorRadius_ != 0.3f) {
        j["torusMinorRadius"] = torusMinorRadius_;
    }
    if (torusMajorSegments_ != 32) {
        j["torusMajorSegments"] = torusMajorSegments_;
    }
    if (torusMinorSegments_ != 16) {
        j["torusMinorSegments"] = torusMinorSegments_;
    }

    if (primitive_) {
        const auto& mat = primitive_->GetMaterial();
        nlohmann::json matJson;

        // テクスチャはデフォルトの uvChecker.png なら省略
        if (mat.texturePath != "resources/uvChecker.png") {
            matJson["texturePath"] = mat.texturePath;
        }

        if (mat.color.x != 1.0f || mat.color.y != 1.0f || mat.color.z != 1.0f || mat.color.w != 1.0f) {
            matJson["color"] = nlohmann::json::array({mat.color.x, mat.color.y, mat.color.z, mat.color.w});
        }
        if (mat.enableLighting != true) {
            matJson["enableLighting"] = mat.enableLighting;
        }
        if (mat.lightingMode != 3) {
            matJson["lightingMode"] = mat.lightingMode;
        }
        if (mat.metallic != 0.0f) {
            matJson["metallic"] = mat.metallic;
        }
        if (mat.roughness != 0.5f) {
            matJson["roughness"] = mat.roughness;
        }
        if (mat.alphaReference != 0.0f) {
            matJson["alphaReference"] = mat.alphaReference;
        }
        if (mat.useClampSampler != 0) {
            matJson["useClampSampler"] = mat.useClampSampler;
        }

        if (!matJson.empty()) {
            j["material"] = matJson;
        }
    }

    return j;
}

void PrimitiveRendererComponent::Deserialize(const nlohmann::json& j) {
    if (j.contains("currentTypeIndex")) {
        currentTypeIndex_ = j["currentTypeIndex"];
    }
    if (j.contains("isTransparent")) {
        isTransparent_ = j["isTransparent"];
    }
    if (j.contains("radius")) {
        radius_ = j["radius"];
    }
    if (j.contains("subdivisions")) {
        subdivisions_ = j["subdivisions"];
    }
    if (j.contains("height")) {
        height_ = j["height"];
    }
    if (j.contains("topRadius")) {
        topRadius_ = j["topRadius"];
    }
    if (j.contains("bottomRadius")) {
        bottomRadius_ = j["bottomRadius"];
    }
    if (j.contains("hasTop")) {
        hasTop_ = j["hasTop"];
    }
    if (j.contains("hasBottom")) {
        hasBottom_ = j["hasBottom"];
    }
    if (j.contains("torusMajorRadius")) {
        torusMajorRadius_ = j["torusMajorRadius"];
    }
    if (j.contains("torusMinorRadius")) {
        torusMinorRadius_ = j["torusMinorRadius"];
    }
    if (j.contains("torusMajorSegments")) {
        torusMajorSegments_ = j["torusMajorSegments"];
    }
    if (j.contains("torusMinorSegments")) {
        torusMinorSegments_ = j["torusMinorSegments"];
    }

    if (!primitive_) {
        primitive_ = std::make_unique<Primitive3DObject>();
        primitive_->Initialize(static_cast<Irufemi::PrimitiveType>(currentTypeIndex_));
        lastTransformVersion_ = 0;
    }
    primitive_->SetIsTransparent(isTransparent_);

    // 形状を再構築
    Irufemi::PrimitiveType types[] = {Irufemi::PrimitiveType::Sphere, Irufemi::PrimitiveType::Plane,
                                      Irufemi::PrimitiveType::Cube,   Irufemi::PrimitiveType::Cylinder,
                                      Irufemi::PrimitiveType::Cone,   Irufemi::PrimitiveType::Torus};
    if (currentTypeIndex_ >= 0 && currentTypeIndex_ < 6) {
        SetShape(types[currentTypeIndex_]);
    }

    // カスタムパラメータでメッシュを生成し直す
    RebuildMesh();

    // マテリアル情報の復元
    if (j.contains("material") && primitive_) {
        const auto& matJson = j["material"];
        auto& mat = primitive_->EditMaterial();

        if (matJson.contains("texturePath")) {
            mat.texturePath = matJson["texturePath"];
        }
        if (matJson.contains("color") && matJson["color"].is_array() && matJson["color"].size() == 4) {
            mat.color.x = matJson["color"][0];
            mat.color.y = matJson["color"][1];
            mat.color.z = matJson["color"][2];
            mat.color.w = matJson["color"][3];
        }
        if (matJson.contains("enableLighting")) {
            mat.enableLighting = matJson["enableLighting"];
        }
        if (matJson.contains("lightingMode")) {
            mat.lightingMode = matJson["lightingMode"];
        }
        if (matJson.contains("metallic")) {
            mat.metallic = matJson["metallic"];
        }
        if (matJson.contains("roughness")) {
            mat.roughness = matJson["roughness"];
        }
        if (matJson.contains("alphaReference")) {
            mat.alphaReference = matJson["alphaReference"];
        }
        if (matJson.contains("useClampSampler")) {
            mat.useClampSampler = matJson["useClampSampler"];
        }

        primitive_->SetTexture(mat.texturePath);
    }
}

Irufemi::Sphere PrimitiveRendererComponent::GetWorldSphere() const {
    Irufemi::Sphere result = {Irufemi::Vector3{0, 0, 0}, 1.0f}; // default
    if (GetTransform()) {
        result.center = GetTransform()->GetWorldPosition();

        // 形状に応じて大まかな半径を決定
        float baseRadius = radius_;
        if (static_cast<Irufemi::PrimitiveType>(currentTypeIndex_) == Irufemi::PrimitiveType::Cube) {
            baseRadius = 1.0f; // Cubeは1x1x1なので対角線の半分は約0.866だが余裕を持つ
        }

        Irufemi::Vector3 worldScale = GetTransform()->GetWorldScale();
        float maxScale = std::fmax(worldScale.x, std::fmax(worldScale.y, worldScale.z));
        result.radius = baseRadius * maxScale * 2.0f; // 安全マージン
    }
    return result;
}

bool PrimitiveRendererComponent::Raycast(const Irufemi::Ray& ray, float& outDistance) const {
    if (!primitive_ || !GetTransform()) {
        return false;
    }

    // プリミティブ形状の基本AABB（一辺1のキューブ）
    Irufemi::Vector3 localHalfSize = {0.5f, 0.5f, 0.5f};

    const Irufemi::Matrix4x4& wmat = GetTransform()->GetWorldMatrix();
    Irufemi::OBB obb = Irufemi::OBB::FromLocalBounds({0.0f, 0.0f, 0.0f}, localHalfSize, wmat);
    obb.center = GetTransform()->GetWorldPosition();

    return Irufemi::Collision::IsCollision(ray, obb, outDistance);
}

} // namespace Irufemi
