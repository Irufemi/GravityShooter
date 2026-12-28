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
    /// @brief デストラクタ
    ~LegacyCpuCullingBatchBenchmarkCase() override = default;

    /// @brief ベンチマークケース名を取得する
    /// @return ケース名文字列
    std::string GetName() const override;
    /// @brief ベンチマークカテゴリ名を取得する
    /// @return カテゴリ名文字列
    std::string GetCategory() const override {
        return "ObjectScaling";
    }
    /// @brief 計測対象のオブジェクト総数を取得する
    /// @return オブジェクト総数
    uint32_t GetObjectCount() const override {
        return objectCount_;
    }

    /// @brief ベンチマーク実行前のバッチレンダラー初期化を行う
    /// @param engine エンジン本体ポインタ
    /// @param scene 対象シーンポインタ
    void Setup(Irufemi::IrufemiEngine* engine, Irufemi::BaseScene* scene) override;
    /// @brief 毎フレームの回転更新とCPU側バッチ登録を行う
    /// @param deltaTime デルタタイム（秒）
    void Update(float deltaTime) override;
    /// @brief 描画処理を行う
    void Draw() override;
    /// @brief 計測終了後のクリーンアップを行う
    void Teardown() override;
    /// @brief レポート出力用の補足説明を取得する
    /// @return 補足説明文字列
    std::string GetNotes() const override {
        return "ModelBatch Instancing with CPU Frustum Culling (GPU Culling OFF)";
    }

private:
    uint32_t objectCount_ = 10000;
    std::vector<std::shared_ptr<Irufemi::GameObject>> batchObjects_;
    std::vector<Irufemi::ModelBatchRendererComponent*> batchRenderers_;
    std::vector<BenchmarkDebrisInstanceDesc> instances_;
};
