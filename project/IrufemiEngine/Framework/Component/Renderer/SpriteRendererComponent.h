#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Renderer/Object/2D/Sprite/Sprite.h"
#include <memory>
#include <string>
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector4.h"

namespace Irufemi {

class TransformComponent;

/**
 * @class SpriteRendererComponent
 * @brief 2Dスプライト描画用コンポーネント
 * @details 2D画像テクスチャのアンカー・フリップ・カラー・サイズ管理を行い、ワールドトランスフォームに同期して描画します
 */
class SpriteRendererComponent : public Component {
public:
    SpriteRendererComponent();
    virtual ~SpriteRendererComponent();

    /**
     * @brief 初期化処理を実行します
     */
    void Initialize() override;

    /**
     * @brief 生成時の自己完結初期化（Spriteオブジェクトの生成・初期プロパティ適用）を行います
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
     * @brief 描画マネージャへスプライト描画コマンドを登録します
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
     * @brief ポーズ中（TimeScale == 0.0f）も描画ステート同期を行うかを判定します
     * @return 常に true（時間進行ロジックを持たないUI描画同期のため）
     */
    bool CanUpdateWhenPaused() const override {
        return true;
    }

    /**
     * @brief 描画可能な内部オブジェクト（Sprite）へのポインタを取得します
     * @return IRenderable インターフェースポインタ
     */
    Irufemi::IRenderable* GetRenderable() override {
        return sprite_.get();
    }

    /**
     * @brief 描画するテクスチャパスを取得します
     * @return テクスチャパス文字列
     */
    const std::string& GetTexturePath() const {
        return texturePath_;
    }

    /**
     * @brief UI描画階層（UILayer）を設定します
     * @param[in] layer レイヤー指定
     */
    void SetLayer(Irufemi::UILayer layer);

    /**
     * @brief UI描画階層を取得します
     * @return UILayer
     */
    Irufemi::UILayer GetLayer() const {
        return layer_;
    }

    /**
     * @brief レイヤー内の描画優先度（SortingOrder）を設定します
     * @param[in] order ソート順（大きいほど手前に描画）
     */
    void SetSortingOrder(int32_t order);

    /**
     * @brief レイヤー内の描画優先度を取得します
     * @return ソート順
     */
    int32_t GetSortingOrder() const {
        return sortingOrder_;
    }

    /**
     * @brief 最前面描画が有効かどうかを取得します（後方互換用）
     * @return 最前面描画が有効なら true
     */
    bool IsTopMost() const {
        return layer_ >= Irufemi::UILayer::SystemOverlay;
    }

    /**
     * @brief 最前面描画の有効/無効を設定します（後方互換用）
     * @param[in] isTopMost 最前面描画フラグ
     */
    void SetTopMost(bool isTopMost);

    /**
     * @brief 水平反転が有効かどうかを取得します
     * @return 水平反転が有効なら true
     */
    bool IsFlipX() const {
        return isFlipX_;
    }

    /**
     * @brief 水平反転の有効/無効を設定します
     * @param[in] isFlipX 水平反転フラグ
     */
    void SetFlipX(bool isFlipX);

    /**
     * @brief 垂直反転が有効かどうかを取得します
     * @return 垂直反転が有効なら true
     */
    bool IsFlipY() const {
        return isFlipY_;
    }

    /**
     * @brief 垂直反転の有効/無効を設定します
     * @param[in] isFlipY 垂直反転フラグ
     */
    void SetFlipY(bool isFlipY);

    /**
     * @brief 描画するテクスチャパスを設定します
     * @param[in] texturePath 読み込むテクスチャの相対パス
     */
    void SetTexture(const std::string& texturePath);

    /**
     * @brief 内部の Sprite オブジェクトを取得します
     * @return Sprite オブジェクトの生ポインタ
     */
    Irufemi::Sprite* GetSprite() const {
        return sprite_.get();
    }

    /**
     * @brief アンカーポイント（原点位置：0.0f〜1.0f）を設定します
     * @param[in] anchor 設定するアンカー座標
     */
    void SetAnchor(const Irufemi::Vector2& anchor);

    /**
     * @brief アンカーポイントを取得します
     * @return 現在のアンカー座標
     */
    const Irufemi::Vector2& GetAnchor() const {
        return anchor_;
    }

    /**
     * @brief ベース描画サイズを設定します
     * @param[in] size 設定するサイズ（幅・高さ）
     */
    void SetBaseSize(const Irufemi::Vector2& size);

    /**
     * @brief ベース描画サイズを取得します
     * @return 現在のベースサイズ
     */
    const Irufemi::Vector2& GetBaseSize() const {
        return size_;
    }

    /**
     * @brief スプライトの基準カラーを取得します
     * @return 現在設定されているカラー
     */
    const Irufemi::Vector4& GetColor() const {
        return color_;
    }

    /**
     * @brief スプライトの基準カラーを設定します
     * @param[in] color 設定するカラー
     */
    void SetColor(const Irufemi::Vector4& color) {
        color_ = color;
        if (sprite_) {
            sprite_->SetColor(color_);
        }
    }

    /**
     * @brief CustomPSO を設定します（名前指定）
     * @param[in] psoName PSO名（空文字の場合は解除）
     * @param[in] blend ブレンドモード
     * @param[in] depth 深度設定
     * @param[in] cull カリングモード
     */
    void SetCustomPSO(const std::string& psoName, Irufemi::BlendMode blend = Irufemi::BlendMode::kBlendModeNormal,
                      PSOManager::DepthWrite depth = PSOManager::DepthWrite::Off,
                      PSOManager::CullMode cull = PSOManager::CullMode::None);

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
     * @brief コンポーネントの識別名を取得します
     * @return クラス名文字列
     */
    std::string GetComponentName() const override {
        return "SpriteRendererComponent";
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

private:
    std::unique_ptr<Irufemi::Sprite> sprite_;
    std::string texturePath_ = "";
    bool isTopMost_ = false;
    Irufemi::UILayer layer_ = Irufemi::UILayer::GameHUD;
    int32_t sortingOrder_ = 0;
    bool isFlipX_ = false;
    bool isFlipY_ = false;
    Irufemi::Vector2 anchor_{0.5f, 0.5f};
    Irufemi::Vector2 size_{640.0f, 360.0f};
    Irufemi::Vector4 color_ = {1.0f, 1.0f, 1.0f, 1.0f};

    // --- カスタム描画設定（OnAwake前でも保持） ---
    std::string customPSOName_;
    Irufemi::BlendMode customBlend_ = Irufemi::BlendMode::kBlendModeNormal;
    PSOManager::DepthWrite customDepth_ = PSOManager::DepthWrite::Off;
    PSOManager::CullMode customCull_ = PSOManager::CullMode::None;
    D3D12_GPU_VIRTUAL_ADDRESS customCBVAddress_ = 0;

    /// @brief キャッシュされたカスタム PSO・CBV 設定を内部スプライトへ反映する
    void ApplyCustomRenderState();
};

} // namespace Irufemi
