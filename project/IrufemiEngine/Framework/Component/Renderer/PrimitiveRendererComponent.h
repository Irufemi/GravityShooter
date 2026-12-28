#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include <memory>
#include <string>
#include "Core/Type/PrimitiveType.h"
#include "Core/Shape/Sphere.h"
#include "Renderer/Pipeline/PSOManager.h"

namespace Irufemi {

class Primitive3DObject;
class TransformComponent;

/**
 * @class PrimitiveRendererComponent
 * @brief 3D基本プリミティブ描画用レンダラーコンポーネント
 * @details Cube, Sphere, Cylinder, Capsule, Torus などの3D基本形状を動的生成し、
 *          PBRマテリアルパラメータ（Metallic, Roughness等）やライティング設定を適用して描画します。
 */
class PrimitiveRendererComponent : public Component {
public:
    PrimitiveRendererComponent();
    ~PrimitiveRendererComponent() override;

    /**
     * @brief 初期化処理を実行します
     */
    void Initialize() override;

    /**
     * @brief 生成時の自己完結初期化（Primitive3DObjectの生成・メッシュ構築）を行います
     */
    void OnAwake() override;

    /**
     * @brief スポーン時にワールド座標・Transform確定時の描画ステート同期を行います
     */
    void OnSpawned() override;

    /**
     * @brief TransformComponentの最新位置・回転・スケールを描画オブジェクトへ反映します
     */
    void SyncRenderState() override;

    /**
     * @brief 毎フレームの更新処理（描画ステート同期）を実行します
     */
    void Update() override;

    /**
     * @brief 描画マネージャへプリミティブ描画コマンドを登録します
     */
    void Draw() override;

    /**
     * @brief エディタモード中も更新を行うかを判定します
     * @return 常に true
     */
    bool CanUpdateInEditMode() const override {
        return true;
    }

    /**
     * @brief 描画可能な内部オブジェクト（Primitive3DObject）へのポインタを取得します
     * @return IRenderable インターフェースポインタ
     */
    Irufemi::IRenderable* GetRenderable() override;

    // エディタのRaycast用
    /**
     * @brief エディタピッキング用のワールドバウンディングスフィアを取得します
     * @return バウンディングスフィア
     */
    Irufemi::Sphere GetWorldSphere() const;

    /**
     * @brief エディタピッキング用のレイキャスト判定を行います
     * @param[in] ray 判定用レイ
     * @param[out] outDistance ヒット時の距離
     * @return ヒットした場合は true
     */
    bool Raycast(const Irufemi::Ray& ray, float& outDistance) const override;

    /**
     * @brief コンポーネントの識別名を取得します
     * @return クラス名文字列
     */
    std::string GetComponentName() const override {
        return "PrimitiveRendererComponent";
    }

    /**
     * @brief コンポーネントの状態を JSON にシリアライズします
     * @return シリアライズされた JSON オブジェクト
     */
    nlohmann::json Serialize() override;

    /**
     * @brief JSON からコンポーネントの状態を復元します
     * @param[in] j 読み込む JSON オブジェクト
     */
    void Deserialize(const nlohmann::json& j) override;

    // プロパティ操作
    /**
     * @brief 描画するプリミティブ形状のタイプを設定し、メッシュを再構築します
     * @param[in] type プリミティブ形状タイプ（Cube, Sphere 等）
     */
    void SetShape(Irufemi::PrimitiveType type);

    /**
     * @brief 基本乗算カラー（RGBA）を設定します
     * @param[in] color 設定するカラー
     */
    void SetColor(const Irufemi::Vector4& color);

    /**
     * @brief 表面に貼り付けるテクスチャパスを設定します
     * @param[in] texturePath テクスチャファイルの相対パス
     */
    void SetTexture(const std::string& texturePath);

    /**
     * @brief ライティング計算を有効にするかどうかを設定します
     * @param[in] enable 有効にする場合は true
     */
    void SetEnableLighting(bool enable);

    /**
     * @brief ライティングモデル（Lambert, Half-Lambert, Phong, PBR等）を設定します
     * @param[in] mode ライティングモード番号
     */
    void SetLightingMode(int32_t mode);

    /**
     * @brief PBR メタリック（金属度：0.0f〜1.0f）を設定します
     * @param[in] metallic メタリック値
     */
    void SetMetallic(float metallic);

