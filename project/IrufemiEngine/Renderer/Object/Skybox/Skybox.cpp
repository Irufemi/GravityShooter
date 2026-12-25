#include "Renderer/Object/Skybox/Skybox.h"
#include <cstdint>
#include "Renderer/Camera/CameraManager.h"

#include "Core/System/IrufemiEngine.h"
#include "Core/Math/Math.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Renderer/DrawManager.h"
#include "Resource/Texture/TextureManager.h"
#include "Renderer/Camera/Camera.h"
#ifdef USE_IMGUI
#include "imgui/imgui.h"
#endif
#include "Renderer/Object/PrimitiveManager.h"

namespace Irufemi {

IrufemiEngine* Skybox::engine_ = nullptr;

Skybox::Skybox() = default;

Skybox::~Skybox() {
    if (engine_ && engine_->GetTextureManager() && textureHandle_.IsValid()) {
        engine_->GetTextureManager()->ReleaseTexture(textureHandle_);
    }
}

void Skybox::Initialize(const std::string& textureName) {
    if (!engine_) {
        return;
    }
    // PrimitiveManager からスカイボックス用の共有 GPU バッファ（VBV / IBV）を取得
    PrimitiveManager* primitiveManager = engine_->GetPrimitiveManager();
    if (!primitiveManager) {
        return;
    }
    const PrimitiveResource& primitiveRes = primitiveManager->GetStandardResource(Irufemi::PrimitiveType::Skybox);
    vertexBufferView_ = primitiveRes.vertexBufferView;
    indexBufferView_ = primitiveRes.indexBufferView;
    indexCount_ = primitiveRes.indexCount;

    CreateResource();
    MapResource();

    if (Camera* activeCam = engine_->GetCameraManager()->GetActiveCamera()) {
        lastViewMatrix_ = activeCam->GetViewMatrix();
        lastProjectionMatrix_ = activeCam->GetPerspectiveFovMatrix();
    }

    TextureManager* textureManager = engine_->GetTextureManager();

    if (textureHandle_.IsValid()) {
        textureManager->ReleaseTexture(textureHandle_);
        textureHandle_ = ResourceHandle();
    }

    if (textureName != "whiteCubeMap" && !textureName.empty()) {
        auto textureNames = textureManager->GetCubeMapNamesForDebug();
        if (!textureNames.empty()) {
            textureHandle_ = textureManager->LoadTexture(textureName);

            // コンボボックス用に selectedIndex を初期化
            auto it = std::find(textureNames.begin(), textureNames.end(), textureName);
            if (it != textureNames.end()) {
                selectedTextureIndex_ = static_cast<int32_t>(std::distance(textureNames.begin(), it));
            } else {
                selectedTextureIndex_ = 0;
            }
        }
    }
}

void Skybox::Update() {

    Irufemi::Matrix4x4 worldMatrix =
        Irufemi::Math::MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
    // シェーダー側でgCameraを使用するようになったためWVPの計算を省略
    transformationMatrix_.WVP = Irufemi::Math::MakeIdentity4x4();
    transformationMatrix_.World = worldMatrix;
    MarkAsDirty();
    if (Camera* activeCam = engine_->GetCameraManager()->GetActiveCamera()) {
        lastViewMatrix_ = activeCam->GetViewMatrix();
        lastProjectionMatrix_ = activeCam->GetPerspectiveFovMatrix();
    }
}

void Skybox::SyncBeforeDraw() {
    uint32_t frameIndex = engine_->GetDrawManager()->GetDxCommon()->GetFrameIndex();

    // [Bindless] テクスチャインデックスの反映
    if (materialBuffer_[frameIndex]) {
        TextureManager* tm = engine_->GetTextureManager();
        if (textureHandle_.IsValid()) {
            materialBuffer_[frameIndex]->textureIndex = tm->GetSrvIndex(textureHandle_);
        } else {
            materialBuffer_[frameIndex]->textureIndex = tm->GetWhiteCubeMapSrvIndex();
        }
    }

    if (CheckAndClearDirty(frameIndex)) {
        transformationBuffer_.Update(transformationMatrix_, frameIndex);
    }
}

void Skybox::Draw() {
    if (indexCount_ == 0 || !engine_) {
        return;
    }
    Camera* activeCam = engine_->GetCameraManager()->GetActiveCamera();
    if (!activeCam) {
        return;
    }

    // カメラの行列が変更されたか、オブジェクト自体が変更されたかチェック
    bool cameraChanged =
        (std::memcmp(&lastViewMatrix_, &activeCam->GetViewMatrix(), sizeof(Irufemi::Matrix4x4)) != 0 ||
         std::memcmp(&lastProjectionMatrix_, &activeCam->GetPerspectiveFovMatrix(), sizeof(Irufemi::Matrix4x4)) != 0);

    if (isDirtyBuffer_[engine_->GetDrawManager()->GetDxCommon()->GetFrameIndex()] || cameraChanged) {
        Update();
    }

    SyncBeforeDraw();

    DrawManager* drawManager = engine_->GetDrawManager();

    engine_->ApplyPSO("Skybox");

    uint32_t frameIndex = engine_->GetDrawManager()->GetDxCommon()->GetFrameIndex();
    auto* matRes = materialBuffer_.GetResource(frameIndex);
    auto* transRes = transformationBuffer_.GetResource(frameIndex);
    if (!matRes || !transRes) {
        return;
    }
    // [Bindless] gpuHandle を渡さない
    drawManager->SubmitSkybox(vertexBufferView_, indexBufferView_, matRes->GetGPUVirtualAddress(),
                              transRes->GetGPUVirtualAddress(), indexCount_);
}

void Skybox::Debug() {
#ifdef USE_IMGUI
    if (ImGui::CollapsingHeader("Skybox")) {
        TextureManager* textureManager = engine_->GetTextureManager();
        auto textureNames = textureManager->GetCubeMapNamesForDebug();

        if (!textureNames.empty()) {
            if (ImGui::Combo(
                    "Texture", &selectedTextureIndex_,
                    [](void* data, int32_t idx) {
                        auto* names = reinterpret_cast<std::vector<std::string>*>(data);
                        if (idx < 0 || idx >= static_cast<int32_t>(names->size())) {
                            return (const char*)nullptr;
                        }
                        return (*names)[idx].c_str();
                    },
                    &textureNames, static_cast<int32_t>(textureNames.size()))) {
                // 選択が変更された
                std::string selectedName = textureNames[selectedTextureIndex_];
                if (textureHandle_.IsValid()) {
                    textureManager->ReleaseTexture(textureHandle_);
                    textureHandle_ = ResourceHandle();
                }
                if (selectedName != "whiteCubeMap" && selectedName != "white") {
                    textureHandle_ = textureManager->LoadTexture(selectedName);
                }
            }
            if (ImGui::SliderFloat("Intensity", &materialData_.intensity, 0.0f, 10.0f)) {
                for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
                    if (materialBuffer_[i]) {
                        materialBuffer_[i]->intensity = materialData_.intensity;
                    }
                }
            }
        }
    }
#endif
}

void Skybox::CreateResource() {
    DirectXCommon* dxCommon = engine_->GetDrawManager()->GetDxCommon();

    // マテリアルとワールド変換状態をマルチバッファで確保
    materialBuffer_.Initialize(dxCommon);
    transformationBuffer_.Initialize(dxCommon);
}

void Skybox::MapResource() {
    materialData_.color = {1.0f, 1.0f, 1.0f, 1.0f};
    materialData_.intensity = 1.0f;
    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
        if (materialBuffer_[i]) {
            // 初期値
            materialBuffer_[i]->color = materialData_.color;
            materialBuffer_[i]->intensity = materialData_.intensity;
        }
        if (transformationBuffer_[i]) {
            // 初期行列
            transformationBuffer_[i]->WVP = Irufemi::Math::MakeIdentity4x4();
            transformationBuffer_[i]->World = Irufemi::Math::MakeIdentity4x4();
            transformationBuffer_[i]->WorldInverseTranspose = Irufemi::Math::MakeIdentity4x4();
        }
    }
}

} // namespace Irufemi
