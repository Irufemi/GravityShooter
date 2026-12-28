#include "Renderer/System/ParticleGPU/GPUParticleManager.h"
#include <cstdint>
#include "Renderer/DrawManager.h"
#include "Core/System/IrufemiEngine.h"

namespace Irufemi {

void GPUParticleManager::Initialize() {
    // 既存のパーティクルシステム群・フィールドスロット管理テーブルをすべて初期化する
    auto state = state_.Write();
    state->idLookup.clear();
    state->systems.clear();
    state->nextSystemId = 1;
    state->globalFields.clear();
    state->freeFieldIndices.clear();
    state->fieldSlotGenerations.clear();
    state->nextFieldIndex = 0;
}

void GPUParticleManager::Update() {
    auto state = state_.Write();
    for (auto& pair : state->systems) {
        if (pair.second && pair.second->system) {
            pair.second->system->Update();
        }
    }
}

void GPUParticleManager::Draw() {
    auto state = state_.Write();
    for (auto& pair : state->systems) {
        if (pair.second && pair.second->system) {
            pair.second->system->Draw();
        }
    }
}

void GPUParticleManager::Finalize() {
    auto state = state_.Write();
    state->idLookup.clear();
    state->systems.clear();
    state->nextSystemId = 1;
    state->globalFields.clear();
    state->freeFieldIndices.clear();
    state->fieldSlotGenerations.clear();
    state->nextFieldIndex = 0;
}

void GPUParticleManager::ClearAllParticles() {
    auto state = state_.Write();
    for (auto& pair : state->systems) {
        if (pair.second && pair.second->system) {
            pair.second->system->Clear();
        }
    }
}

void GPUParticleManager::WarmUp() {
    auto state = state_.Write();
    for (auto& pair : state->systems) {
        if (pair.second && pair.second->system) {
            pair.second->system->Clear();
        }
    }
}

GPUParticleManager::EmitterHandle GPUParticleManager::RegisterEmitter(const std::string& texturePath,
                                                                      Irufemi::BlendMode blendMode, bool isUnscaledTime,
                                                                      bool enableLighting,
                                                                      PSOManager::DepthWrite depthWrite) {
    auto state = state_.Write();
    // テクスチャ・ブレンド・ライティング等の描画状態キーごとに GPUParticleSystem をバケット共有する
    SystemKey key{texturePath, blendMode, isUnscaledTime, enableLighting, depthWrite};
    auto& ctxPtr = state->systems[key];
    if (!ctxPtr) {
        ctxPtr = std::make_unique<SystemContext>();
    }
    auto& ctx = *ctxPtr;

    if (!ctx.system) {
        // 該当バケットが未生成であれば新しい GPUParticleSystem を初期化して ID ルックアップに登録する
        ctx.systemId = state->nextSystemId++;
        ctx.system = std::make_unique<GPUParticleSystem>();
        ctx.system->Initialize(texturePath);
        ctx.system->SetBlendMode(blendMode);
        ctx.system->SetUnscaledTime(isUnscaledTime);
        ctx.system->SetEnableLighting(enableLighting);
        ctx.system->SetDepthWrite(depthWrite);
        ctx.system->SetGlobalFields(&state->globalFields);
        state->idLookup[ctx.systemId] = ctxPtr.get();
    }

    // 解放済みスロットがあれば再利用し、なければ新規スロットを払い出す
    uint32_t assignedIndex = 0;
    if (!ctx.freeIndices.empty()) {
        assignedIndex = ctx.freeIndices.back();
        ctx.freeIndices.pop_back();
    } else {
        if (ctx.nextIndex >= GPUParticleSystem::kMaxEmitters) {
            return EmitterHandle{}; // 上限に達した場合は無効ハンドルを返す
        }
        assignedIndex = ctx.nextIndex++;
    }

    if (assignedIndex >= ctx.slotGenerations.size()) {
        ctx.slotGenerations.resize(assignedIndex + 1, 1);
    }

    // 割り当てたスロットを初期化し、世代番号付きハンドルを返す
    ctx.system->AllocateOrResetEmitterSlot(assignedIndex);

    EmitterHandle handle;
    handle.systemId = ctx.systemId;
    handle.emitterIndex = static_cast<uint16_t>(assignedIndex);
    handle.generation = ctx.slotGenerations[assignedIndex];
    return handle;
}

void GPUParticleManager::UnregisterEmitter(const EmitterHandle& handle) {
    if (!handle.IsValid()) {
        return;
    }

    auto state = state_.Write();
    auto it = state->idLookup.find(handle.systemId);
    if (it != state->idLookup.end()) {
        auto* ctx = it->second;
        if (handle.emitterIndex < ctx->slotGenerations.size() &&
            ctx->slotGenerations[handle.emitterIndex] == handle.generation) {
            ctx->system->DeactivateEmitterSlot(handle.emitterIndex);
            // 世代番号をインクリメントして古いハンドルを無効化
            ctx->slotGenerations[handle.emitterIndex]++;
            ctx->freeIndices.push_back(handle.emitterIndex);
        }
    }
}

void GPUParticleManager::UpdateEmitterData(const EmitterHandle& handle, const GPUParticleEmitter& data) {
    if (!handle.IsValid()) {
        return;
    }

    auto state = state_.Write();
    auto it = state->idLookup.find(handle.systemId);
    if (it != state->idLookup.end()) {
        auto* ctx = it->second;
        if (handle.emitterIndex < ctx->slotGenerations.size() &&
            ctx->slotGenerations[handle.emitterIndex] == handle.generation) {
            ctx->system->UpdateEmitterSlot(handle.emitterIndex, data);
        }
    }
}

void GPUParticleManager::SetMeshEmitterBuffer(EmitterHandle handle, D3D12_GPU_VIRTUAL_ADDRESS vbAddress) {
    MeshEmitterSource source{};
    source.vertexAddress = vbAddress;
    source.isSkinnedUAV = false;
    SetMeshEmitterSource(handle, source);
}

void GPUParticleManager::SetMeshEmitterSource(EmitterHandle handle, const MeshEmitterSource& source) {
    if (!handle.IsValid()) {
        return;
    }

    auto state = state_.Write();
    auto it = state->idLookup.find(handle.systemId);
    if (it != state->idLookup.end()) {
        auto* ctx = it->second;
        if (handle.emitterIndex < ctx->slotGenerations.size() &&
            ctx->slotGenerations[handle.emitterIndex] == handle.generation) {
            ctx->system->SetMeshEmitterSourceAt(handle.emitterIndex, source);
        }
    }
}

GPUParticleManager::FieldHandle GPUParticleManager::RegisterField() {
    auto state = state_.Write();
    // グローバル力場スロットを空きリストから再利用、または新規確保して無効状態（strength = 0）で初期化する
    uint32_t assignedIndex = 0;
    if (!state->freeFieldIndices.empty()) {
        assignedIndex = state->freeFieldIndices.back();
        state->freeFieldIndices.pop_back();
    } else {
        if (state->nextFieldIndex >= GPUParticleSystem::kMaxFields) {
            return FieldHandle{}; // 上限に達した場合は無効ハンドルを返す
        }
        assignedIndex = state->nextFieldIndex++;
        if (assignedIndex >= state->globalFields.size()) {
            state->globalFields.resize(assignedIndex + 1);
        }
    }

    if (assignedIndex >= state->fieldSlotGenerations.size()) {
        state->fieldSlotGenerations.resize(assignedIndex + 1, 1);
    }

    state->globalFields[assignedIndex] = ParticleField();

    FieldHandle handle;
    handle.index = assignedIndex;
    handle.generation = state->fieldSlotGenerations[assignedIndex];
    return handle;
}

void GPUParticleManager::UnregisterField(const FieldHandle& handle) {
    if (!handle.IsValid()) {
        return;
    }

    auto state = state_.Write();
    if (handle.index < state->globalFields.size() && handle.index < state->fieldSlotGenerations.size() &&
        state->fieldSlotGenerations[handle.index] == handle.generation) {
        state->globalFields[handle.index].strength = 0.0f; // Disable
        // 世代番号をインクリメントして二重解放・古いハンドルによる誤操作を防止
        state->fieldSlotGenerations[handle.index]++;
        state->freeFieldIndices.push_back(handle.index);
    }
}

void GPUParticleManager::UpdateFieldData(const FieldHandle& handle, const ParticleField& data) {
    if (!handle.IsValid()) {
        return;
    }

    auto state = state_.Write();
    if (handle.index < state->globalFields.size() && handle.index < state->fieldSlotGenerations.size() &&
        state->fieldSlotGenerations[handle.index] == handle.generation) {
        state->globalFields[handle.index] = data;
    }
}

int32_t GPUParticleManager::GetTotalEmittersUsed() const {
    auto state = state_.Read();
    int32_t totalEmitters = 0;
    for (const auto& pair : state->systems) {
        if (pair.second) {
            // nextIndex はこれまで割り当てた最大のインデックス（サイズ）。そこから解放済みの数を引く
            totalEmitters += static_cast<int32_t>(pair.second->nextIndex - pair.second->freeIndices.size());
        }
    }
    return totalEmitters;
}

void GPUParticleManager::ForEachSystemForDebug(
    const std::function<void(const std::string&, int32_t, int32_t, GPUParticleSystem*)>& visitor) {
    if (!visitor) {
        return;
    }
    auto state = state_.Write();
    for (auto& pair : state->systems) {
        if (!pair.second) {
            continue;
        }
        const std::string& textureName = pair.first.texturePath;
        auto& context = *pair.second;
        const int32_t activeEmitters = static_cast<int32_t>(context.nextIndex - context.freeIndices.size());
        visitor(textureName, activeEmitters, GPUParticleSystem::kMaxEmitters, context.system.get());
    }
}

} // namespace Irufemi
