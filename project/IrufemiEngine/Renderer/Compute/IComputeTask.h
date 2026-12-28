#pragma once

#include <cstdint>

namespace Irufemi {

class RenderGraphBuilder;

/**
 * @enum ComputePhase
 * @brief ComputePass内でのタスク実行フェーズ優先度（昇順で実行され、フェーズ境界でUAVバリアを挿入）
 */
enum class ComputePhase : int32_t {
    Skinning = 0,   ///< GPUスキニング（変形後頂点を生成）
    Default = 50,   ///< 汎用コンピュートタスク（流体シミュレーション等）
    Particle = 100, ///< GPUパーティクル（スキニング済み頂点バッファを参照可能）
};

/**
 * @class IComputeTask
 * @brief エンジン側で一括実行するためのCompute Shaderタスクのインターフェース
 * @details 毎フレームの描画パスの直前に、エンジンが一括でDispatchCompute()を呼び出すための予約インターフェースです。
 */
class IComputeTask {
public:
    /// @brief 仮想デストラクタ
    virtual ~IComputeTask() = default;

    /**
     * @brief GPU上での計算処理（Compute Shaderのディスパッチ等）を実行する
     * @details DrawManagerによって、毎フレームの描画前に1回だけ呼び出される
     */
    virtual void DispatchCompute() = 0;

    /**
     * @brief 描画前（RenderGraph構築時）にリソースの依存状態を宣言する
     */
    virtual void Setup(RenderGraphBuilder& builder) {}

    /**
     * @brief ComputePass内での実行フェーズ優先度を返す
     * @return 実行フェーズ（小さい値から先に実行される）
     */
    virtual ComputePhase GetComputePhase() const {
        return ComputePhase::Default;
    }
};

} // namespace Irufemi
