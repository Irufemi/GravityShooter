#include "Renderer/System/Core/Object3DResource.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Renderer/Camera/Camera.h"
#include "Core/Math/Math.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/ErrorUtility.h"
#include "Resource/Texture/TextureManager.h"

namespace Irufemi {

Object3DResource::~Object3DResource() {
    Unmap();

    // 頂点・インデックスバッファをフェンス待機で遅延解放し、定数バッファスロットとテクスチャを返却する
    if (auto dxCommon = BaseResource::GetDirectXCommon()) {
        if (vertexResource_) {
            dxCommon->ReleaseAfterFence(std::move(vertexResource_));
        }
        if (indexResource_) {
            dxCommon->ReleaseAfterFence(std::move(indexResource_));
        }

        if (auto engine = dxCommon->GetEngine()) {
            if (materialCbIndex_ != static_cast<uint32_t>(-1)) {
                engine->GetMaterialBufferManager()->Free(materialCbIndex_);
            }
            if (transformCbIndex_ != static_cast<uint32_t>(-1)) {
                engine->GetTransformBufferManager()->Free(transformCbIndex_);
            }
        }
    }
    auto* tm = textureManager_;
    if (!tm) {
        if (auto dxCommon = BaseResource::GetDirectXCommon()) {
            if (auto engine = dxCommon->GetEngine()) {
                tm = engine->GetTextureManager();
            }
        }
    }
    if (tm && textureHandle_.IsValid()) {
        tm->ReleaseTexture(textureHandle_);
    }
}

void Object3DResource::CreateResource() {
    auto* dxCommon = GetDxCommon();
    if (!dxCommon) {
        return;
    }

    // 頂点データが存在すれば既存リソースを遅延解放して頂点バッファ・VBV を再構築する
    if (!vertexDataList_.empty()) {
        if (vertexResource_) {
            if (vertexData_) {
                vertexResource_->Unmap(0, nullptr);
                vertexData_ = nullptr;
            }
            dxCommon->ReleaseAfterFence(std::move(vertexResource_));
        }
        vertexResource_ = dxCommon->CreateBufferResource(sizeof(VertexData) * vertexDataList_.size());
        vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
        vertexBufferView_.SizeInBytes = static_cast<UINT>(sizeof(VertexData) * vertexDataList_.size());
        vertexBufferView_.StrideInBytes = sizeof(VertexData);
    }

    // インデックスデータが存在すれば既存リソースを遅延解放してインデックスバッファ・IBV を再構築する
    if (!indexDataList_.empty()) {
        if (indexResource_) {
            if (indexData_) {
                indexResource_->Unmap(0, nullptr);
                indexData_ = nullptr;
            }
            dxCommon->ReleaseAfterFence(std::move(indexResource_));
        }
        indexResource_ = dxCommon->CreateBufferResource(sizeof(uint32_t) * indexDataList_.size());
        indexBufferView_.BufferLocation = indexResource_->GetGPUVirtualAddress();
        indexBufferView_.SizeInBytes = static_cast<UINT>(sizeof(uint32_t) * indexDataList_.size());
        indexBufferView_.Format = DXGI_FORMAT_R32_UINT;
        indexCount_ = static_cast<uint32_t>(indexDataList_.size());
    }

    // マテリアルおよび Transform 定数バッファスロットを確保し、PBR デフォルト値を初期化する
    if (auto engine = dxCommon->GetEngine()) {
        if (materialCbIndex_ == static_cast<uint32_t>(-1)) {
            materialCbIndex_ = engine->GetMaterialBufferManager()->Allocate();

            cpuMaterialData_.color = {1, 1, 1, 1};
            cpuMaterialData_.enableLighting = true;
            cpuMaterialData_.uvTransform = Irufemi::Math::MakeIdentity4x4();
            cpuMaterialData_.metallic = 0.0f;
            cpuMaterialData_.roughness = 0.5f;
            cpuMaterialData_.environmentCoefficient = 0.0f;

            for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
                engine->GetMaterialBufferManager()->Update(materialCbIndex_, cpuMaterialData_, i);
            }
        }

        if (transformCbIndex_ == static_cast<uint32_t>(-1)) {
            transformCbIndex_ = engine->GetTransformBufferManager()->Allocate();
        }
    }

    ResolveCustomPSO();
}

void Object3DResource::Map() {
    if (vertexResource_) {
        HRESULT hr = vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));
        ASSERT_IF_FAILED(hr);
    }
    if (indexResource_) {
        HRESULT hr = indexResource_->Map(0, nullptr, reinterpret_cast<void**>(&indexData_));
        ASSERT_IF_FAILED(hr);
    }
}