    /**
     * @brief PBR ラフネス（粗さ：0.0f〜1.0f）を設定します
     * @param[in] roughness ラフネス値
     */
    void SetRoughness(float roughness);

    /**
     * @brief アルファテストの基準値（カットオフ閾値）を設定します
     * @param[in] alphaRef 閾値
     */
    void SetAlphaReference(float alphaRef);

    /**
     * @brief テクスチャサンプラーを Clamp に固定するかどうかを設定します
     * @param[in] useClamp Clamp サンプラーを使用する場合は 1
     */
    void SetUseClampSampler(int32_t useClamp);

    /**
     * @brief 半透明・エフェクト（遅延・Zソート描画、深度書き込み無効）かどうかを設定します
     * @param[in] isTransparent 半透明描画を行う場合は true
     */
    void SetIsTransparent(bool isTransparent);

    /**
     * @brief 半透明・エフェクトかどうかを取得します
     * @return 半透明描画が有効な場合は true
     */
    bool GetIsTransparent() const {
        return isTransparent_;
    }

    /**
     * @brief エフェクトマスクの有効/無効を設定します
     * @param[in] enable 有効フラグ
     */
    void SetEnableEffectMask(bool enable);

    /**
     * @brief カスタムエフェクトのタイプを設定します
     * @param[in] type エフェクトタイプ
     */
    void SetCustomEffectType(int32_t type);

    /**
     * @brief カスタムエフェクトのパラメータを設定します
     * @param[in] param エフェクトパラメータ
     */
    void SetCustomEffectParam(float param);

    /**
     * @brief CustomPSO を設定します（名前指定）
     * @param[in] psoName PSO名（空文字の場合は解除）
     * @param[in] blend ブレンドモード
     * @param[in] depth 深度設定
     * @param[in] cull カリングモード
     */
    void SetCustomPSO(const std::string& psoName, Irufemi::BlendMode blend = Irufemi::BlendMode::kBlendModeNormal,
                      PSOManager::DepthWrite depth = PSOManager::DepthWrite::Enable,
                      PSOManager::CullMode cull = PSOManager::CullMode::Back);

    /**
     * @brief 設定されている CustomPSO を解除し、通常のパイプラインに戻します
     */
    void ClearCustomPSO();

    /**
     * @brief 汎用カスタム定数バッファ（RootSlot::Special = b6）のGPU仮想アドレスを設定します
     * @param[in] addr GPU仮想アドレス
     */
    void SetCustomCBVAddress(D3D12_GPU_VIRTUAL_ADDRESS addr);

    /**
     * @brief エフェクトマスクが有効かどうかを取得します
     * @return 有効な場合は true
     */
    bool GetEnableEffectMask() const {
        return enableEffectMask_;
    }

    /**
     * @brief カスタムエフェクトのタイプを取得します
     * @return エフェクトタイプ
     */
    int32_t GetCustomEffectType() const {
        return customEffectType_;
    }

    /**
     * @brief カスタムエフェクトのパラメータを取得します
     * @return エフェクトパラメータ
     */
    float GetCustomEffectParam() const {
        return customEffectParam_;
    }

    /**
     * @brief 現在の形状設定・分割数パラメータに基づいて 3D メッシュを再生成します
     */
    void RebuildMesh();

