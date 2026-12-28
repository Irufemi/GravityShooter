#pragma once
#include <cstdint>

#include "Renderer/System/Core/IRenderable.h"
#include <memory>
#include <string>
#include <vector>
#include <functional>

#include "Core/Type/Primitive2DType.h"
#include "Renderer/System/Core/Object2DResource.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Renderer/Data/UILayer.h"

namespace Irufemi {

class IrufemiEngine;
class DebugUI;
class TextureManager;
class DrawManager;

/**
 * @class Primitive2DObject
 * @brief 汎用的な2Dプリミティブ（四角形、円、線など）を管理・描画するクラス
 * @details SizeとScaleを分離し、Pivot（原点）をベースにメッシュを再構築する設計。
 */
class Primitive2DObject : public IRenderable {
public:
    /// @brief コンストラクタ・デストラクタ
    Primitive2DObject() = default;
    ~Primitive2DObject() = default;

    /**
     * @brief 初期化処理
     * @param[in] type 初期形状タイプ
     * @param[in] textureName 使用するテクスチャのパス（デフォルトは白テクスチャ推奨）
     */
    void Initialize(Primitive2DType type = Primitive2DType::Rect,
                    const std::string& textureName = "resources/whiteTexture.png");

    /**
     * @brief 更新処理
     */
    void Update();

    /**
     * @brief 描画コマンド発行前の同期処理
     */
    void SyncBeforeDraw() override;

    /**
     * @brief 描画処理
     */
    void Draw() override;

    /**
     * @brief デバッグ・編集用UIを表示する
     * @param[in] label UIウィンドウおよび識別用のラベル
     */
    void Debug(const char* label = "Primitive 2D Object");

    // --- アクセサ・ゲッター ---
    /**
     * @brief D3D12Resource を取得する。
     * @return 取得された D3D12Resource
     */
    Object2DResource* GetD3D12Resource() {
        return resource_.get();
    }
    /**
     * @brief Shape を取得する。
     * @return 取得された Shape
     */
    Irufemi::Primitive2DType GetShape() const {
        return type_;
    }
    /**
     * @brief Size を取得する。
     * @return 取得された Size
     */
    const Irufemi::Vector2& GetSize() const {
        return size_;
    }
    /**
     * @brief Pivot を取得する。
     * @return 取得された Pivot
     */
    const Irufemi::Vector2& GetPivot() const {
        return pivot_;
    }
    /**
     * @brief Position を取得する。
     * @return 取得された Position
     */
    const Irufemi::Vector3& GetPosition() const {
        static const Irufemi::Vector3 kDefault{0.0f, 0.0f, 0.0f};
        return resource_ ? resource_->GetTransform().translate : kDefault;
    }
    /**
     * @brief Rotation を取得する。
     * @return 取得された Rotation
     */
    const Irufemi::Vector3& GetRotation() const {
        static const Irufemi::Vector3 kDefault{0.0f, 0.0f, 0.0f};
        return resource_ ? resource_->GetTransform().rotate : kDefault;
    }
    /**
     * @brief Scale を取得する。
     * @return 取得された Scale
     */
    const Irufemi::Vector3& GetScale() const {
        static const Irufemi::Vector3 kDefault{1.0f, 1.0f, 1.0f};
        return resource_ ? resource_->GetTransform().scale : kDefault;
    }
    /**
     * @brief Color を取得する。
     * @return 取得された Color
     */
    const Irufemi::Vector4& GetColor() const {
        static const Irufemi::Vector4 kDefault{1.0f, 1.0f, 1.0f, 1.0f};
        return (resource_ && resource_->GetMaterialData()) ? resource_->GetMaterialData()->color : kDefault;
    }
    /**
     * @brief Subdivision を取得する。
     * @return 取得された Subdivision
     */
    uint32_t GetSubdivision() const {
        return subdivision_;
    }
    /**
     * @brief Thickness を取得する。
     * @return 取得された Thickness
     */
    float GetThickness() const {
        return thickness_;
    }
    /**
     * @brief TextureHandle を取得する。
     * @return 取得された TextureHandle
     */
    Irufemi::ResourceHandle GetTextureHandle() const {
        return resource_ ? resource_->GetTextureHandle() : Irufemi::ResourceHandle();
    }

