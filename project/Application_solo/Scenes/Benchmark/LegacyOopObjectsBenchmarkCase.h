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
    /// @brief デストラクタ
    ~LegacyOopObjectsBenchmarkCase() override = default;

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

    /// @brief ベンチマーク実行前の個別GameObject群を生成・初期化する
    /// @param engine エンジン本体ポインタ
    /// @param scene 対象シーンポインタ
    void Setup(Irufemi::IrufemiEngine* engine, Irufemi::BaseScene* scene) override;
    /// @brief 毎フレームの全オブジェクト回転更新を行う
    /// @param deltaTime デルタタイム（秒）
    void Update(float deltaTime) override;
    /// @brief 描画処理を行う
    void Draw() override;
    /// @brief 計測終了後のクリーンアップを行う
    void Teardown() override;
    /// @brief レポート出力用の補足説明を取得する
    /// @return 補足説明文字列
    std::string GetNotes() const override {
        return "Baseline OOP (Individual GameObject + MeshRendererComponent)";
    }

private:
    uint32_t objectCount_ = 1000;
    std::vector<std::shared_ptr<Irufemi::GameObject>> objects_;
    std::vector<Irufemi::Vector3> rotations_;
    std::vector<Irufemi::Vector3> rotSpeeds_;
};
