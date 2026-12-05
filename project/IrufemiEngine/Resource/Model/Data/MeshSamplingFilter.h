#pragma once

#include "Core/Math/Vector3.h"
#include <cstdint>
#include <d3d12.h>
#include <memory>
#include <string>
#include <vector>
#include <wrl.h>

namespace Irufemi {

class DirectXCommon;
struct ObjModel;
struct SkeletonData;

/**
 * @enum MeshBindingMode
 * @brief Mesh / SkinnedMesh エミッターの対象メッシュ解決方式
 */
enum class MeshBindingMode : int {
    AutoParentOrSelf = 0, ///< バインド対象（明示指定、または自身・親階層の SkinnedMeshRendererComponent）に追従
    ModelAssetOnly = 1,   ///< 指定モデルアセット（静的メッシュ）から放出
};

/**
 * @enum MeshNormalVelocityMode
 * @brief Mesh / SkinnedMesh エミッターの初速方向決定モード
 */
enum class MeshNormalVelocityMode : uint32_t {
    SurfaceNormal = 0, ///< メッシュ法線方向へ velocity で放出（既定・後方互換）
    Hybrid = 1,        ///< emitter.direction とメッシュ法線 * spread を合成
    DirectionOnly = 2, ///< emitter.direction とランダム広がりを使用（反重力上昇トレイル等）
};

/**
 * @struct MeshSamplingFilter
 * @brief メッシュ／スケルトンから特定部位（手のひら・後ろ半身等）を抽出するための汎用フィルタ条件
 */
struct MeshSamplingFilter {
    std::vector<std::string> boneNames;            ///< 対象ボーン名リスト（空なら全ボーン対象）
    bool includeChildBones = true;                 ///< 指定ボーン配下（指先など）を自動的に対象へ含めるか
    float minBoneWeight = 0.25f;                   ///< 対象ボーン群の合計ウェイトしきい値

    bool useNormalFilter = false;                  ///< バインドポーズ法線による面方向フィルタを使用するか
    Vector3 normalDirection = {0.0f, 0.0f, -1.0f}; ///< 基準方向ベクトル（正規化して評価）
    float minNormalDot = 0.2f;                     ///< 内積しきい値（dot(normal, dir) >= minNormalDot）

    bool useBoundsFilter = false;                  ///< バインドポーズ空間AABBによる範囲切り出しを使用するか
    Vector3 boundsMin = {-10.0f, -10.0f, -10.0f};  ///< ローカル範囲最小座標
    Vector3 boundsMax = {10.0f, 10.0f, 10.0f};     ///< ローカル範囲最大座標

    /**
     * @brief フィルタ条件が何も指定されていない（全頂点対象）か判定する
     */
    bool IsEmpty() const {
        return boneNames.empty() && !useNormalFilter && !useBoundsFilter;
    }

    /**
     * @brief キャッシュ検索用の64bitハッシュ値を計算する
     */
    uint64_t ComputeHash() const;

    bool operator==(const MeshSamplingFilter& other) const;
    bool operator!=(const MeshSamplingFilter& other) const {
        return !(*this == other);
    }
};

/**
 * @struct MeshSamplingRegion
 * @brief 事前抽出された部位サンプリング用頂点インデックスバッファ（O(1) GPU参照用）
 */
struct MeshSamplingRegion {
    Microsoft::WRL::ComPtr<ID3D12Resource> indexBuffer; ///< StructuredBuffer<uint> 用GPUバッファ
    D3D12_GPU_VIRTUAL_ADDRESS gpuVirtualAddress = 0;    ///< Root SRV (t4) バインド用アドレス
    uint32_t sampleCount = 0;                           ///< 条件に一致した頂点数
    uint32_t totalVertexCount = 0;                      ///< モデルの全頂点数
    bool isFiltered = false;                            ///< フィルタ適用済みか（falseなら全頂点直接参照可）

    bool HasValidIndices() const {
        return indexBuffer != nullptr && gpuVirtualAddress != 0 && sampleCount > 0;
    }
};

/**
 * @brief ObjModel と SkeletonData からフィルタ条件に一致する連結頂点インデックス配列を構築する
 * @param[in] model 対象CPUモデルデータ
 * @param[in] skeleton 対応スケルトンデータ（静的モデル等でボーンが無い場合は nullptr 可）
 * @param[in] filter 部位抽出フィルタ条件
 * @param[out] outTotalVertices 全サブメッシュ連結後の総頂点数出力先（省略可）
 * @return 条件に一致した頂点インデックス配列（全サブメッシュ連結空間）
 */
std::vector<uint32_t> BuildMeshSamplingIndices(const ObjModel& model, const SkeletonData* skeleton,
                                               const MeshSamplingFilter& filter,
                                               uint32_t* outTotalVertices = nullptr);

/**
 * @brief フィルタ条件からGPU用 MeshSamplingRegion を生成する
 */
std::shared_ptr<MeshSamplingRegion> CreateMeshSamplingRegion(DirectXCommon* dxCommon, const ObjModel& model,
                                                             const SkeletonData* skeleton,
                                                             const MeshSamplingFilter& filter);

/**
 * @brief 全サブメッシュのバインドポーズ頂点を1つに連結したGPUバッファを生成する（プレビュー・静的モデル用）
 */
Microsoft::WRL::ComPtr<ID3D12Resource> CreateCombinedBindPoseVertexBuffer(DirectXCommon* dxCommon,
                                                                          const ObjModel& model,
                                                                          uint32_t& outTotalVertices);

} // namespace Irufemi
