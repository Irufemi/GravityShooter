#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include <cstdint>
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Pipeline/PSOManager.h"
#include <vector>

namespace Irufemi {

void VoxelParticleManager::Initialize(IrufemiEngine* engine) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    engine_ = engine;
}

void VoxelParticleManager::Finalize() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    oneShots_.clear();
    idLookup_.clear();
    systems_.clear();
}

VoxelParticleManager::EmitterHandle VoxelParticleManager::RegisterEmitter(const std::string& modelName,
                                                                          const Irufemi::Vector3Int& resolution) {
    // モデル名×解像度（SystemKey）ごとに VoxelParticleSystem を1つ共有し、
    // 同じモデルを使う複数エミッターを単一の GPU Compute / インスタンシング描画へ集約する。
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    SystemKey key{modelName, resolution};
    auto& contextPtr = systems_[key];

    if (!contextPtr) {
        contextPtr = std::make_unique<SystemContext>();
    }
    auto& context = *contextPtr;

    if (!context.system) {
        context.systemId = nextSystemId_++;
        context.system = std::make_unique<VoxelParticleSystem>();
        VoxelParticleSystem::SetEngine(engine_);
        context.system->Initialize(modelName, resolution);
        context.nextIndex = 0;
        idLookup_[context.systemId] = contextPtr.get();
    }

    // 返却済みスロット（freeIndices）があれば O(1) で再利用し、無ければ新規インデックスを払い出す
    // 非同期初期化完了前は maxInstances_ が初期値(1)のままのため、完了前は理論上限まで仮払い出しを許容する
    const uint32_t effectiveMaxInstances =
        context.system->IsReady() ? context.system->GetMaxInstances() : VoxelParticleSystem::kMaxSupportedInstances;
    uint32_t index = 0;
    if (!context.freeIndices.empty()) {
        index = context.freeIndices.back();
        context.freeIndices.pop_back();
    } else {
        if (context.nextIndex >= effectiveMaxInstances) {
            return EmitterHandle{}; // 上限に達した場合は無効なハンドルを返す
        }
        index = context.nextIndex++;
    }

    if (index >= context.slotGenerations.size()) {
        context.slotGenerations.resize(index + 1, 1);
    }

    // 世代番号（generation）を詰めたハンドルを発行し、解放済みスロットへの古い参照からの誤操作を防止する
    EmitterHandle handle;
    handle.systemId = context.systemId;
    handle.emitterIndex = static_cast<uint16_t>(index);
    handle.generation = context.slotGenerations[index];
    return handle;
}

void VoxelParticleManager::UnregisterEmitter(const EmitterHandle& handle) {
    if (!handle.IsValid()) {
        return;
    }

    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto it = idLookup_.find(handle.systemId);
    if (it != idLookup_.end()) {
        auto* context = it->second;
        if (handle.emitterIndex < context->slotGenerations.size() &&
            context->slotGenerations[handle.emitterIndex] == handle.generation) {
            if (context->system && handle.emitterIndex < context->system->GetMaxInstances()) {
                VoxelEmitter emptyData;
                emptyData.emit = 0;
                emptyData.lifeTime = 0.0f;
                context->system->UpdateEmitterData(handle.emitterIndex, emptyData);
            }
            // 世代番号をインクリメントして古いハンドルを無効化
            context->slotGenerations[handle.emitterIndex]++;
            context->freeIndices.push_back(handle.emitterIndex);
        }
    }
}

void VoxelParticleManager::Clear() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // 実行中のワンショットエミッターをすべて即座に解放
    for (auto& shot : oneShots_) {
        UnregisterEmitter(shot.handle);
    }
    oneShots_.clear();

    // 登録済みの全システムの状態をリセット
    for (auto& pair : systems_) {
        if (pair.second && pair.second->system) {
            uint32_t maxInstances = pair.second->system->GetMaxInstances();
            for (uint32_t i = 0; i < maxInstances; ++i) {
                VoxelEmitter emptyData;
                emptyData.emit = 0;
                emptyData.lifeTime = 0.0f;
                pair.second->system->UpdateEmitterData(i, emptyData);
            }

            // インデックスおよび世代を更新して既存ハンドルをすべて無効化
            for (auto& gen : pair.second->slotGenerations) {
                gen++;
            }
            pair.second->freeIndices.clear();
            pair.second->nextIndex = 0;
        }
    }
}

void VoxelParticleManager::UpdateEmitterData(const EmitterHandle& handle, const VoxelEmitter& data) {
    if (!handle.IsValid()) {
        return;
    }

    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto it = idLookup_.find(handle.systemId);
    if (it != idLookup_.end()) {
        auto* context = it->second;
        if (handle.emitterIndex < context->slotGenerations.size() &&
            context->slotGenerations[handle.emitterIndex] == handle.generation && context->system) {
            context->system->UpdateEmitterData(handle.emitterIndex, data);
        }
    }
}

