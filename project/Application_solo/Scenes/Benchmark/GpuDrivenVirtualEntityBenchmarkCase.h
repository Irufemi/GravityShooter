#pragma once

#include "Core/Profiler/IBenchmarkCase.h"
#include "Scenes/Benchmark/BenchmarkDebrisLayout.h"
#include <memory>
#include <vector>

namespace Irufemi {
class GameObject;
class VirtualEntityManagerComponent;
} // namespace Irufemi

/**
 * @class GpuDrivenVirtualEntityBenchmarkCase
 * @brief 【現行実装：Optimized GPU-Driven】VirtualEntityManagerComponent（Sparse Set）と
 *        ExecuteIndirect GPU駆動カリング（SetUseGPUCulling(true)）を用いる比較ケース
 * @details 旧実装A（OOP）および旧実装B（CPUカリングBatch）と完全に同一の初期配置・回転更新を適用し、
 *          現行アーキテクチャの純粋なスループット・CPU負荷削減効果を計測します。
 */
class GpuDrivenVirtualEntityBenchmarkCase : public Irufemi::IBenchmarkCase {
public:
    /**
     * @brief コンストラクタ
     * @param[in] objectCount 生成・描画するオブジェクト総数
     */
    explicit GpuDrivenVirtualEntityBenchmarkCase(uint32_t objectCount);
    ~GpuDrivenVirtualEntityBenchmarkCase() override = default;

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
        return "Sparse Set VirtualEntity + ExecuteIndirect GPU-Driven Culling";
    }

private:
    uint32_t objectCount_ = 10000;
    std::vector<std::shared_ptr<Irufemi::GameObject>> poolObjects_;
    std::vector<Irufemi::VirtualEntityManagerComponent*> virtualManagers_;
    std::vector<std::vector<Irufemi::Vector3>> rotSpeedsPerVariation_;
};
