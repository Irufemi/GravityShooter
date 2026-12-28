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

void PrimitiveRendererComponent::EnsurePrimitiveCreated() {
    if (primitive_) {
        return;
    }

    // 不正な形状インデックスを Cube にフォールバックし、描画本体を生成
    constexpr int32_t kMaxPrimitiveType = static_cast<int32_t>(Irufemi::PrimitiveType::Octahedron);
    if (currentTypeIndex_ < 0 || currentTypeIndex_ > kMaxPrimitiveType) {
        currentTypeIndex_ = static_cast<int32_t>(Irufemi::PrimitiveType::Cube);
    }

    primitive_ = std::make_unique<Primitive3DObject>();
    if (auto engine = GetEngine()) {
        primitive_->SetTextureManagerInstance(engine->GetTextureManager());
        primitive_->SetDrawManagerInstance(engine->GetDrawManager());
        primitive_->SetEngineInstance(engine);
    }

    // 設定された形状および保持マテリアル設定で初期化
    primitive_->Initialize(static_cast<Irufemi::PrimitiveType>(currentTypeIndex_), texturePath_);
    primitive_->SetColor(color_);
    auto& mat = primitive_->EditMaterial();
    mat.enableLighting = enableLighting_;
    mat.lightingMode = lightingMode_;
    mat.metallic = metallic_;
    mat.roughness = roughness_;
    mat.alphaReference = alphaReference_;
    mat.useClampSampler = useClampSampler_;

    primitive_->SetIsTransparent(isTransparent_);
    primitive_->SetEnableEffectMask(enableEffectMask_);
    primitive_->SetCustomEffectType(customEffectType_);
    primitive_->SetCustomEffectParam(customEffectParam_);
    ApplyCustomRenderState();
    lastTransformVersion_ = 0;
}

void PrimitiveRendererComponent::OnAwake() {
    EnsurePrimitiveCreated();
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

    // Transform バージョンが変化したフレームのみ SRT を再転送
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
    color_ = color;
    if (primitive_) {
        primitive_->SetColor(color);
    }
}

void PrimitiveRendererComponent::SetTexture(const std::string& texturePath) {
    texturePath_ = texturePath;
    if (primitive_) {
        primitive_->SetTexture(texturePath);
    }
}

void PrimitiveRendererComponent::SetEnableLighting(bool enable) {
    enableLighting_ = enable;
    if (primitive_) {
        primitive_->EditMaterial().enableLighting = enable;
    }
}

void PrimitiveRendererComponent::SetLightingMode(int32_t mode) {
    lightingMode_ = mode;
    if (primitive_) {
        primitive_->EditMaterial().lightingMode = mode;
    }
}

void PrimitiveRendererComponent::SetMetallic(float metallic) {
    metallic_ = metallic;
    if (primitive_) {
        primitive_->EditMaterial().metallic = metallic;
    }
}

void PrimitiveRendererComponent::SetRoughness(float roughness) {
    roughness_ = roughness;
    if (primitive_) {
        primitive_->EditMaterial().roughness = roughness;
    }
}

void PrimitiveRendererComponent::SetAlphaReference(float alphaRef) {
    alphaReference_ = alphaRef;
    if (primitive_) {
        primitive_->EditMaterial().alphaReference = alphaRef;
    }
}

