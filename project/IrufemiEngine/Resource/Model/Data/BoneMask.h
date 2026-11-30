#pragma once
#include <string>
#include <vector>
#include <cstdint>

namespace Irufemi {

struct SkeletonData;

/**
 * @struct BoneMask
 * @brief 特定のボーン階層に対するブレンドウェイトマスク（UE5 Layered blend per bone 準拠）
 * @details
 * スケルトンの全ジョイントに対して0.0（ベースレイヤー100%）〜1.0（アッパーレイヤー100%）のウェイトを保持します。
 */
struct BoneMask {
    std::vector<float> boneWeights; ///< ジョイントインデックスに対応するウェイト配列

    /**
     * @brief デフォルトコンストラクタ（空マスク）
     */
    BoneMask() = default;

    /**
     * @brief ジョイント数を指定して全ボーンのウェイトを一括初期化する
     * @param[in] jointCount スケルトンの総ジョイント数
     * @param[in] initialWeight 初期ウェイト値（デフォルト0.0f）
     */
    explicit BoneMask(size_t jointCount, float initialWeight = 0.0f) : boneWeights(jointCount, initialWeight) {}

    /**
     * @brief マスクが有効（いずれかのボーンが0より大きいウェイトを持つ）かどうかを判定する
     * @return 有効なら true
     */
    [[nodiscard]] bool IsValid() const {
        return !boneWeights.empty();
    }

    /**
     * @brief 特定のジョイントのウェイトを取得する
     * @param[in] jointIndex ジョイントインデックス
     * @return ウェイト値（範囲外の場合は0.0f）
     */
    [[nodiscard]] float GetWeight(size_t jointIndex) const {
        if (jointIndex < boneWeights.size()) {
            return boneWeights[jointIndex];
        }
        return 0.0f;
    }

    /**
     * @brief 特定のジョイントのウェイトを設定する
     * @param[in] jointIndex ジョイントインデックス
     * @param[in] weight 設定するウェイト値
     */
    void SetWeight(size_t jointIndex, float weight) {
        if (jointIndex < boneWeights.size()) {
            boneWeights[jointIndex] = weight;
        }
    }

    /**
     * @brief スケルトン構造から、指定したボーンおよびその全子孫ボーンのウェイトを1.0fにするブランチマスクを生成する
     * @param[in] skeleton 対象のスケルトンデータ
     * @param[in] branchRootBoneName 基点となるボーン名（例: "mixamorig:RightShoulder", "mixamorig:Spine1"）
     * @param[in] weight 適用するウェイト（デフォルト1.0f）
     * @return 生成された BoneMask
     */
    static BoneMask CreateBranchMask(const SkeletonData& skeleton, const std::string& branchRootBoneName,
                                     float weight = 1.0f);
};

} // namespace Irufemi