    /// @brief 内部の Primitive3DObject ポインタを取得する
    /// @return Primitive3DObject 生ポインタ
    Irufemi::Primitive3DObject* GetPrimitive() const {
        return primitive_.get();
    }
    /// @brief 現在のプリミティブ形状インデックスを取得する
    /// @return 形状タイプインデックス
    int32_t GetCurrentTypeIndex() const {
        return currentTypeIndex_;
    }
    /// @brief 汎用プリミティブの半径を取得・設定する
    float GetRadius() const {
        return radius_;
    }
    void SetRadius(float radius) {
        radius_ = radius;
    }
    /// @brief 汎用プリミティブの分割数を取得・設定する
    int32_t GetSubdivisions() const {
        return subdivisions_;
    }
    void SetSubdivisions(int32_t subdivisions) {
        subdivisions_ = subdivisions;
    }
    /// @brief プリミティブの高さを取得・設定する
    float GetHeight() const {
        return height_;
    }
    void SetHeight(float height) {
        height_ = height;
    }
    /// @brief 円柱／円錐の上面半径を取得・設定する
    float GetTopRadius() const {
        return topRadius_;
    }
    void SetTopRadius(float topRadius) {
        topRadius_ = topRadius;
    }
    /// @brief 円柱／円錐の底面半径を取得・設定する
    float GetBottomRadius() const {
        return bottomRadius_;
    }
    void SetBottomRadius(float bottomRadius) {
        bottomRadius_ = bottomRadius;
    }
    /// @brief 円柱／円錐の上面キャップ有無を取得・設定する
    bool HasTop() const {
        return hasTop_;
    }
    void SetHasTop(bool hasTop) {
        hasTop_ = hasTop;
    }
    /// @brief 円柱／円錐の底面キャップ有無を取得・設定する
    bool HasBottom() const {
        return hasBottom_;
    }
    void SetHasBottom(bool hasBottom) {
        hasBottom_ = hasBottom;
    }
    /// @brief トーラスの大半径を取得・設定する
    float GetTorusMajorRadius() const {
        return torusMajorRadius_;
    }
    void SetTorusMajorRadius(float r) {
        torusMajorRadius_ = r;
    }
    /// @brief トーラスの小半径を取得・設定する
    float GetTorusMinorRadius() const {
        return torusMinorRadius_;
    }
    void SetTorusMinorRadius(float r) {
        torusMinorRadius_ = r;
    }
    /// @brief トーラスの主軸分割数を取得・設定する
    int32_t GetTorusMajorSegments() const {
        return torusMajorSegments_;
    }
    void SetTorusMajorSegments(int32_t s) {
        torusMajorSegments_ = s;
    }
    /// @brief トーラスの断面分割数を取得・設定する
    int32_t GetTorusMinorSegments() const {
        return torusMinorSegments_;
    }
    void SetTorusMinorSegments(int32_t s) {
        torusMinorSegments_ = s;
    }

private:
    std::unique_ptr<Irufemi::Primitive3DObject> primitive_;
    int32_t currentTypeIndex_ = 2; // デフォルトは Cube (2)
    bool isTransparent_ = false;
    bool enableEffectMask_ = false;
    int32_t customEffectType_ = 0;
    float customEffectParam_ = 0.0f;
    uint64_t lastTransformVersion_ = 0; ///< 前回同期した TransformComponent のバージョン番号

    // --- マテリアル設定キャッシュ（OnAwake 前のセッター呼び出しも保持・反映） ---
    Irufemi::Vector4 color_ = {1.0f, 1.0f, 1.0f, 1.0f};
    std::string texturePath_ = "resources/uvChecker.png";
    bool enableLighting_ = true;
    int32_t lightingMode_ = 3;
    float metallic_ = 0.0f;
    float roughness_ = 0.5f;
    float alphaReference_ = 0.0f;
    int32_t useClampSampler_ = 0;

    // --- カスタム描画設定（OnAwake前・RebuildMesh後でも維持） ---
    std::string customPSOName_;
    Irufemi::BlendMode customBlend_ = Irufemi::BlendMode::kBlendModeNormal;
    PSOManager::DepthWrite customDepth_ = PSOManager::DepthWrite::Enable;
    PSOManager::CullMode customCull_ = PSOManager::CullMode::Back;
    D3D12_GPU_VIRTUAL_ADDRESS customCBVAddress_ = 0;

    /// @brief 内部の Primitive3DObject が未生成であれば生成する
    void EnsurePrimitiveCreated();
    /// @brief キャッシュされたカスタム PSO・CBV 設定を内部オブジェクトへ反映する
    void ApplyCustomRenderState();

    // --- メッシュ生成用パラメータ ---
    // 汎用
    float radius_ = 1.0f;
    int32_t subdivisions_ = 16;
    float height_ = 1.0f;

    // Irufemi::Cylinder / Cone 用
    float topRadius_ = 1.0f;
    float bottomRadius_ = 1.0f;
    bool hasTop_ = true;
    bool hasBottom_ = true;

    // Torus 用
    float torusMajorRadius_ = 1.0f;
    float torusMinorRadius_ = 0.3f;
    int32_t torusMajorSegments_ = 32;
    int32_t torusMinorSegments_ = 16;
};

} // namespace Irufemi
