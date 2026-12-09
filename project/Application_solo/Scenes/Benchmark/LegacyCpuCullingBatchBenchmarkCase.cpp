#include "Scenes/Benchmark/LegacyCpuCullingBatchBenchmarkCase.h"
#include "Core/Math/Transform.h"
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"

LegacyCpuCullingBatchBenchmarkCase::LegacyCpuCullingBatchBenchmarkCase(uint32_t objectCount)
    : objectCount_(objectCount) {}

std::string LegacyCpuCullingBatchBenchmarkCase::GetName() const {
    return "Legacy_CPU_Culling_" + std::to_string(objectCount_);
}

void LegacyCpuCullingBatchBenchmarkCase::Setup(Irufemi::IrufemiEngine* /*engine*/, Irufemi::BaseScene* scene) {
    Teardown();

    const auto variations = BenchmarkDebrisLayout::LoadVariations();
    instances_ = BenchmarkDebrisLayout::Generate(objectCount_, variations);

    batchObjects_.reserve(variations.size());
    batchRenderers_.reserve(variations.size());

    for (const auto& var : variations) {
        auto obj = std::make_shared<Irufemi::GameObject>("BenchCpuBatch_" + var.id);
        obj->SetScene(scene);

        auto batchComp = obj->AddComponent<Irufemi::ModelBatchRendererComponent>();
        batchComp->LoadModel(var.modelPath);
        batchComp->SetUseGPUCulling(false); // CPU側カリング・行列生成を明示選択
        batchComp->SetAutoClearEveryFrame(true);
        obj->Initialize();

        batchRenderers_.push_back(batchComp.get());
        batchObjects_.push_back(std::move(obj));
    }
}

void LegacyCpuCullingBatchBenchmarkCase::Update(float deltaTime) {
    if (batchRenderers_.empty()) {
        return;
    }

    const size_t varCount = batchRenderers_.size();
    for (auto& inst : instances_) {
        inst.rotation.x += inst.rotSpeed.x * deltaTime;
        inst.rotation.y += inst.rotSpeed.y * deltaTime;
        inst.rotation.z += inst.rotSpeed.z * deltaTime;

        Irufemi::Transform t{};
        t.translate = inst.position;
        t.rotate = inst.rotation;
        t.scale = inst.scale;

        batchRenderers_[inst.variationIndex % varCount]->AddInstance(t);
    }

    for (const auto& obj : batchObjects_) {
        obj->Update();
    }
}

void LegacyCpuCullingBatchBenchmarkCase::Draw() {
    for (const auto& obj : batchObjects_) {
        obj->Draw();
    }
}

void LegacyCpuCullingBatchBenchmarkCase::Teardown() {
    for (auto& obj : batchObjects_) {
        if (obj && !obj->IsDestroyed()) {
            obj->Destroy();
        }
    }
    batchRenderers_.clear();
    batchObjects_.clear();
    instances_.clear();
}