    // --- プロパティのセッター ---

    /**
     * @brief 形状を変更し、必要に応じてメッシュを再構築する
     */
    void SetShape(Irufemi::Primitive2DType type);

    /**
     * @brief 基準サイズを設定する（ピクセル単位などを想定）
     */
    void SetSize(const Irufemi::Vector2& size);

    /**
     * @brief ピボット（アンカー）を設定する（0.0～1.0）
     * @details 左上={0,0}, 中心={0.5,0.5}, 右下={1,1} など
     */
    void SetPivot(const Irufemi::Vector2& pivot);

    /**
     * @brief 位置（World Irufemi::Transform）を設定する
     */
    void SetPosition(const Irufemi::Vector3& position);
    /**
     * @brief Position を設定する。
     * @param[in] position 設定する Position の値
     */
    void SetPosition(const Irufemi::Vector2& position) {
        SetPosition({position.x, position.y, 0.0f});
    }

    /**
     * @brief 回転（Z軸のみ想定）を設定する
     */
    void SetRotationZ(float rad);

    /**
     * @brief スケール（倍率）を設定する
     */
    void SetScale(const Irufemi::Vector3& scale);
    /**
     * @brief Scale を設定する。
     * @param[in] scale 設定する Scale の値
     */
    void SetScale(const Irufemi::Vector2& scale) {
        SetScale({scale.x, scale.y, 1.0f});
    }

    /**
     * @brief ベースカラーを設定する
     */
    void SetColor(const Irufemi::Vector4& color);

    /**
     * @brief テクスチャを設定する
     */
    void SetTexture(const std::string& textureName);

    /**
     * @brief UI描画階層（UILayer）を設定する
     */
    void SetLayer(UILayer layer) {
        layer_ = layer;
        isTopMost_ = (layer >= UILayer::SystemOverlay);
    }
    /**
     * @brief UI描画階層（UILayer）を取得する
     */
    UILayer GetLayer() const {
        return layer_;
    }

    /**
     * @brief レイヤー内の描画優先度（SortingOrder）を設定する
     */
    void SetSortingOrder(int32_t order) {
        sortingOrder_ = order;
    }
    /**
     * @brief レイヤー内の描画優先度（SortingOrder）を取得する
     */
    int32_t GetSortingOrder() const {
        return sortingOrder_;
    }

    /**
     * @brief 最前面描画（UIなど）のフラグを設定する（後方互換用）
     */
    void SetTopMost(bool isTopMost) {
        SetLayer(isTopMost ? UILayer::SystemOverlay : UILayer::GameHUD);
    }
    /**
     * @brief IsTopMost かどうかを判定する（後方互換用）
     */
    bool IsTopMost() const {
        return layer_ >= UILayer::SystemOverlay;
    }

    /**
     * @brief リング形状などでの「太さ（線幅など）」を設定する（ピクセル単位等）
     */
    void SetThickness(float thickness);

    /**
     * @brief 円やリングなどの頂点分割数を設定する
     */
    void SetSubdivision(uint32_t subdiv);

    // --- 各種マネージャの静的設定 ---
    /**
     * @brief TextureManager を設定する。
     * @param[in] texM 設定する TextureManager の値
     */
    static void SetTextureManager(Irufemi::TextureManager* texM) {
        textureManager_ = texM;
    }
    /**
     * @brief DrawManager を設定する。
     * @param[in] drawM 設定する DrawManager の値
     */
    static void SetDrawManager(Irufemi::DrawManager* drawM) {
        drawManager_ = drawM;
    }
    /**
     * @brief DebugUI を設定する。
     * @param[in] ui 設定する DebugUI の値
     */
    static void SetDebugUI(DebugUI* ui) {
        ui_ = ui;
    }
    /**
     * @brief Engine を設定する。
     * @param[in] engine 設定する Engine の値
     */
    static void SetEngine(IrufemiEngine* engine) {
        engine_ = engine;
    }

