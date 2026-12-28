#pragma once

#include <Windows.h>
#include <d3d12.h>
#include <wrl.h>
#include <cstdint>
#include <string>
#include "Renderer/Data/Material.h"
#include "Renderer/Data/VertexData.h"
#include "Renderer/System/Core/MultiBufferSyncState.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Vector4.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include "Core/System/ResourceHandle.h"

#include "Renderer/System/Core/IRenderable.h"

namespace Irufemi {

class IrufemiEngine;
class Camera;

/**
 * @class Skybox
 * @brief スカイボックスの描画を管理するクラス
 */
class Skybox : public IRenderable, public MultiBufferSyncState {
public: // メンバ関数
    // コンストラクタ
    Skybox();
    // デストラクタ
    ~Skybox();
    // 初期化
    /**
     * @brief スカイボックスの初期化（キューブメッシュ生成およびテクスチャ読み込み）
     * @param[in] textureName キューブマップテクスチャのパス（デフォルトは Rostock Laage Airport）
     */
    void Initialize(const std::string& textureName = "resources/rostock_laage_airport_4k.dds");

    /**
     * @brief スカイボックスの更新処理（アクティブカメラ追従および行列計算）
     */
    void Update();

    /**
     * @brief 描画前フレーム同期（定数バッファへのデータ転送およびDrawManagerへのパケット登録）
     */
    void SyncBeforeDraw() override;

    /**
     * @brief スカイボックスの直接描画処理
     */
    void Draw() override;

    /**
     * @brief デバッグ用 ImGui ウィンドウを描画する
     */
    void Debug();

public: // メンバ関数(セッター/ゲッター)
    /**
     * @brief 静的エンジン参照を設定する
     * @param[in] engine エンジンのポインタ
     */
    static void SetEngine(IrufemiEngine* engine) {
        engine_ = engine;
    }

    /**
     * @brief 頂点バッファビューを取得する
     * @return 頂点バッファビューの参照
     */
    const D3D12_VERTEX_BUFFER_VIEW& GetVertexBufferView() const {
        return vertexBufferView_;
    }

    /**
     * @brief インデックスバッファビューを取得する
     * @return インデックスバッファビューの参照
     */
    const D3D12_INDEX_BUFFER_VIEW& GetIndexBufferView() const {
        return indexBufferView_;
    }

    /**
     * @brief キューブマップテクスチャのハンドルを取得する
     * @return テクスチャリソースハンドル
     */
    Irufemi::ResourceHandle GetTextureHandle() const {
        return textureHandle_;
    }

    /**
     * @brief インデックス数を取得する
     * @return インデックスデータの総要素数
     */
    UINT GetIndexSize() const {
        return indexCount_;
    }

private: // メンバ関数(内部ヘルパ)
    /**
     * @brief 定数バッファリソースを生成する
     */
    void CreateResource();

    /**
     * @brief 定数バッファの初期値を書き込む
     */
    void MapResource();

private: // メンバ変数(resource)
    /// PrimitiveManager の共有 GPU バッファビュー（頂点・インデックス）
    D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
    D3D12_INDEX_BUFFER_VIEW indexBufferView_{};
    UINT indexCount_ = 0;

    /// Irufemi::Transform
    // transform(scale,rotate,translate)
    Irufemi::Transform transform_ = {
        {500.0f, 500.0f, 500.0f}, // scale
        {0.0f, 0.0f, 0.0f},       // rotate
        {0.0f, 0.0f, 0.0f}        // translate
    };
    /**
     * @struct SkyboxTransformationMatrix
     * @brief スカイボックス描画用のWVP行列およびワールド行列定数バッファ構造体
     */
    struct SkyboxTransformationMatrix {
        Irufemi::Matrix4x4 WVP;
        Irufemi::Matrix4x4 World;
        Irufemi::Matrix4x4 WorldInverseTranspose;
    };
    static_assert(sizeof(SkyboxTransformationMatrix) % 16 == 0,
                  "SkyboxTransformationMatrix must be 16-byte aligned for HLSL CBV.");
    SkyboxTransformationMatrix transformationMatrix_{};
    Irufemi::ConstantBuffer<SkyboxTransformationMatrix> transformationBuffer_;

    // Material
    struct SkyboxMaterial {
        Irufemi::Vector4 color = {1.0f, 1.0f, 1.0f, 1.0f};
        float intensity = 1.0f;
        uint32_t textureIndex = 0; // [Bindless]
        uint32_t padding[2] = {0, 0};
    };
    static_assert(sizeof(SkyboxMaterial) % 16 == 0, "SkyboxMaterial must be 16-byte aligned for HLSL CBV.");
    SkyboxMaterial materialData_{};
    Irufemi::ConstantBuffer<SkyboxMaterial> materialBuffer_;

    // texture
    Irufemi::ResourceHandle textureHandle_;
    int32_t selectedTextureIndex_ = 0;

    // engine(ポインタ参照)
    static IrufemiEngine* engine_;

    // 行列更新の最適化用
    Irufemi::Matrix4x4 lastViewMatrix_ = {};
    Irufemi::Matrix4x4 lastProjectionMatrix_ = {};
};

} // namespace Irufemi