void Object3DResource::Unmap() {
    if (vertexResource_ && vertexData_) {
        vertexResource_->Unmap(0, nullptr);
        vertexData_ = nullptr;
    }
    if (indexResource_ && indexData_) {
        indexResource_->Unmap(0, nullptr);
        indexData_ = nullptr;
    }
}

void Object3DResource::UpdateTransform(const Camera& camera) {

    transformationMatrix_.world =
        Irufemi::Math::MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
    // CPU側のマテリアルキャッシュにのみ反映させる

    // 法線変換用：平行移動を除いた World を使う
    Irufemi::Matrix4x4 worldForNormal = transformationMatrix_.world;
    worldForNormal.m[3][0] = 0.0f;
    worldForNormal.m[3][1] = 0.0f;
    worldForNormal.m[3][2] = 0.0f;
    worldForNormal.m[3][3] = 1.0f;

    // 逆転置行列を計算
    transformationMatrix_.WorldInverseTranspose = Irufemi::Math::Transpose(Irufemi::Math::Inverse(worldForNormal));

    // マテリアルの CPUキャッシュ更新 (描画直前の SyncBeforeDraw で GPUへ送られる)
    cpuMaterialData_.uvTransform =
        Irufemi::Math::MakeAffineMatrix(uvTransform_.scale, uvTransform_.rotate, uvTransform_.translate);

    MarkAsDirty();
}

D3D12_GPU_VIRTUAL_ADDRESS Object3DResource::GetMaterialVAddress() const {
    if (materialCbIndex_ == static_cast<uint32_t>(-1)) {
        return 0;
    }
    auto* dxCommon = BaseResource::GetDirectXCommon();
    if (!dxCommon || !dxCommon->GetEngine() || !dxCommon->GetEngine()->GetMaterialBufferManager()) {
        return 0;
    }
    return dxCommon->GetEngine()->GetMaterialBufferManager()->GetGPUVirtualAddress(materialCbIndex_,
                                                                                   dxCommon->GetFrameIndex());
}

D3D12_GPU_VIRTUAL_ADDRESS Object3DResource::GetTransformVAddress() const {
    auto* dxCommon = BaseResource::GetDirectXCommon();
    if (!dxCommon || !dxCommon->GetEngine() || !dxCommon->GetEngine()->GetTransformBufferManager()) {
        return 0;
    }
    // 外部共有の Transform スロットが設定されている場合はそちらを優先して返す
    if (externalTransformCbIndex_) {
        return dxCommon->GetEngine()->GetTransformBufferManager()->GetGPUVirtualAddress(*externalTransformCbIndex_,
                                                                                        dxCommon->GetFrameIndex());
    }
    if (transformCbIndex_ == static_cast<uint32_t>(-1)) {
        return 0;
    }
    return dxCommon->GetEngine()->GetTransformBufferManager()->GetGPUVirtualAddress(transformCbIndex_,
                                                                                    dxCommon->GetFrameIndex());
}

void Object3DResource::SyncBeforeDraw() {
    auto* dxCommon = BaseResource::GetDirectXCommon();
    if (!dxCommon) {
        return;
    }
    uint32_t frameIndex = dxCommon->GetFrameIndex();

    if (CheckAndClearDirty(frameIndex)) {
        if (auto engine = dxCommon->GetEngine()) {
            // 外部バッファがなければ自身を更新
            if (!externalTransformCbIndex_ && transformCbIndex_ != static_cast<uint32_t>(-1)) {
                engine->GetTransformBufferManager()->Update(transformCbIndex_, transformationMatrix_, frameIndex);
            }

            // テクスチャのインデックスを解決して反映
            auto* tm = textureManager_;
            if (!tm) {
                tm = engine->GetTextureManager();
            }
            if (tm) {
                cpuMaterialData_.textureIndex = tm->GetSrvIndex(textureHandle_);
                if (envMapHandle_.IsValid()) {
                    cpuMaterialData_.envMapIndex = tm->GetSrvIndex(envMapHandle_);
                } else {
                    cpuMaterialData_.envMapIndex = tm->GetWhiteCubeMapSrvIndex();
                }
            } else {
                cpuMaterialData_.textureIndex = 0;
                cpuMaterialData_.envMapIndex = 0;
            }

            // マテリアルデータを更新
            if (materialCbIndex_ != static_cast<uint32_t>(-1)) {
                engine->GetMaterialBufferManager()->Update(materialCbIndex_, cpuMaterialData_, frameIndex);
            }
        }
    }
}

} // namespace Irufemi
