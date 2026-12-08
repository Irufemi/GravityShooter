#pragma once

#include <vector>
#include "Core/Math/Matrix4x4.h"
#include <wrl.h>
#include <d3d12.h>
#include <span>
#include <array>
#include "Resource/Model/Data/VertexInfluence.h"
#include "Resource/Model/Data/WellForGPU.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/DeferredResource.h"

namespace Irufemi {

/**
 * @struct SkinningInformation
 * @brief コンピュートシェーダーに渡すスキニング情報定数バッファ
 */
struct SkinningInformation {
    uint32_t numVertices = 0;
    uint32_t pad[3] = {};
};
static_assert(sizeof(SkinningInformation) == 16,
              "SkinningInformation size must be 16 bytes for GPU ConstantBuffer alignment.");

/**
 * @class SkinCluster
 * @brief 頂点ごとのボーンウェイトと行列を管理するスキンクラスターデータ
 * @details GPUスキニングのために必要な行列パレットやウェイト情報を保持し、頂点を適切に変形させます。
 */
struct SkinCluster {
    /** @brief 各ボーンの初期姿勢の逆行列（Inverse Bind Pose） */
    std::vector<Irufemi::Matrix4x4> inverseBindPoseMatrices;

    /** @brief 頂点ごとの影響ボーンインデックスとウェイトを保持するGPUリソース */
    DeferredResource influenceResource;

    /** @brief 上記リソースの頂点バッファビュー */
    D3D12_VERTEX_BUFFER_VIEW influenceBufferView;

    /** @brief GPUと同期するためのマップされた頂点影響データのスパン */
    std::span<VertexInfluence> mappedInfluence;

    /** @brief スキニング行列パレット用のバッファリソース（フレームバッファごとの配列） */
    std::array<DeferredResource, kMaxFramesInFlight> paletteResource;

    /** @brief マップされた行列パレットデータのスパン */
    std::array<std::span<WellForGPU>, kMaxFramesInFlight> mappedPalette;

    /** @brief 行列パレットのシェーダーリソースビュー（SRV）のCPU/GPUディスクリプタハンドル */
    std::array<std::pair<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE>, kMaxFramesInFlight>
        paletteSrvHandle;

    DeferredResource inputVertexResource;
    std::pair<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE> inputVertexSrvHandle;

    // コンピュートシェーダー用リソース
    DeferredResource skinningInformationResource;
    SkinningInformation* mappedSkinningInformation = nullptr;

    std::array<DeferredResource, kMaxFramesInFlight> skinnedVertexResource;
    std::array<D3D12_VERTEX_BUFFER_VIEW, kMaxFramesInFlight> skinnedVertexBufferView;
    std::array<std::pair<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE>, kMaxFramesInFlight>
        skinnedVertexSrvHandle;
    std::pair<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE> influenceSrvHandle;
    std::array<std::pair<D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE>, kMaxFramesInFlight>
        skinnedVertexUavHandle;

    /**
     * @brief 保持しているすべてのGPUリソースをリセット（DeferredResource により自動遅延解放）
     */
    void Reset() {
        influenceResource.Reset();
        for (auto& res : paletteResource) {
            res.Reset();
        }
        inputVertexResource.Reset();
        skinningInformationResource.Reset();
        for (auto& res : skinnedVertexResource) {
            res.Reset();
        }
        mappedInfluence = {};
        mappedPalette = {};
        mappedSkinningInformation = nullptr;
    }
};

} // namespace Irufemi