#include "Framework/Component/Effect/ParticleEmitterComponent.h"
#include <cstdint>
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Framework/Component/Renderer/SkinnedMeshRendererComponent.h"

namespace Irufemi {

namespace {
// 自身から親階層へ遡って最初に見つかった SkinnedMeshRendererComponent を返す
SkinnedMeshRendererComponent* FindSkinnedMeshInSelfOrAncestors(GameObject* obj) {
    GameObject* cur = obj;
    while (cur) {
        if (auto* skinned = cur->GetComponent<SkinnedMeshRendererComponent>()) {
            return skinned;
        }
        auto parent = cur->GetParent();
        cur = parent.get();
    }
    return nullptr;
}
} // namespace

ParticleEmitterComponent::ParticleEmitterComponent() {
    particleObj_ = std::make_unique<ParticleObject>();
}

ParticleEmitterComponent::~ParticleEmitterComponent() {}

void ParticleEmitterComponent::OnRegisterProperties() {
    if (particleObj_) {
        particleObj_->RegisterProperties(this);
    }
}

void ParticleEmitterComponent::Initialize() {
    OnAwake();
    OnSpawned();
}

void ParticleEmitterComponent::OnAwake() {
    if (particleObj_) {
        particleObj_->Initialize();
    }
}

void ParticleEmitterComponent::SyncEmitterTransformAndMesh(bool clearWhenUnbound) {
    if (!particleObj_) {
        return;
    }
    // Transform のワールド位置と行列をパーティクルエミッターへ同期
    if (auto* transform = GetTransform()) {
        particleObj_->SetPosition(transform->GetWorldPosition());
        particleObj_->SetWorldMatrix(transform->GetWorldMatrix());
    }

    // Mesh / SkinnedMesh エミッターの場合、明示ターゲット優先・未指定なら自身または親階層の SkinnedMesh をバインド
    if (particleObj_->GetEmitType() == 6 && particleObj_->GetMeshBindingMode() == MeshBindingMode::AutoParentOrSelf) {
        SkinnedMeshRendererComponent* target =
            overrideTargetSkinnedMesh_ ? overrideTargetSkinnedMesh_ : FindSkinnedMeshInSelfOrAncestors(gameObject_);
        particleObj_->SetBoundSkinnedMesh(target);
    } else if (clearWhenUnbound) {
        particleObj_->SetBoundSkinnedMesh(nullptr);
    }
}

void ParticleEmitterComponent::OnSpawned() {
    SyncEmitterTransformAndMesh(false);
}

void ParticleEmitterComponent::SyncRenderState() {
    if (!particleObj_) {
        return;
    }
    Update();
}

void ParticleEmitterComponent::Update() {
    if (!particleObj_) {
        return;
    }
    SyncEmitterTransformAndMesh(true);
    particleObj_->Update();
}

void ParticleEmitterComponent::Draw() {}

void ParticleEmitterComponent::OnDisable() {
    // 参照切れを防ぐためスキニング参照を解除してから放出を停止
    if (particleObj_) {
        particleObj_->SetBoundSkinnedMesh(nullptr);
    }
    Stop();
}

void ParticleEmitterComponent::OnDestroy() {
    overrideTargetSkinnedMesh_ = nullptr;
    if (particleObj_) {
        particleObj_->SetBoundSkinnedMesh(nullptr);
    }
    Stop();
    particleObj_.reset(); // 即座に ParticleObject を解体し、GPUから UnregisterEmitter させる
}

void ParticleEmitterComponent::Play() {
    if (!particleObj_) {
        return;
    }
    particleObj_->Play();
}

void ParticleEmitterComponent::Restart(bool withChildren) {
    if (particleObj_) {
        // GPU側に放出リクエストを送る前に、最新のワールド座標およびスキニング参照を即座に反映する
        SyncEmitterTransformAndMesh(false);
        particleObj_->Restart();
    }

    // 子階層への伝播が指定されている場合、配下のエミッターも一括リスタート
    if (withChildren && gameObject_) {
        auto emitters = gameObject_->GetComponentsInChildren<ParticleEmitterComponent>();
        for (auto childEmitter : emitters) {
            if (childEmitter != this) {
                childEmitter->Restart(false);
            }
        }
    }
}

void ParticleEmitterComponent::Stop() {
    if (particleObj_) {
        particleObj_->Stop();
        // GameObjectが非アクティブ化されてもGPU側が放出を継続しないよう、即座にGPUバッファへ反映する
        particleObj_->Update();
    }
}

void ParticleEmitterComponent::EmitBurst(int32_t count) {
    if (!particleObj_) {
        return;
    }
    particleObj_->EmitBurst(count);
}

nlohmann::json ParticleEmitterComponent::Serialize() {
    nlohmann::json j = Component::Serialize();
    // 内部の ParticleObject 設定をネストした JSON オブジェクトとして保存
    if (particleObj_) {
        nlohmann::json particleJson;
        particleObj_->Serialize(particleJson);
        j["ParticleData"] = particleJson;
    }
    return j;
}

void ParticleEmitterComponent::Deserialize(const nlohmann::json& j) {
    Component::Deserialize(j);
    if (j.contains("ParticleData") && particleObj_) {
        particleObj_->Deserialize(j["ParticleData"]);
    }
}

std::shared_ptr<Component> ParticleEmitterComponent::Clone() {
    auto clone = std::make_shared<ParticleEmitterComponent>();
    clone->CopyPropertiesFrom(this);
    if (this->particleObj_) {
        clone->particleObj_->CopyFrom(*this->particleObj_);
    }
    return clone;
}

} // namespace Irufemi
