#include "Core/Utility/ErrorUtility.h"
#include "Core/Utility/Log.h"
#include <iostream>
#include "Renderer/Object/Batch/ModelBatch.h"
#include <cassert>
#include "Core/System/IrufemiEngine.h"
#include "Resource/Model/ModelManager.h"
#include "Resource/Texture/TextureManager.h"
#include "Renderer/DrawManager.h"

namespace Irufemi {

ModelManager* ModelBatch::modelManager_ = nullptr;

void ModelBatch::Initialize(const std::string& objFilename) {
    // モデルの非同期ロードを依頼し、既にキャッシュ読み込み済みであれば即時リソース初期化する。
    // 未完了の場合は Draw() 側でロード完了を検知したタイミングで遅延初期化する。
    auto* mm = GetModelManagerInstance();
    IRUFEMI_ASSERT(mm && "ModelBatch::Initialize: ModelManager is not set.");
    if (!mm) {
        return;
    }
    modelHandle_ = mm->LoadModel(objFilename);
    isResourcesInitialized_ = false;

    if (auto m = mm->Resolve(modelHandle_)) {
        if (m->status.load() == ManagedModel::LoadingStatus::Loaded && m->cpuModel) {
            InitializeResources();
        }
    }
}

void ModelBatch::InitializeResources() {
    // ModelBatch は GPU 駆動インスタンシングの簡潔さと高速性を優先し、先頭1メッシュ限定でバッチ描画を行う。
    auto* mm = GetModelManagerInstance();
    auto m = mm ? mm->Resolve(modelHandle_) : nullptr;
    if (!m || !m->cpuModel || m->cpuModel->meshes.empty()) {
        return;
    }
    if (m->cpuModel->meshes.size() > 1) {
        Log::OutPutLog(std::cerr,
                       "[ModelBatch] Warning: Model has multiple meshes (" +
                           std::to_string(m->cpuModel->meshes.size()) +
                           "), but ModelBatch only renders the first mesh. Additional meshes will be ignored.\n");
    }
    const auto& mesh = m->cpuModel->meshes.front();

    CreateMaterialResources(mesh);
    EnsureSharedTexture(mesh);

    isResourcesInitialized_ = true;
}

const Irufemi::GpuMesh* ModelBatch::GetGpuMesh() const {
    auto* mm = GetModelManagerInstance();
    auto m = mm ? mm->Resolve(modelHandle_) : nullptr;
    if (m && !m->gpuMeshes.empty()) {
        return m->gpuMeshes.front().get();
    }
    return nullptr;
}

void ModelBatch::CreateMaterialResources(const ObjMesh& mesh) {
    auto* dx = GetDirectXCommonInstance();
    if (dx) {
        if (auto engine = dx->GetEngine()) {
            if (auto* matMgr = engine->GetMaterialBufferManager()) {
                if (materialCbIndex_ == static_cast<uint32_t>(-1)) {
                    materialCbIndex_ = matMgr->Allocate();
                }
            }
        }
    }
    if (!hasCustomColor_) {
        cpuMaterialData_.color = mesh.material.color;
    }
    cpuMaterialData_.enableLighting = mesh.material.enableLighting;
    cpuMaterialData_.uvTransform = mesh.material.uvTransform;
    cpuMaterialData_.metallic = mesh.material.metallic;
    cpuMaterialData_.roughness = mesh.material.roughness;
    cpuMaterialData_.environmentCoefficient = 0.0f;
    cpuMaterialData_.hasTexture = !mesh.material.textureFilePath.empty();
    cpuMaterialData_.lightingMode = mesh.material.enableLighting ? 3 : 0;
    if (cpuMaterialData_.color.w <= 0.0f) {
        cpuMaterialData_.color.w = 1.0f;
    }

    if (dx) {
        if (auto engine = dx->GetEngine()) {
            if (auto* matMgr = engine->GetMaterialBufferManager();
                matMgr && materialCbIndex_ != static_cast<uint32_t>(-1)) {
                for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
                    matMgr->Update(materialCbIndex_, cpuMaterialData_, i);
                }
            }
        }
    }
}

void ModelBatch::EnsureSharedTexture(const ObjMesh& mesh) {
    auto* textureManager = GetTextureManagerInstance();
    if (!textureManager) {
        return;
    }
    if (textureHandle_.IsValid()) {
        textureManager->ReleaseTexture(textureHandle_);
    }
    if (!mesh.material.textureFilePath.empty()) {
        textureHandle_ = textureManager->LoadTexture(mesh.material.textureFilePath);
    } else {
        textureHandle_ = ResourceHandle();
    }
}

