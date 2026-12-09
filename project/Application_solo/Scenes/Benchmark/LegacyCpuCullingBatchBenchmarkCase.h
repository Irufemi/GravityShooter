#pragma once

#include "Core/Profiler/IBenchmarkCase.h"
#include "Scenes/Benchmark/BenchmarkDebrisLayout.h"
#include <memory>
#include <vector>

namespace Irufemi {
class GameObject;
class ModelBatchRendererComponent;
} // namespace Irufemi

/**
 * @class LegacyCpuCullingBatchBenchmarkCase
 * @brief 【旧実装B：CPUカリングBatch】インスタンシング（ModelBatch）を用いつつ、
 *        GPUカリングを無効（SetUseGPUCulling(false)）にしてCPU側カリング・行列生成の負荷を計測する比較ケース
 * @details OOP個別描画とGPU駆動カリングの中間段階を測ることで、ExecuteIndirect単体の純粋な効果を切り分けます。
 */
class LegacyCpuCullingBatchBenchmarkCase : public Irufemi::IBenchmarkCase {
public:
    /**
     * @brief コンストラクタ
     * @param[in] objectCount 生成・描画するオブジェクト総数
     */
    explicit LegacyCpuCullingBatchBenchmarkCase(uint32_t objectCount);
    ~LegacyCpuCullingBatchBenchmarkCase() override = default;

    std::string GetName() const override;
    std::string GetCategory() const override {
        return "ObjectScaling";
    }
    uint32_t GetObjectCount() const override {
        return objectCount_;
    }

    void Setup(Irufemi::IrufemiEngine* engine, Irufemi::BaseScene* scene) override;
    void Update(float deltaTime) override;
    void Draw() override;
    void Teardown() override;
    std::string GetNotes() const override {
        return "ModelBatch Instancing with CPU Frustum Culling (GPU Culling OFF)";
    }

private:
    uint32_t objectCount_ = 10000;
    std::vector<std::shared_ptr<Irufemi::GameObject>> batchObjects_;
    std::vector<Irufemi::ModelBatchRendererComponent*> batchRenderers_;
    std::vector<BenchmarkDebrisInstanceDesc> instances_;
};