void PrimitiveRendererComponent::SetUseClampSampler(int32_t useClamp) {
    useClampSampler_ = useClamp;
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
    // カスタム PSO とカスタム CBV アドレスを描画本体へ同期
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

    // パラメトリック形状は現在パラメータでメッシュを再生成し、基本形状は共有リソースへ戻す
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
    // 形状インデックスと基本パラメータを復元（範囲外は Cube にフォールバック）
    if (j.contains("currentTypeIndex") && j["currentTypeIndex"].is_number_integer()) {
        currentTypeIndex_ = j["currentTypeIndex"].get<int32_t>();
    }
    constexpr int32_t kMaxPrimitiveType = static_cast<int32_t>(Irufemi::PrimitiveType::Octahedron);
    if (currentTypeIndex_ < 0 || currentTypeIndex_ > kMaxPrimitiveType) {
        currentTypeIndex_ = static_cast<int32_t>(Irufemi::PrimitiveType::Cube);
    }

    if (j.contains("isTransparent") && j["isTransparent"].is_boolean()) {
        isTransparent_ = j["isTransparent"].get<bool>();
    }
    if (j.contains("radius") && j["radius"].is_number()) {
        radius_ = j["radius"].get<float>();
    }
    if (j.contains("subdivisions") && j["subdivisions"].is_number_integer()) {
        subdivisions_ = j["subdivisions"].get<int32_t>();
    }
    if (j.contains("height") && j["height"].is_number()) {
        height_ = j["height"].get<float>();
    }
    if (j.contains("topRadius") && j["topRadius"].is_number()) {
        topRadius_ = j["topRadius"].get<float>();
    }
    if (j.contains("bottomRadius") && j["bottomRadius"].is_number()) {
        bottomRadius_ = j["bottomRadius"].get<float>();
    }
    if (j.contains("hasTop") && j["hasTop"].is_boolean()) {
        hasTop_ = j["hasTop"].get<bool>();
    }
    if (j.contains("hasBottom") && j["hasBottom"].is_boolean()) {
        hasBottom_ = j["hasBottom"].get<bool>();
    }
    if (j.contains("torusMajorRadius") && j["torusMajorRadius"].is_number()) {
        torusMajorRadius_ = j["torusMajorRadius"].get<float>();
    }
    if (j.contains("torusMinorRadius") && j["torusMinorRadius"].is_number()) {
        torusMinorRadius_ = j["torusMinorRadius"].get<float>();
    }
    if (j.contains("torusMajorSegments") && j["torusMajorSegments"].is_number_integer()) {
        torusMajorSegments_ = j["torusMajorSegments"].get<int32_t>();
    }
    if (j.contains("torusMinorSegments") && j["torusMinorSegments"].is_number_integer()) {
        torusMinorSegments_ = j["torusMinorSegments"].get<int32_t>();
    }

    // マテリアル情報のキャッシュ復元
    if (j.contains("material") && j["material"].is_object()) {
        const auto& matJson = j["material"];
        if (matJson.contains("texturePath") && matJson["texturePath"].is_string()) {
            texturePath_ = matJson["texturePath"].get<std::string>();
        }
        if (matJson.contains("color") && matJson["color"].is_array() && matJson["color"].size() == 4 &&
            matJson["color"][0].is_number() && matJson["color"][1].is_number() && matJson["color"][2].is_number() &&
            matJson["color"][3].is_number()) {
            color_.x = matJson["color"][0].get<float>();
            color_.y = matJson["color"][1].get<float>();
            color_.z = matJson["color"][2].get<float>();
            color_.w = matJson["color"][3].get<float>();
        }
        if (matJson.contains("enableLighting") && matJson["enableLighting"].is_boolean()) {
            enableLighting_ = matJson["enableLighting"].get<bool>();
        }
        if (matJson.contains("lightingMode") && matJson["lightingMode"].is_number_integer()) {
            lightingMode_ = matJson["lightingMode"].get<int32_t>();
        }
        if (matJson.contains("metallic") && matJson["metallic"].is_number()) {
            metallic_ = matJson["metallic"].get<float>();
        }
        if (matJson.contains("roughness") && matJson["roughness"].is_number()) {
            roughness_ = matJson["roughness"].get<float>();
        }
        if (matJson.contains("alphaReference") && matJson["alphaReference"].is_number()) {
            alphaReference_ = matJson["alphaReference"].get<float>();
        }
        if (matJson.contains("useClampSampler") && matJson["useClampSampler"].is_number_integer()) {
            useClampSampler_ = matJson["useClampSampler"].get<int32_t>();
        }
    }

    EnsurePrimitiveCreated();
    primitive_->SetIsTransparent(isTransparent_);

    // カスタムパラメータでメッシュを再構築（標準形状も含めて一貫して PrimitiveType を反映）
    RebuildMesh();

    // 既に生成済みだった場合も最新マテリアル設定を確実に反映
    if (primitive_) {
        primitive_->SetColor(color_);
        auto& mat = primitive_->EditMaterial();
        mat.enableLighting = enableLighting_;
        mat.lightingMode = lightingMode_;
        mat.metallic = metallic_;
        mat.roughness = roughness_;
        mat.alphaReference = alphaReference_;
        mat.useClampSampler = useClampSampler_;
        primitive_->SetTexture(texturePath_);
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