float ModelBatch::GetBoundingSphereRadius() const {
    auto* mm = GetModelManagerInstance();
    auto m = mm ? mm->Resolve(modelHandle_) : nullptr;
    return m && m->cpuModel ? m->cpuModel->boundingSphere.radius : 0.0f;
}

bool ModelBatch::SyncResources() {
    if (isResourcesInitialized_) {
        return true;
    }
    auto* mm = GetModelManagerInstance();
    auto m = mm ? mm->Resolve(modelHandle_) : nullptr;
    if (m && m->status.load() == ManagedModel::LoadingStatus::Loaded && m->cpuModel) {
        InitializeResources();
        return isResourcesInitialized_;
    }
    return false;
}

void ModelBatch::Draw() {
    // 非同期ロード完了待ちの遅延初期化: ロード済みになった初回フレームでマテリアル・テクスチャを構築する
    if (!SyncResources()) {
        return; // ロード未完了のため今フレームは描画スキップ
    }

    const GpuMesh* mesh = GetGpuMesh();
    if (!mesh || mesh->vertexCount == 0 || (instances_.empty() && instanceWorlds_.empty())) {
        return;
    }

    // CPU 側に積まれたインスタンス配列（TransformData 等）を今フレーム用の GPU バッファへ同期転送
    SyncBeforeDraw();

    RenderPackets::ModelBatchPacket p{};
    p.gpuMesh = mesh;
    p.materialAddress = GetMaterialVAddress();

    if (useGPUCulling_) {
        // GPU 駆動カリングパス（ExecuteIndirect）:
        // CPU は軽量な入力インスタンス群と初期コマンドバッファのみ渡し、
        // 視錐台判定・可視インスタンス詰込み・最終描画数のカウントは GPUCulling.CS.hlsl で完結させる。
        p.useGPUCulling = true;
        p.instancingSrvHandleGPU = GetOutputInstancesSrvHandleGPU();
        p.indirectCommandBuffer = GetIndirectCommandBuffer();
        p.indirectCommandUploadBuffer = GetIndirectCommandUploadBuffer();
        p.indirectCommandUav = GetIndirectCommandUavHandleGPU();
        p.cullingDataAddress = GetCullingDataAddress();
        p.inputInstancesSrv = GetInstancingSrvHandleGPU();
        p.outputInstancesUav = GetOutputInstancesUavHandleGPU();
        p.outputInstancesBuffer = GetOutputInstanceBuffer();
        p.maxInstanceCount = GetMaxInstanceCount();
        p.instanceCount = GetMaxInstanceCount(); // CPU側での最大数をセットしておく(実描画数はGPU側が決定)

        // ExecuteIndirect 用の描画引数を UploadBuffer へ初期化:
        // InstanceCount を 0 でリセットしておき、GPUCulling.CS.hlsl の InterlockedAdd で可視個体数だけ加算させる。
        if (ID3D12Resource* uploadBuffer = GetIndirectCommandUploadBuffer()) {
            D3D12_DRAW_INDEXED_ARGUMENTS args{};
            args.IndexCountPerInstance = mesh->indexCount > 0 ? mesh->indexCount : mesh->vertexCount;
            args.InstanceCount = 0; // 初期値は0
            args.StartIndexLocation = 0;
            args.BaseVertexLocation = 0;
            args.StartInstanceLocation = 0;

            uint8_t* dst = nullptr;
            if (SUCCEEDED(uploadBuffer->Map(0, nullptr, reinterpret_cast<void**>(&dst)))) {
                std::memcpy(dst, &args, sizeof(args));
                uploadBuffer->Unmap(0, nullptr);
            }
        }
    } else {
        p.useGPUCulling = false;
        p.instancingSrvHandleGPU = GetInstancingSrvHandleGPU();
        p.instanceCount = GetInstanceCount();
    }
    p.blendMode = GetBlendMode();
    p.depthWrite = GetDepthWrite();
    p.cullMode = GetCullMode();
    p.castShadows = GetCastShadows();
    p.customPSO = GetCustomPSO();
    p.customCBVAddress = GetCustomCBVAddress();

    if (auto* drawManager = GetDrawManagerInstance()) {
        drawManager->SubmitModelBatch(p);
    }
}

void ModelBatch::Draw(bool /*isUI*/) {
    // Overloaded draw for UI, if necessary
    Draw();
}

} // namespace Irufemi
