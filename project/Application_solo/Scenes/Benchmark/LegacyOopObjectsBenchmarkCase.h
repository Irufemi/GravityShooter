#pragma once

#include "Core/Profiler/IBenchmarkCase.h"
#include "Scenes/Benchmark/BenchmarkDebrisLayout.h"
#include <memory>
#include <vector>

namespace Irufemi {
class GameObject;
}

/**
 * @class LegacyOopObjectsBenchmarkCase
 * @brief 【旧実装A：Baseline OOP】全オブジェクトを個別の GameObject + MeshRendererComponent
 * として常時実体化・個別描画する比較ケース
 * @details Sparse Set・バッチ描画・GPUカリングを一切使わない素朴なOOP設計の負荷を計測します。
 *          本番の GameScene / DebrisManagerComponent からは完全に隔離されています。
 */
class LegacyOopObjectsBenchmarkCase : public Irufemi::IBenchmarkCase {
public:
    /**
     * @brief コンストラクタ
     * @param[in] objectCount 生成・描画するオブジェクト総数
     */
    explicit LegacyOopObjectsBenchmarkCase(uint32_t objectCount);
    ~LegacyOopObjectsBenchmarkCase() override = default;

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
        return "Baseline OOP (Individual GameObject + MeshRendererComponent)";
    }

private:
    uint32_t objectCount_ = 1000;
    std::vector<std::shared_ptr<Irufemi::GameObject>> objects_;
    std::vector<Irufemi::Vector3> rotations_;
    std::vector<Irufemi::Vector3> rotSpeeds_;
};