    // --- インスタンス単位の依存注入 (DI) ---
    /// @brief インスタンス固有の TextureManager を設定する
    /// @param[in] texM TextureManager のポインタ
    void SetTextureManagerInstance(Irufemi::TextureManager* texM) {
        instTextureManager_ = texM;
    }
    /// @brief インスタンス固有の DrawManager を設定する
    /// @param[in] drawM DrawManager のポインタ
    void SetDrawManagerInstance(Irufemi::DrawManager* drawM) {
        instDrawManager_ = drawM;
    }
    /// @brief インスタンス固有の DebugUI を設定する
    /// @param[in] ui DebugUI のポインタ
    void SetDebugUIInstance(DebugUI* ui) {
        instUi_ = ui;
    }
    /// @brief インスタンス固有の IrufemiEngine を設定する
    /// @param[in] engine IrufemiEngine のポインタ
    void SetEngineInstance(IrufemiEngine* engine) {
        instEngine_ = engine;
    }

private:
    /**
     * @brief 現在の type_, size_, pivot_ に基づいてメッシュ（頂点・インデックス）を再構築する
     * @details 構築したデータは Object2DResource に渡し、バッファ再生成が必要かどうかの判断は
     *          Object2DResource 側に委譲します。
     */
    void RebuildMesh();

    // 内部メッシュ構築用ヘルパー
    /**
     * @brief BuildRect を実行する。
     */
    void BuildRect();
    /**
     * @brief BuildTriangle を実行する。
     */
    void BuildTriangle();
    /**
     * @brief BuildCircle を実行する。
     */
    void BuildCircle(uint32_t subdiv);
    /**
     * @brief BuildRing を実行する。
     */
    void BuildRing(uint32_t subdiv);
    /**
     * @brief BuildLine を実行する。
     */
    void BuildLine();

private:
    std::unique_ptr<Object2DResource> resource_ = nullptr;

    Primitive2DType type_ = Primitive2DType::Rect;
    Vector2 size_ = {100.0f, 100.0f};
    Vector2 pivot_ = {0.5f, 0.5f};
    float thickness_ = 10.0f;   //!< RingやLineでの太さ
    uint32_t subdivision_ = 64; //!< 円系の分割数

    bool isTopMost_ = false; //!< UI用など、最前面描画フラグ
    UILayer layer_ = UILayer::GameHUD;
    int32_t sortingOrder_ = 0;
    bool isMeshDirty_ = true;          //!< メッシュ再構築フラグ
    int32_t selectedTextureIndex_ = 0; //!< デバッグUI用

    // インスタンス単位の依存参照（未設定時は静的フォールバックを使用）
    /// @brief 使用する TextureManager を取得する
    /// @return TextureManager のポインタ
    TextureManager* GetTextureManagerInstance() const {
        return instTextureManager_ ? instTextureManager_ : textureManager_;
    }
    /// @brief 使用する DrawManager を取得する
    /// @return DrawManager のポインタ
    DrawManager* GetDrawManagerInstance() const {
        return instDrawManager_ ? instDrawManager_ : drawManager_;
    }
    /// @brief 使用する DebugUI を取得する
    /// @return DebugUI のポインタ
    DebugUI* GetDebugUIInstance() const {
        return instUi_ ? instUi_ : ui_;
    }
    /// @brief 使用する IrufemiEngine を取得する
    /// @return IrufemiEngine のポインタ
    IrufemiEngine* GetEngineInstance() const {
        return instEngine_ ? instEngine_ : engine_;
    }

    TextureManager* instTextureManager_ = nullptr;
    DrawManager* instDrawManager_ = nullptr;
    DebugUI* instUi_ = nullptr;
    IrufemiEngine* instEngine_ = nullptr;

    // 静的マネージャ参照（後方互換フォールバック用）
    static TextureManager* textureManager_;
    static DrawManager* drawManager_;
    static DebugUI* ui_;
    static IrufemiEngine* engine_;
};

} // namespace Irufemi
