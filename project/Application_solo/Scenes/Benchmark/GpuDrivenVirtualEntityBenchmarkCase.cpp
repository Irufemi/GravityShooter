#include "Scenes/Benchmark/GpuDrivenVirtualEntityBenchmarkCase.h"
#include <cstdint>
#include "Framework/Component/Renderer/ModelBatchRendererComponent.h"
#include "Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Scene/BaseScene.h"
#include <algorithm>

GpuDrivenVirtualEntityBenchmarkCase::GpuDrivenVirtualEntityBenchmarkCase(uint32_t objectCount)
    : objectCount_(objectCount) {}

std::string GpuDrivenVirtualEntityBenchmarkCase::GetName() const {
    return "Optimized_GPU_Driven_" + std::to_string(objectCount_);
}

void GpuDrivenVirtualEntityBenchmarkCase::Setup(Irufemi::IrufemiEngine* /*engine*/, Irufemi::BaseScene* scene) {
    Teardown();

    const auto variations = BenchmarkDebrisLayout::LoadVariations();
    const auto layout = BenchmarkDebrisLayout::Generate(objectCount_, variations);

    const size_t varCount = variations.size();
    std::vector<uint32_t> countsPerVar(varCount, 0);
    for (const auto& desc : layout) {
        countsPerVar[desc.variationIndex % varCount] += 1;
    }

    poolObjects_.reserve(varCount);
    virtualManagers_.reserve(varCount);
    rotSpeedsPerVariation_.resize(varCount);

    for (size_t v = 0; v < varCount; ++v) {
        auto obj = std::make_shared<Irufemi::GameObject>("BenchGpuPool_" + variations[v].id);
        obj->SetScene(scene);

        auto batchComp = obj->AddComponent<Irufemi::ModelBatchRendererComponent>();
        batchComp->LoadModel(variations[v].modelPath);
        batchComp->SetUseGPUCulling(true); // GPU側カリング・間接描画を明示選択

        auto vmComp = obj->AddComponent<Irufemi::VirtualEntityManagerComponent>();
        // 遅延生成 ObjectPool（本計測では昇格せず仮想データ描画を測定）
        vmComp->Setup(16, static_cast<int32_t>(countsPerVar[v]) + 64,
                      []() { return std::make_shared<Irufemi::GameObject>("BenchVirtualDummy"); });
        obj->Initialize();

        rotSpeedsPerVariation_[v].reserve(countsPerVar[v]);
        virtualManagers_.push_back(vmComp.get());
        poolObjects_.push_back(std::move(obj));
    }

    for (const auto& desc : layout) {
        const size_t varIdx = desc.variationIndex % varCount;
        virtualManagers_[varIdx]->AddVirtualInstance(desc.position, desc.rotation, desc.scale);
        rotSpeedsPerVariation_[varIdx].push_back(desc.rotSpeed);
    }
}

void GpuDrivenVirtualEntityBenchmarkCase::Update(float deltaTime) {
    const size_t varCount = virtualManagers_.size();
    for (size_t v = 0; v < varCount; ++v) {
        auto* vm = virtualManagers_[v];
        if (!vm) {
            continue;
        }
        auto& dense = vm->EditDenseInstances();
        const auto& speeds = rotSpeedsPerVariation_[v];
        const size_t n = (std::min)(dense.size(), speeds.size());
        for (size_t i = 0; i < n; ++i) {
            dense[i].rotation.x += speeds[i].x * deltaTime;
            dense[i].rotation.y += speeds[i].y * deltaTime;
            dense[i].rotation.z += speeds[i].z * deltaTime;
        }
    }

    for (const auto& obj : poolObjects_) {
        obj->Update();
    }
}

void GpuDrivenVirtualEntityBenchmarkCase::Draw() {
    for (const auto& obj : poolObjects_) {
        obj->Draw();
    }
}

void GpuDrivenVirtualEntityBenchmarkCase::Teardown() {
    for (auto& obj : poolObjects_) {
        if (obj && !obj->IsDestroyed()) {
            obj->Destroy();
        }
    }
    virtualManagers_.clear();
    poolObjects_.clear();
    rotSpeedsPerVariation_.clear();
}
