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
    /// @brief デストラクタ
    ~GpuDrivenVirtualEntityBenchmarkCase() override = default;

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

    /// @brief ベンチマーク実行前のシーン・仮想エンティティ初期化を行う
    /// @param engine エンジン本体ポインタ
    /// @param scene 対象シーンポインタ
    void Setup(Irufemi::IrufemiEngine* engine, Irufemi::BaseScene* scene) override;
    /// @brief 毎フレームの回転更新を行う
    /// @param deltaTime デルタタイム（秒）
    void Update(float deltaTime) override;
    /// @brief 描画処理を行う
    void Draw() override;
    /// @brief 計測終了後のクリーンアップを行う
    void Teardown() override;
    /// @brief レポート出力用の補足説明を取得する
    /// @return 補足説明文字列
    std::string GetNotes() const override {
        return "Sparse Set VirtualEntity + ExecuteIndirect GPU-Driven Culling";
    }

private:
    uint32_t objectCount_ = 10000;
    std::vector<std::shared_ptr<Irufemi::GameObject>> poolObjects_;
    std::vector<Irufemi::VirtualEntityManagerComponent*> virtualManagers_;
    std::vector<std::vector<Irufemi::Vector3>> rotSpeedsPerVariation_;
};
