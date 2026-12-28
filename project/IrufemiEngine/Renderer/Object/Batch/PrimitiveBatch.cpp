#include "Core/Utility/ErrorUtility.h"
#include "Renderer/Object/Batch/PrimitiveBatch.h"
#include <cassert>
#include <cmath>
#include "Core/System/IrufemiEngine.h"
#include "Resource/Texture/TextureManager.h"
#include "Renderer/DrawManager.h"

namespace Irufemi {

void PrimitiveBatch::Initialize(Irufemi::PrimitiveType type, const std::string& textureName) {
    type_ = type;
    isCustomPrimitive_ = false;
    boundingSphereRadius_ = 1.0f; // 基本形状の半径

    EnsureMaterialResources();
    EnsureSharedTexture(textureName);
}

void PrimitiveBatch::InitializeRing(const RingParams& params, const std::string& textureName) {
    type_ = Irufemi::PrimitiveType::Ring;
    isCustomPrimitive_ = true;

    // 既存のカスタムリング用バッファがあれば GPU 完了後に遅延解放する
    if (dx_) {
        if (customPrimitiveResource_.vertexResource) {
            dx_->ReleaseAfterFence(std::move(customPrimitiveResource_.vertexResource));
        }
        if (customPrimitiveResource_.indexResource) {
            dx_->ReleaseAfterFence(std::move(customPrimitiveResource_.indexResource));
        }
    }

    // パラメータからリング形状を生成し、専用の GPU リソースを構築する
    PrimitiveData ringData = PrimitiveManager::CreateRing(params);
    if (primitiveManager_) {
        primitiveManager_->CreateGPUResource(ringData, customPrimitiveResource_);
    }

    // リング頂点群から外接球半径を算出
    float maxDistSq = 0.0f;
    for (const auto& v : ringData.vertices) {
        float distSq = v.position.x * v.position.x + v.position.y * v.position.y + v.position.z * v.position.z;
        if (distSq > maxDistSq) {
            maxDistSq = distSq;
        }
    }
    boundingSphereRadius_ = (maxDistSq > 0.0f) ? std::sqrt(maxDistSq) : 1.0f;

    EnsureMaterialResources();
    EnsureSharedTexture(textureName);
}

void PrimitiveBatch::EnsureMaterialResources() {
    if (!dx_) {
        return;
    }
    // 共有マテリアル定数バッファのスロットを確保し、標準 PBR 初期値を全フレームへ反映する
    if (auto engine = dx_->GetEngine()) {
        if (materialCbIndex_ == static_cast<uint32_t>(-1)) {
            materialCbIndex_ = engine->GetMaterialBufferManager()->Allocate();
        }
    }
    cpuMaterialData_.color = {1.0f, 1.0f, 1.0f, 1.0f};
    cpuMaterialData_.enableLighting = 1;
    cpuMaterialData_.uvTransform = Irufemi::Math::MakeIdentity4x4();
    cpuMaterialData_.metallic = 0.0f;
    cpuMaterialData_.roughness = 0.5f;
    cpuMaterialData_.environmentCoefficient = 0.0f;
    cpuMaterialData_.hasTexture = 1;
    cpuMaterialData_.lightingMode = 3;

    if (auto engine = dx_->GetEngine()) {
        if (materialCbIndex_ != static_cast<uint32_t>(-1)) {
            for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
                engine->GetMaterialBufferManager()->Update(materialCbIndex_, cpuMaterialData_, i);
            }
        }
    }
}

void PrimitiveBatch::EnsureSharedTexture(const std::string& textureName) {
    if (!textureManager_) {
        return;
    }
    // 既存テクスチャを解放した上で指定テクスチャを読み込む
    if (textureHandle_.IsValid()) {
        textureManager_->ReleaseTexture(textureHandle_);
    }
    if (!textureName.empty()) {
        textureHandle_ = textureManager_->LoadTexture(textureName);
    } else {
        textureHandle_ = ResourceHandle();
    }
}

float PrimitiveBatch::GetBoundingSphereRadius() const {
    return boundingSphereRadius_;
}

void PrimitiveBatch::Draw() {
    if (!drawManager_ || (instances_.empty() && instanceWorlds_.empty())) {
        return;
    }

    SyncBeforeDraw();

    // カスタム形状または標準プリミティブの GPU リソースを参照する
    const PrimitiveResource* res = nullptr;
    if (isCustomPrimitive_) {
        res = &customPrimitiveResource_;
    } else if (primitiveManager_) {
        res = &primitiveManager_->GetStandardResource(type_);
    }

    if (!res || !res->vertexResource) {
        return;
    }

    // プリミティブバッチ描画パケットを組み立てて DrawManager へ送信する
    RenderPackets::PrimitiveBatchPacket p{};
    p.vertexBufferView = res->vertexBufferView;
    p.indexBufferView = res->indexBufferView;
    p.indexCount = res->indexCount;

    p.materialAddress = GetMaterialVAddress();
    p.instancingSrvHandleGPU = GetInstancingSrvHandleGPU();
    p.instanceCount = GetInstanceCount();

    p.blendMode = GetBlendMode();
    p.depthWrite = GetDepthWrite();
    p.cullMode = GetCullMode();
    p.castShadows = GetCastShadows();
    p.customPSO = GetCustomPSO();
    p.customCBVAddress = GetCustomCBVAddress();

    drawManager_->SubmitPrimitiveBatch(p);
}

} // namespace Irufemi
