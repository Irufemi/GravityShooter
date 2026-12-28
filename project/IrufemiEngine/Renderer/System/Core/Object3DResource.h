#pragma once
#include "Renderer/System/Core/BaseResource.h"
#include <vector>
#include "RHI/DirectX12/DirectXCommon.h"
#include <wrl.h>
#include <d3d12.h>
#include "Renderer/Data/VertexData.h"
#include "Renderer/Data/Material.h"
#include "Renderer/Data/TransformationMatrix.h"
#include "RHI/DirectX12/DynamicConstantBuffer.h"
#include "Core/System/ResourceHandle.h"
#include "Core/Math/Transform.h"

namespace Irufemi {

class Camera;
class TextureManager;

/**
 * @class Object3DResource
 * @brief 3Dオブジェクト（モデル・3Dプリミティブ等）のGPUバッファ・マテリアルリソースを管理するクラス
 */
class Object3DResource : public BaseResource {
public:
    /// @brief 仮想デストラクタ
    virtual ~Object3DResource();

    /**
     * @brief CreateResource を実行する。
     */
    void CreateResource() override;
    /**
     * @brief Map を実行する。
     */
    void Map() override;
    /**
     * @brief Unmap を実行する。
     */
    void Unmap() override;

    /**
     * @brief UpdateTransform を実行する。
     */
    void UpdateTransform(const Camera& camera);

    /**
     * @brief CustomPSO を設定する（生ポインタ指定・下位互換用、メインスレッド専用）。
     * @param[in] pso 設定する CustomPSO の値
     */
    void SetCustomPSO(ID3D12PipelineState* pso) {
        customPSOName_.clear();
        cachedPSORevision_ = 0;
        customPSO_ = pso;
    }
    /**
     * @brief CustomPSO を設定する（名前指定・推奨、メインスレッド専用）。
     * @param[in] psoName 設定する PSO 名（空文字の場合は解除）
     * @param[in] blend ブレンドモード
     * @param[in] depth 深度書き込み設定
     * @param[in] cull カリングモード
     */
    void SetCustomPSO(const std::string& psoName, Irufemi::BlendMode blend = Irufemi::BlendMode::kBlendModeNormal,
                      PSOManager::DepthWrite depth = PSOManager::DepthWrite::Enable,
                      PSOManager::CullMode cull = PSOManager::CullMode::Back) {
        customPSOName_ = psoName;
        customBlend_ = blend;
        customDepth_ = depth;
        customCull_ = cull;

        // 設定時に即座に解決してキャッシュ（空文字時は明示クリア）
        ResolveCustomPSO();
    }
    /**
     * @brief 設定されている CustomPSO を解除し、通常のパイプラインに戻す（メインスレッド専用）。
     */
    void ClearCustomPSO() {
        customPSOName_.clear();
        cachedPSORevision_ = 0;
        customPSO_ = nullptr;
    }
    /**
     * @brief CustomPSO を解決・キャッシュする（設定時・リソース生成時・世代更新時に呼出、メインスレッド専用）。
     */
    void ResolveCustomPSO() const {
        if (customPSOName_.empty()) {
            cachedPSORevision_ = 0;
            customPSO_ = nullptr;
            return;
        }
        if (auto* dxCommon = GetDxCommon()) {
            if (auto* pm = dxCommon->GetPSOManager()) {
                const uint64_t rev = pm->GetCacheRevision();
                customPSO_ = pm->GetPSO(customPSOName_, customBlend_, customDepth_, customCull_);
                cachedPSORevision_ = rev;
            }
        }
    }
    /**
     * @brief CustomPSO を取得する（事前解決済みキャッシュを O(1)
     * で返却。ホットリロード時は自動再解決、メインスレッド専用）。
     * @return 取得された CustomPSO
     */
    ID3D12PipelineState* GetCustomPSO() const {
        if (!customPSOName_.empty()) {
            if (auto* dxCommon = GetDxCommon()) {
                if (auto* pm = dxCommon->GetPSOManager()) {
                    const uint64_t rev = pm->GetCacheRevision();
                    if (cachedPSORevision_ != rev) {
                        ResolveCustomPSO();
                    }
                }
            }
        }
        return customPSO_;
    }

