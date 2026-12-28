#pragma once
#include "Renderer/System/Core/IRenderable.h"
#include "Renderer/System/Core/BaseModel.h"
#include "Resource/Model/Data/SkeletonData.h"
#include "Resource/Model/Data/SkeletonPose.h"
#include "Resource/Model/Data/SkinCluster.h"
#include "Resource/Model/Data/MeshSamplingFilter.h"
#include "Renderer/Compute/IComputeTask.h"
#include <string>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Irufemi {

class PrimitiveBatch;

/**
 * @class AnimatedMeshObject
 * @brief スキニングアニメーション付きのメッシュ描画に特化した純粋な低レイヤークラス。
 * GameObjectに依存せず、外部から与えられたポーズ（SkeletonPose）を元に描画・コンピュート処理を行います。
 */
class AnimatedMeshObject : public Irufemi::IComputeTask, public BaseModel {
public:
    /// @brief コンストラクタ・デストラクタ
    AnimatedMeshObject();
    ~AnimatedMeshObject() override;

    /**
     * @brief DispatchCompute を実行する。
     */
    void DispatchCompute() override;
    /**
     * @brief RenderGraph構築時にリソース依存状態を宣言する。
     */
    void Setup(RenderGraphBuilder& builder) override;
    /**
     * @brief ComputePass内の実行フェーズ（パーティクルより先にスキニングを実行）
     */
    ComputePhase GetComputePhase() const override {
        return ComputePhase::Skinning;
    }
    /**
     * @brief Initialize を実行する。
     */
    void Initialize(const std::string& filename);

    /// @brief 外部からポーズを渡して更新。nullptrの場合は内部のバインドポーズまたは前回状態を維持。
    void Update(const Irufemi::SkeletonPose* externalPose = nullptr);

    /**
     * @brief SyncBeforeDraw を実行する。
     */
    void SyncBeforeDraw() override;
    /**
     * @brief Draw を実行する。
     */
    void Draw() override;
    /**
     * @brief DrawOutlineMask を実行する。
     */
    void DrawOutlineMask() override;
    /**
     * @brief Debug を実行する。
     */
    void Debug(const char* objName = " ");

    /**
     * @brief SkeletonData を取得する。
     * @return 取得された SkeletonData
     */
    const Irufemi::SkeletonData* GetSkeletonData() const;
    /**
     * @brief InternalSkeletonPose を取得する。
     * @return 取得された InternalSkeletonPose
     */
    Irufemi::SkeletonPose* GetInternalSkeletonPose(); // プログラマの手動制御用

    /**
     * @brief 指定フィルタに対応する部位サンプリングリージョンをキャッシュから取得（未生成時は構築）する
     * @param[in] filter 部位抽出フィルタ条件
     * @return 生成・キャッシュされたリージョン（モデル未ロード時は nullptr）
     */
    std::shared_ptr<MeshSamplingRegion> GetOrCreateSamplingRegion(const MeshSamplingFilter& filter);

    /**
     * @brief GPUパーティクル等のエミッター参照用に、現在フレームの変形後頂点バッファ情報を取得する
     * @param[out] outResource 頂点バッファリソース
     * @param[out] outGpuAddress Root SRV バインド用GPU仮想アドレス
     * @param[out] outTotalVertices 全サブメッシュ連結後の総頂点数
     * @param[out] outIsSkinnedUAV スキニングUAVバッファ（状態遷移が必要）か
     * @return 取得成功なら true
     */
    bool GetEmitterVertexBufferInfo(ID3D12Resource*& outResource, D3D12_GPU_VIRTUAL_ADDRESS& outGpuAddress,
                                    uint32_t& outTotalVertices, bool& outIsSkinnedUAV) const;

    /**
     * @brief 現在の描画ワールド行列を取得する
     */
    const Irufemi::Matrix4x4& GetWorldMatrix() const {
        return transformationMatrix_.world;
    }

    /**
     * @brief 現在適用中のスケルトンポーズを取得する（未設定時は nullptr）
     */
    const Irufemi::SkeletonPose* GetCurrentSkeletonPose() const {
        return currentPose_;
    }

    /**
     * @brief スキンクラスター（逆バインド行列・頂点インフルエンス等）を読み取り専用で取得する
     */
    const Irufemi::SkinCluster& GetSkinCluster() const {
        return skinCluster_;
    }

private:
    /**
     * @brief InitializeResources を実行する。
     */
    void InitializeResources();

private:
    Irufemi::SkeletonData skeletonData_;
    Irufemi::SkeletonPose internalPose_;
    const Irufemi::SkeletonPose* currentPose_ = nullptr; // 描画に使用するポーズ

    Irufemi::SkinCluster skinCluster_;
    std::vector<D3D12_VERTEX_BUFFER_VIEW> drawVbvs_;
    std::vector<D3D12_VERTEX_BUFFER_VIEW> outlineVbvs_;

    Irufemi::Matrix4x4 localMatrix_ = Irufemi::Math::MakeIdentity4x4();
    Irufemi::Matrix4x4 worldMatrix_ = Irufemi::Math::MakeIdentity4x4();

    uint32_t lastSkinnedFrameIndex_ = 0;
    std::string filename_;
    bool isCulled_ = false;
    bool isResourceInitialized_ = false;

    std::unordered_map<uint64_t, std::shared_ptr<MeshSamplingRegion>> samplingRegionCache_;
    DeferredResource fallbackCombinedVertexResource_;
    uint32_t fallbackCombinedVertexCount_ = 0;
};

} // namespace Irufemi
