#include "Renderer/System/Core/BaseModel.h"
#include "Core/System/IrufemiEngine.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Renderer/System/Core/BaseResource.h"
#include "Resource/Model/ModelManager.h"
#include <algorithm>

namespace Irufemi {

IrufemiEngine* BaseModel::engine_ = nullptr;

BaseModel::~BaseModel() {
    auto* engine = GetEngineInstance();
    if (!engine) {
        return;
    }

    if (transformCbIndex_ != static_cast<uint32_t>(-1)) {
        if (auto* tbm = engine->GetTransformBufferManager()) {
            tbm->Free(transformCbIndex_);
        }
        transformCbIndex_ = static_cast<uint32_t>(-1);
    }

    if (auto* modelManager = engine->GetObjModelManager()) {
        if (modelHandle_.IsValid()) {
            modelManager->ReleaseModel(modelHandle_);
            modelHandle_ = ResourceHandle();
        }
        if (nextModelHandle_.IsValid()) {
            modelManager->ReleaseModel(nextModelHandle_);
            nextModelHandle_ = ResourceHandle();
        }
    }
}

D3D12_GPU_VIRTUAL_ADDRESS BaseModel::GetTransformationGpuAddress() const {
    auto* engine = GetEngineInstance();
    if (transformCbIndex_ == static_cast<uint32_t>(-1) || !engine || !engine->GetTransformBufferManager()) {
        return 0;
    }
    auto* dxCommon = BaseResource::GetDirectXCommon();
    if (!dxCommon) {
        return 0;
    }
    return engine->GetTransformBufferManager()->GetGPUVirtualAddress(transformCbIndex_, dxCommon->GetFrameIndex());
}

std::shared_ptr<ObjModel> BaseModel::GetCpuModel() const {
    if (auto* engine = GetEngineInstance(); engine && engine->GetObjModelManager()) {
        if (auto m = engine->GetObjModelManager()->Resolve(modelHandle_)) {
            return m->cpuModel;
        }
    }
    return nullptr;
}

size_t BaseModel::GetMeshCount() const {
    if (auto* engine = GetEngineInstance(); engine && engine->GetObjModelManager()) {
        if (auto m = engine->GetObjModelManager()->Resolve(modelHandle_)) {
            if (m->cpuModel) {
                return m->cpuModel->meshes.size();
            }
        }
    }
    return 0;
}

const ObjMaterial* BaseModel::GetMaterial(size_t meshIndex) const {
    if (auto* engine = GetEngineInstance(); engine && engine->GetObjModelManager()) {
        if (auto m = engine->GetObjModelManager()->Resolve(modelHandle_)) {
            if (m->cpuModel && meshIndex < m->cpuModel->meshes.size()) {
                return &m->cpuModel->meshes[meshIndex].material;
            }
        }
    }
    return nullptr;
}

ObjMaterial* BaseModel::GetMaterial(size_t meshIndex) {
    if (auto* engine = GetEngineInstance(); engine && engine->GetObjModelManager()) {
        if (auto m = engine->GetObjModelManager()->Resolve(modelHandle_)) {
            if (m->cpuModel && meshIndex < m->cpuModel->meshes.size()) {
                return &m->cpuModel->meshes[meshIndex].material;
            }
        }
    }
    return nullptr;
}

void BaseModel::UpdateMaterials() {
    auto* engine = GetEngineInstance();
    if (!engine || !engine->GetObjModelManager()) {
        return;
    }
    auto m = engine->GetObjModelManager()->Resolve(modelHandle_);
    if (!m || !m->cpuModel || meshResources_.empty()) {
        return;
    }

    // 全メッシュのマテリアルを更新
    for (size_t i = 0; i < m->cpuModel->meshes.size(); ++i) {
        if (i >= meshResources_.size()) {
            break;
        }

        auto& res = meshResources_[i];
        if (!res->GetMaterialData()) {
            continue;
        }

        const ObjMaterial* cpuMatPtr = &m->cpuModel->meshes[i].material;
        if (!materialOverrides_.empty()) {
            auto it = materialOverrides_.find(i);
            if (it != materialOverrides_.end()) {
                cpuMatPtr = &it->second;
            }
        }
        const ObjMaterial& cpuMat = *cpuMatPtr;
        Material* mappedData = res->GetMaterialData();

        // インスタンスカラーとマテリアルカラーを乗算
        mappedData->color.x = cpuMat.color.x * color_.x;
        mappedData->color.y = cpuMat.color.y * color_.y;
        mappedData->color.z = cpuMat.color.z * color_.z;
        mappedData->color.w = std::clamp(cpuMat.color.w * color_.w, 0.0f, 1.0f);

        // ライティングの有効状態 (個別上書き優先)
        int32_t finalEnableLighting =
            (enableLightingOverride_ != -1) ? (enableLightingOverride_ == 1) : (cpuMat.enableLighting ? 1 : 0);
        mappedData->enableLighting = finalEnableLighting;

        mappedData->uvTransform = cpuMat.uvTransform;
        mappedData->metallic = cpuMat.metallic;
        mappedData->roughness = cpuMat.roughness;
        mappedData->hasTexture = !cpuMat.textureFilePath.empty();

        // 映り込み係数 (モデル値 * インスタンス係数)
        mappedData->environmentCoefficient = cpuMat.environmentCoefficient * environmentCoefficient_;

        // ライティングモード (個別上書き優先、指定なしならモデル値、ライティング無効なら0)
        if (lightingModeOverride_ != -1) {
            mappedData->lightingMode = lightingModeOverride_;
        } else {
            mappedData->lightingMode = finalEnableLighting ? cpuMat.lightingMode : 0;
        }

        // サンプラー設定 (個別上書き優先)
        mappedData->useClampSampler =
            (useClampSamplerOverride_ != -1) ? useClampSamplerOverride_ : cpuMat.useClampSampler;

        // アルファテスト用閾値
        mappedData->alphaReference = cpuMat.alphaReference;

        // エフェクトマスクとカスタムエフェクトの設定
        mappedData->enableEffectMask = enableEffectMask_ ? 1 : cpuMat.enableEffectMask;
        mappedData->customEffectType = customEffectType_ != 0 ? customEffectType_ : cpuMat.customEffectType;
        mappedData->customEffectParam = customEffectParam_ != 0.0f ? customEffectParam_ : cpuMat.customEffectParam;

        // (マテリアルバッファへの転送は SyncBeforeDraw() で行われるため、ここでは SyncMaterialData は呼ばない)
    }
}

} // namespace Irufemi