    /**
     * @brief CustomCBVAddress を設定する。
     * @param[in] addr 設定する CustomCBVAddress の値
     */
    void SetCustomCBVAddress(D3D12_GPU_VIRTUAL_ADDRESS addr) {
        customCBVAddress_ = addr;
    }
    /**
     * @brief CustomCBVAddress を取得する。
     * @return 取得された CustomCBVAddress
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetCustomCBVAddress() const {
        return customCBVAddress_;
    }

public:
    // --- バッファビュー & 描画情報アクセサ ---
    /// @brief 頂点バッファビューを取得・設定する
    const D3D12_VERTEX_BUFFER_VIEW& GetVertexBufferView() const {
        return vertexBufferView_;
    }
    void SetVertexBufferView(const D3D12_VERTEX_BUFFER_VIEW& vbv) {
        vertexBufferView_ = vbv;
    }

    /// @brief インデックスバッファビューを取得・設定する
    const D3D12_INDEX_BUFFER_VIEW& GetIndexBufferView() const {
        return indexBufferView_;
    }
    void SetIndexBufferView(const D3D12_INDEX_BUFFER_VIEW& ibv) {
        indexBufferView_ = ibv;
    }

    /// @brief インデックス数を取得・設定する
    uint32_t GetIndexCount() const {
        return indexCount_;
    }
    void SetIndexCount(uint32_t count) {
        indexCount_ = count;
    }

    /// @brief 頂点バッファリソースを取得・設定する
    Microsoft::WRL::ComPtr<ID3D12Resource> GetVertexResource() const {
        return vertexResource_;
    }
    void SetVertexResource(Microsoft::WRL::ComPtr<ID3D12Resource> res) {
        if (vertexResource_ && vertexResource_ != res) {
            if (auto* dx = GetDxCommon()) {
                dx->ReleaseAfterFence(vertexResource_);
            }
        }
        vertexResource_ = res;
    }

    /// @brief インデックスバッファリソースを取得・設定する
    Microsoft::WRL::ComPtr<ID3D12Resource> GetIndexResource() const {
        return indexResource_;
    }
    void SetIndexResource(Microsoft::WRL::ComPtr<ID3D12Resource> res) {
        if (indexResource_ && indexResource_ != res) {
            if (auto* dx = GetDxCommon()) {
                dx->ReleaseAfterFence(indexResource_);
            }
        }
        indexResource_ = res;
    }

    // --- トランスフォームアクセサ ---
    /// @brief トランスフォームの取得・編集・設定を行う
    const Irufemi::Transform& GetTransform() const {
        return transform_;
    }
    Irufemi::Transform& EditTransform() {
        return transform_;
    }
    void SetTransform(const Irufemi::Transform& transform) {
        transform_ = transform;
    }

    /// @brief UVトランスフォームの取得・編集・設定を行う
    const Irufemi::Transform& GetUVTransform() const {
        return uvTransform_;
    }
    Irufemi::Transform& EditUVTransform() {
        return uvTransform_;
    }
    void SetUVTransform(const Irufemi::Transform& uvTransform) {
        uvTransform_ = uvTransform;
    }

    /// @brief 変換行列構造体の取得・編集を行う
    const Irufemi::TransformationMatrix& GetTransformationMatrix() const {
        return transformationMatrix_;
    }
    Irufemi::TransformationMatrix& EditTransformationMatrix() {
        return transformationMatrix_;
    }

    // --- マテリアルアクセサ ---
    /// @brief CPU側マテリアルデータへのポインタを取得する
    Irufemi::Material* GetMaterialData() {
        return &cpuMaterialData_;
    }
    const Irufemi::Material* GetMaterialData() const {
        return &cpuMaterialData_;
    }

    // --- テクスチャアクセサ ---
    /// @brief テクスチャハンドルを取得・設定する
    Irufemi::ResourceHandle GetTextureHandle() const {
        return textureHandle_;
    }
    void SetTextureHandle(Irufemi::ResourceHandle handle) {
        textureHandle_ = handle;
    }

    /// @brief 参照する TextureManager を設定・取得する
    void SetTextureManager(Irufemi::TextureManager* tm) {
        textureManager_ = tm;
    }
    Irufemi::TextureManager* GetTextureManager() const {
        return textureManager_;
    }

    /**
     * @brief 環境マップ（CubeMap）のテクスチャハンドルを設定・取得する
     */
    void SetEnvironmentMapHandle(Irufemi::ResourceHandle handle) {
        envMapHandle_ = handle;
        MarkAsDirty();
    }
    Irufemi::ResourceHandle GetEnvironmentMapHandle() const {
        return envMapHandle_;
    }