VoxelEmitter VoxelParticleManager::GetEmitterData(const EmitterHandle& handle) const {
    if (!handle.IsValid()) {
        return VoxelEmitter{};
    }

    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto it = idLookup_.find(handle.systemId);
    if (it != idLookup_.end()) {
        const auto* context = it->second;
        if (handle.emitterIndex < context->slotGenerations.size() &&
            context->slotGenerations[handle.emitterIndex] == handle.generation && context->system) {
            return context->system->GetEmitterData(handle.emitterIndex);
        }
    }
    return VoxelEmitter{};
}

void VoxelParticleManager::Update(float deltaTime) {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (auto& pair : systems_) {
        if (pair.second && pair.second->system) {
            pair.second->system->Update(deltaTime);
        }
    }

    // ワンショット爆発エミッターの寿命管理:
    // emitTimer 経過で新規放出を止め、lifeTimer（パーティクル消滅後）経過でスロットを自動解放する。
    std::erase_if(oneShots_, [this, deltaTime](auto& shot) {
        if (shot.emitTimer > 0.0f) {
            shot.emitTimer -= deltaTime;
            if (shot.emitTimer <= 0.0f) {
                VoxelEmitter data = GetEmitterData(shot.handle);
                data.emit = 0;
                UpdateEmitterData(shot.handle, data);
            }
        }

        shot.lifeTimer -= deltaTime;
        if (shot.lifeTimer <= 0.0f) {
            UnregisterEmitter(shot.handle);
            return true;
        }
        return false;
    });
}

void VoxelParticleManager::Draw() {
    if (!engine_) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (auto& pair : systems_) {
        if (pair.second && pair.second->system) {
            engine_->SetBlend(Irufemi::BlendMode::kBlendModeNormal);
            engine_->SetDepthWrite(PSOManager::DepthWrite::Enable);
            engine_->SetCull(PSOManager::CullMode::Back);
            pair.second->system->Draw();
        }
    }
}

void VoxelParticleManager::ReservePool(const std::string& modelName, const Irufemi::Vector3Int& resolution,
                                       [[maybe_unused]] int32_t preAllocateCount) {
    // ロード画面中に該当モデル×解像度の非同期ボクセル化と GPU リソース生成を先行開始しておく
    // （インゲーム中の初回撃破・破砕時のフレーム落ちを防止する）
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto handle = RegisterEmitter(modelName, resolution);
    UnregisterEmitter(handle);
}

bool VoxelParticleManager::IsAllReady() const {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (const auto& pair : systems_) {
        if (pair.second && pair.second->system && !pair.second->system->IsReady()) {
            return false;
        }
    }
    return true;
}

void VoxelParticleManager::EnsureAllInitialized() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    for (auto& pair : systems_) {
        if (pair.second && pair.second->system) {
            pair.second->system->EnsureInitialized();
        }
    }
}

void VoxelParticleManager::WarmUp() {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    // ※ EnsureAllInitialized() による同期 wait() はメインスレッドをブロックしてロード画面を固まらせるため廃止。
    // ボクセルタスクの完了は IsAllReady() -> Engine::IsAssetLoading() によりローディング画面を描画しながら待機します。

    // 登録済みの全システムの状態をリセット・同期（モデル読み込みは各コンポーネント・プレハブのStart()に委任）
    for (auto& pair : systems_) {
        if (pair.second && pair.second->system) {
            for (auto& gen : pair.second->slotGenerations) {
                gen++;
            }
            pair.second->freeIndices.clear();
            pair.second->nextIndex = 0;
        }
    }
}

void VoxelParticleManager::PlayExplosion(const std::string& modelName, const Irufemi::Vector3& worldPos,
                                         const Irufemi::Vector3& velocity, const Irufemi::Vector3& rotate,
                                         const Irufemi::Vector3& scale, const VoxelEmitter& params,
                                         const Irufemi::Vector3Int& resolution) {
    // ワンショットのボクセル破砕爆発を再生:
    // 空きエミッタースロットを1つ借りて 0.1秒間だけ放出し、パーティクル寿命+0.5秒後に自動返却する。
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto handle = RegisterEmitter(modelName, resolution);
    if (!handle.IsValid()) {
        return; // 制限オーバーで取得できなかった場合は処理しない
    }

    VoxelEmitter explosion = params;
    explosion.emit = 1;
    explosion.emitPosition = worldPos;
    explosion.baseVelocity = velocity;
    explosion.rotate = rotate;
    explosion.scale = scale;
    UpdateEmitterData(handle, explosion);

    OneShotEmitter shot{};
    shot.handle = handle;
    shot.emitTimer = 0.1f;
    shot.lifeTimer = params.lifeTime + 0.5f;
    oneShots_.push_back(shot);
}

} // namespace Irufemi
