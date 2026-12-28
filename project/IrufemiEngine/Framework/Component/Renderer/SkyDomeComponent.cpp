#include "Framework/Component/Renderer/SkyDomeComponent.h"
#include "Core/System/IrufemiEngine.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Resource/Texture/TextureManager.h"
#include "Renderer/DrawManager.h"
#include "Core/Math/MathFunction.h"
#include "Core/Utility/ErrorUtility.h"

namespace Irufemi {

SkyDomeComponent::~SkyDomeComponent() {
    // ロード済みテクスチャの参照解放とマテリアル定数バッファのアンマップを行う
    if (textureHandle_.IsValid()) {
        if (auto* engine = GetEngine()) {
            if (auto* texManager = engine->GetTextureManager()) {
                texManager->ReleaseTexture(textureHandle_);
            }
        }
        textureHandle_ = ResourceHandle();
    }
    if (materialResource_ && mappedMaterialData_) {
        materialResource_->Unmap(0, nullptr);
        mappedMaterialData_ = nullptr;
    }
}

void SkyDomeComponent::Initialize() {
    OnAwake();
}

void SkyDomeComponent::OnAwake() {
    // 256バイトアライメントでマテリアル定数バッファを確保し、常時マップ状態にする
    if (!materialResource_) {
        auto* engine = GetEngine();
        if (engine && engine->GetDirectXCommon()) {
            size_t size = (sizeof(Material) + 255) & ~255;
            materialResource_ = engine->GetDirectXCommon()->CreateBufferResource(size);
            if (materialResource_) {
                HRESULT hr = materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedMaterialData_));
                if (!IRUFEMI_CHECK_HR(hr, "Failed to map SkyDome material constant buffer.")) {
                    materialResource_.Reset();
                    mappedMaterialData_ = nullptr;
                    return;
                }
            }
        }
    }

    ReloadTexture();
    UpdateMaterialBuffer();
}

void SkyDomeComponent::ReloadTexture() {
    auto* engine = GetEngine();
    if (!engine || !engine->GetTextureManager() || texturePath_.empty()) {
        return;
    }

    // 旧テクスチャを解放して新規ロードし、SRV インデックス更新とバッファ再転送を予約
    auto texManager = engine->GetTextureManager();
    if (textureHandle_.IsValid()) {
        texManager->ReleaseTexture(textureHandle_);
    }
    textureHandle_ = texManager->LoadTexture(texturePath_);
    textureIndex_ = texManager->GetSrvIndex(textureHandle_);
    isDirty_ = true;
}

void SkyDomeComponent::UpdateMaterialBuffer() {
    if (!mappedMaterialData_) {
        return;
    }

    // 無照明・Wrap サンプラーのスカイドーム用マテリアル定数を書き込み
    mappedMaterialData_->color = color_ * intensity_;
    mappedMaterialData_->enableLighting = 0;
    mappedMaterialData_->hasTexture = 1;
    mappedMaterialData_->lightingMode = 0;
    mappedMaterialData_->environmentCoefficient = 0.0f;
    mappedMaterialData_->metallic = 0.0f;
    mappedMaterialData_->roughness = 1.0f;
    mappedMaterialData_->useClampSampler = 0; // Wrapサンプラー使用
    mappedMaterialData_->alphaReference = 0.0f;
    mappedMaterialData_->textureIndex = textureIndex_;
    mappedMaterialData_->enableEffectMask = 0;

    // UV変換行列の作成
    Irufemi::Matrix4x4 mat = Irufemi::Math::MakeIdentity4x4();
    mat.m[0][0] = uvTiling_.x;
    mat.m[1][1] = uvTiling_.y;
    mat.m[3][0] = uvOffset_.x;
    mat.m[3][1] = uvOffset_.y;
    mappedMaterialData_->uvTransform = mat;
    isDirty_ = false;
}

void SkyDomeComponent::SyncRenderState() {
    // テクスチャの非同期ロード完了等で SRV インデックスが変化していないか監視し、変更があれば定数バッファを更新
    if (auto* engine = GetEngine()) {
        if (auto* texManager = engine->GetTextureManager(); texManager && textureHandle_.IsValid()) {
            const uint32_t resolvedIndex = texManager->GetSrvIndex(textureHandle_);
            if (resolvedIndex != textureIndex_) {
                textureIndex_ = resolvedIndex;
                isDirty_ = true;
            }
        }
    }
    if (isDirty_) {
        UpdateMaterialBuffer();
    }
}

void SkyDomeComponent::Update() {
    SyncRenderState();
}

void SkyDomeComponent::Draw() {
    if (!materialResource_) {
        return;
    }

    auto* engine = GetEngine();
    if (engine && engine->GetDrawManager()) {
        engine->GetDrawManager()->SubmitSkydome(materialResource_->GetGPUVirtualAddress());
    }
}

void SkyDomeComponent::SetTexturePath(const std::string& path) {
    texturePath_ = path;
    ReloadTexture();
    UpdateMaterialBuffer();
}

void SkyDomeComponent::OnRegisterProperties() {
    RegisterProperty("Texture Path", &texturePath_).OnChanged([this]() {
        ReloadTexture();
        UpdateMaterialBuffer();
    });
    RegisterProperty("Color", &color_).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("Intensity", &intensity_).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("UV Offset", &uvOffset_).OnChanged([this]() { isDirty_ = true; });
    RegisterProperty("UV Tiling", &uvTiling_).OnChanged([this]() { isDirty_ = true; });
}

nlohmann::json SkyDomeComponent::Serialize() {
    nlohmann::json j;
    j["texturePath"] = texturePath_;
    j["color"] = {color_.x, color_.y, color_.z, color_.w};
    j["intensity"] = intensity_;
    j["uvOffset"] = {uvOffset_.x, uvOffset_.y};
    j["uvTiling"] = {uvTiling_.x, uvTiling_.y};
    return j;
}

void SkyDomeComponent::Deserialize(const nlohmann::json& j) {
    // JSON からテクスチャ・色・強度・UV 設定を復元し、テクスチャと定数バッファを再構築
    if (j.contains("texturePath") && j["texturePath"].is_string()) {
        texturePath_ = j["texturePath"].get<std::string>();
    }
    if (j.contains("color") && j["color"].is_array() && j["color"].size() >= 4) {
        const auto& arr = j["color"];
        if (arr[0].is_number() && arr[1].is_number() && arr[2].is_number() && arr[3].is_number()) {
            color_ = {arr[0].get<float>(), arr[1].get<float>(), arr[2].get<float>(), arr[3].get<float>()};
        }
    }
    if (j.contains("intensity") && j["intensity"].is_number()) {
        intensity_ = j["intensity"].get<float>();
    }
    if (j.contains("uvOffset") && j["uvOffset"].is_array() && j["uvOffset"].size() >= 2) {
        const auto& arr = j["uvOffset"];
        if (arr[0].is_number() && arr[1].is_number()) {
            uvOffset_ = {arr[0].get<float>(), arr[1].get<float>()};
        }
    }
    if (j.contains("uvTiling") && j["uvTiling"].is_array() && j["uvTiling"].size() >= 2) {
        const auto& arr = j["uvTiling"];
        if (arr[0].is_number() && arr[1].is_number()) {
            uvTiling_ = {arr[0].get<float>(), arr[1].get<float>()};
        }
    }

    ReloadTexture();
    UpdateMaterialBuffer();
}

} // namespace Irufemi