    // --- 頂点・インデックス配列アクセサ ---
    /// @brief CPU側頂点配列・マップ済み頂点バッファへのアクセサ
    std::vector<Irufemi::VertexData>& EditVertexDataList() {
        return vertexDataList_;
    }
    const std::vector<Irufemi::VertexData>& GetVertexDataList() const {
        return vertexDataList_;
    }
    Irufemi::VertexData* GetVertexData() {
        return vertexData_;
    }

    /// @brief CPU側インデックス配列・マップ済みインデックスバッファへのアクセサ
    std::vector<uint32_t>& EditIndexDataList() {
        return indexDataList_;
    }
    const std::vector<uint32_t>& GetIndexDataList() const {
        return indexDataList_;
    }
    uint32_t* GetIndexData() {
        return indexData_;
    }

    // --- getters ---
    /**
     * @brief MaterialVAddress を取得する。
     * @return 取得された MaterialVAddress
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetMaterialVAddress() const;
    /**
     * @brief TransformVAddress を取得する。
     * @return 取得された TransformVAddress
     */
    D3D12_GPU_VIRTUAL_ADDRESS GetTransformVAddress() const;

    /**
     * @brief SyncBeforeDraw を実行する。
     */
    void SyncBeforeDraw();

    // --- 外部リソースの借用 (StaticModelObject/AnimationModel等で共有するため) ---
    /**
     * @brief ExternalTransformCbIndex を設定する（非所有・読み取り専用借用）。
     * @note 参照先の変数は必ず本 Object3DResource の破棄より長寿命であること。
     * @param[in] externalCbIndex 設定する ExternalTransformCbIndex へのポインタ
     */
    void SetExternalTransformCbIndex(const uint32_t* externalCbIndex) {
        externalTransformCbIndex_ = externalCbIndex;
    }

protected:
    // --- 頂点バッファ ---
    std::vector<Irufemi::VertexData> vertexDataList_{};
    Irufemi::VertexData* vertexData_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_ = nullptr;
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};

    // --- インデックスバッファ ---
    std::vector<uint32_t> indexDataList_{};
    uint32_t* indexData_ = nullptr;
    Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_ = nullptr;
    D3D12_INDEX_BUFFER_VIEW indexBufferView_{};
    uint32_t indexCount_ = 0;

    // --- マテリアル ---
    Irufemi::Transform uvTransform_{{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    Irufemi::Material cpuMaterialData_{};
    uint32_t materialCbIndex_ = static_cast<uint32_t>(-1);

    // --- トランスフォーム ---
    Irufemi::Transform transform_{{1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    Irufemi::TransformationMatrix transformationMatrix_{};
    uint32_t transformCbIndex_ = static_cast<uint32_t>(-1);
    const uint32_t* externalTransformCbIndex_ = nullptr;

    // --- テクスチャ ---
    Irufemi::ResourceHandle textureHandle_;
    Irufemi::ResourceHandle envMapHandle_;
    Irufemi::TextureManager* textureManager_ = nullptr;

    // --- カスタム描画設定（メインスレッド専用） ---
    mutable ID3D12PipelineState* customPSO_ = nullptr;
    mutable uint64_t cachedPSORevision_ = 0;
    std::string customPSOName_ = "";
    Irufemi::BlendMode customBlend_ = Irufemi::BlendMode::kBlendModeNormal;
    PSOManager::DepthWrite customDepth_ = PSOManager::DepthWrite::Enable;
    PSOManager::CullMode customCull_ = PSOManager::CullMode::Back;
    D3D12_GPU_VIRTUAL_ADDRESS customCBVAddress_ = 0;
};

} // namespace Irufemi
