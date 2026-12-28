#pragma once

#include "Renderer/PostProcess/Effects/IPostProcessEffect.h"
#include "Renderer/PostProcess/PostProcessParams.h"
#include <vector>

namespace Irufemi {

/**
 * @class CombinedPostEffect
 * @brief 統合ポストプロセスエフェクト（Uber Shader による単一/複数エフェクトの一括合成）
 * @details シングルパス系の各種設定パラメータ（ToneMapping, HSV, Vignette, Outline等）を保持・管理
 */
class CombinedPostEffect : public IPostProcessEffect {
public:
    /// @brief コンストラクタ・デストラクタ
    CombinedPostEffect() = default;
    ~CombinedPostEffect() override = default;

    /**
     * @brief バッチ実行するエフェクト一覧を設定する
     */
    void SetBatch(const std::vector<PostProcessManager::Mode>& batch) {
        batch_ = batch;
    }

    /**
     * @brief バッチをクリアする
     */
    void ClearBatch() {
        batch_.clear();
    }

    /**
     * @brief 指定レイヤーのエフェクトパラメータを初期値にリセットする
     * @param targetLayer リセット対象のレイヤー (PreUI / PostUI / All)
     */
    void Reset(PostProcessManager::Layer targetLayer);
    void Reset() override {
        Reset(PostProcessManager::Layer::All);
    }

    /// @brief 独立パス要求の有無を返す（統合パスのため false）
    bool RequiresSeparatePass() const override {
        return false;
    }
    /// @brief 統合ポストプロセスエフェクトの描画コマンドを発行する
    void Render(const PostProcessRenderContext& context) override;
    /// @brief 統合ポストプロセスパスを RenderGraph へ登録する
    void PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager, TransientResourceHandle inputHandle,
                        TransientResourceHandle outputHandle, bool writeToScreen) override;

    /**
     * @brief バッチおよびマスクフラグ・出力レイヤーを直接指定してパスを構築する
     * @param[in] layer 実行レイヤー（PostUI の最終出力時のみバックバッファ直接出力対象）
     */
    void PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager, TransientResourceHandle inputHandle,
                        TransientResourceHandle outputHandle, bool writeToScreen,
                        const std::vector<PostProcessManager::Mode>& batch, bool useMask,
                        PostProcessManager::Layer layer = PostProcessManager::Layer::PreUI);

    /**
     * @brief 指定したバッチ情報を用いて描画を実行する
     */
    void RenderWithBatch(const PostProcessRenderContext& context, const std::vector<PostProcessManager::Mode>& batch);

    /**
     * @brief エフェクトなしの画面コピー（Final Pass）を描画する
     */
    static void RenderFinalCopyPass(const PostProcessRenderContext& context);

    // --- シングルパスパラメータ アクセサ ---
    /// @brief トーンマッピングパラメータの編集・取得・設定
    ToneMappingParams& EditToneMappingParams() {
        return toneMappingParams_;
    }
    const ToneMappingParams& GetToneMappingParams() const {
        return toneMappingParams_;
    }
    void SetToneMappingParams(const ToneMappingParams& p) {
        toneMappingParams_ = p;
    }

    /// @brief HSV色調整パラメータの編集・取得・設定
    HSVParams& EditHSVParams() {
        return hsvParams_;
    }
    const HSVParams& GetHSVParams() const {
        return hsvParams_;
    }
    void SetHSVParams(const HSVParams& p) {
        hsvParams_ = p;
    }

    /// @brief ビネットパラメータの編集・取得・設定
    VignetteParams& EditVignetteParams() {
        return vignetteParams_;
    }
    const VignetteParams& GetVignetteParams() const {
        return vignetteParams_;
    }
    void SetVignetteParams(const VignetteParams& p) {
        vignetteParams_ = p;
    }

    /// @brief アウトラインパラメータの編集・取得・設定
    OutlineParams& EditOutlineParams() {
        return outlineParams_;
    }
    const OutlineParams& GetOutlineParams() const {
        return outlineParams_;
    }
    void SetOutlineParams(const OutlineParams& p) {
        outlineParams_ = p;
    }

    /// @brief 放射状ブラーパラメータの編集・取得
    RadialBlurParams& EditRadialBlurParams() {
        return radialBlurParams_;
    }
    const RadialBlurParams& GetRadialBlurParams() const {
        return radialBlurParams_;
    }

    /// @brief フェードパラメータの編集・取得
    FadeParams& EditFadeParams() {
        return fadeParams_;
    }
    const FadeParams& GetFadeParams() const {
        return fadeParams_;
    }

    /// @brief スライドパラメータの編集・取得
    SlideParams& EditSlideParams() {
        return slideParams_;
    }
    const SlideParams& GetSlideParams() const {
        return slideParams_;
    }

    /// @brief ディゾルブパラメータの編集・取得
    DissolveParams& EditDissolveParams() {
        return dissolveParams_;
    }
    const DissolveParams& GetDissolveParams() const {
        return dissolveParams_;
    }

    /// @brief ノイズパラメータの編集・取得
    NoiseParams& EditNoiseParams() {
        return noiseParams_;
    }
    const NoiseParams& GetNoiseParams() const {
        return noiseParams_;
    }

    /// @brief グリッチパラメータの編集・取得
    GlitchParams& EditGlitchParams() {
        return glitchParams_;
    }
    const GlitchParams& GetGlitchParams() const {
        return glitchParams_;
    }

    /// @brief 輝度ベースアウトラインパラメータの編集・取得
    LuminanceOutlineParams& EditLuminanceOutlineParams() {
        return luminanceOutlineParams_;
    }
    const LuminanceOutlineParams& GetLuminanceOutlineParams() const {
        return luminanceOutlineParams_;
    }

    /// @brief ピクセレーションパラメータの編集・取得
    PixelationParams& EditPixelationParams() {
        return pixelationParams_;
    }
    const PixelationParams& GetPixelationParams() const {
        return pixelationParams_;
    }

    /// @brief 点描画パラメータの編集・取得
    PointillismParams& EditPointillismParams() {
        return pointillismParams_;
    }
    const PointillismParams& GetPointillismParams() const {
        return pointillismParams_;
    }

    /// @brief ポスタリゼーションパラメータの編集・取得
    PosterizationParams& EditPosterizationParams() {
        return posterizationParams_;
    }
    const PosterizationParams& GetPosterizationParams() const {
        return posterizationParams_;
    }

    /// @brief 暗視ゴーグルパラメータの編集・取得
    NightVisionParams& EditNightVisionParams() {
        return nightVisionParams_;
    }
    const NightVisionParams& GetNightVisionParams() const {
        return nightVisionParams_;
    }

    /// @brief 万華鏡パラメータの編集・取得
    KaleidoscopeParams& EditKaleidoscopeParams() {
        return kaleidoscopeParams_;
    }
    const KaleidoscopeParams& GetKaleidoscopeParams() const {
        return kaleidoscopeParams_;
    }

    /// @brief 色収差パラメータの編集・取得
    ChromaticAberrationParams& EditChromaticAberrationParams() {
        return chromaticAberrationParams_;
    }
    const ChromaticAberrationParams& GetChromaticAberrationParams() const {
        return chromaticAberrationParams_;
    }

    /// @brief ディスプレイスメントマップパラメータの編集・取得
    DisplacementMapParams& EditDisplacementMapParams() {
        return displacementMapParams_;
    }
    const DisplacementMapParams& GetDisplacementMapParams() const {
        return displacementMapParams_;
    }

    /// @brief 方向ブラーパラメータの編集・取得
    DirectionalBlurParams& EditDirectionalBlurParams() {
        return directionalBlurParams_;
    }
    const DirectionalBlurParams& GetDirectionalBlurParams() const {
        return directionalBlurParams_;
    }

    /// @brief ハーフトーンパラメータの編集・取得
    HalftoneParams& EditHalftoneParams() {
        return halftoneParams_;
    }
    const HalftoneParams& GetHalftoneParams() const {
        return halftoneParams_;
    }

    /// @brief 被写界深度パラメータの編集・取得
    DepthOfFieldParams& EditDepthOfFieldParams() {
        return dofParams_;
    }
    const DepthOfFieldParams& GetDepthOfFieldParams() const {
        return dofParams_;
    }

    /// @brief 平滑化ブラーパラメータの編集・取得
    SmoothingParams& EditSmoothingParams() {
        return smoothingParams_;
    }
    const SmoothingParams& GetSmoothingParams() const {
        return smoothingParams_;
    }

    /// @brief ガウスブラーパラメータの編集・取得
    GaussianParams& EditGaussianParams() {
        return gaussianParams_;
    }
    const GaussianParams& GetGaussianParams() const {
        return gaussianParams_;
    }

    /// @brief 重力波ディストーションパラメータの編集・取得
    GravityDistortionParams& EditGravityDistortionParams() {
        return gravityDistortionParams_;
    }
    const GravityDistortionParams& GetGravityDistortionParams() const {
        return gravityDistortionParams_;
    }

    /// @brief ブラックホール／超新星パラメータの編集・取得
    BlackHoleSupernovaParams& EditBlackHoleSupernovaParams() {
        return blackHoleSupernovaParams_;
    }
    const BlackHoleSupernovaParams& GetBlackHoleSupernovaParams() const {
        return blackHoleSupernovaParams_;
    }

    /// @brief バンド・デシネ調アウトラインパラメータの編集・取得
    BandeDessineeOutlineParams& EditBandeDessineeOutlineParams() {
        return bdOutlineParams_;
    }
    const BandeDessineeOutlineParams& GetBandeDessineeOutlineParams() const {
        return bdOutlineParams_;
    }

    /// @brief 超高圧電磁カタクリズムパラメータの編集・取得
    LightningCataclysmParams& EditLightningCataclysmParams() {
        return lightningCataclysmParams_;
    }
    const LightningCataclysmParams& GetLightningCataclysmParams() const {
        return lightningCataclysmParams_;
    }

    // MultiPass/voidエフェクト用ダミースタブ（SSOTマクロ自動展開時の完全な構文合法性を保証）
    struct DummyParam {
        /// @brief 任意の代入を無視するダミー演算子
        template <typename T> DummyParam& operator=(const T&) {
            return *this;
        }
    };
    /// @brief SSOTマクロ展開互換用のダミーパラメータアクセサ群
    DummyParam& Editvoid() {
        static DummyParam s;
        return s;
    }
    DummyParam& EditBloomParams() {
        static DummyParam s;
        return s;
    }
    DummyParam& EditDualKawaseBlurParams() {
        static DummyParam s;
        return s;
    }
    DummyParam& EditLightShaftsParams() {
        static DummyParam s;
        return s;
    }

    /**
     * @brief 自身が保持するシングルパスパラメータをマネージャーの CombinedParams に流し込む
     */
    void SyncParamsToCombined(CombinedParams& combined) const;

private:
    std::vector<PostProcessManager::Mode> batch_;

    ToneMappingParams toneMappingParams_{};
    HSVParams hsvParams_{};
    VignetteParams vignetteParams_{};
    OutlineParams outlineParams_{};
    RadialBlurParams radialBlurParams_{};
    DissolveParams dissolveParams_{};
    NoiseParams noiseParams_{};
    GlitchParams glitchParams_{};
    LuminanceOutlineParams luminanceOutlineParams_{};
    PixelationParams pixelationParams_{};
    PointillismParams pointillismParams_{};
    PosterizationParams posterizationParams_{};
    NightVisionParams nightVisionParams_{};
    KaleidoscopeParams kaleidoscopeParams_{};
    ChromaticAberrationParams chromaticAberrationParams_{};
    DisplacementMapParams displacementMapParams_{};
    DirectionalBlurParams directionalBlurParams_{};
    HalftoneParams halftoneParams_{};
    DepthOfFieldParams dofParams_{};
    SmoothingParams smoothingParams_{};
    GaussianParams gaussianParams_{};
    FadeParams fadeParams_{};
    SlideParams slideParams_{};
    GravityDistortionParams gravityDistortionParams_{};
    BlackHoleSupernovaParams blackHoleSupernovaParams_{};
    BandeDessineeOutlineParams bdOutlineParams_{};
    LightningCataclysmParams lightningCataclysmParams_{};
};

} // namespace Irufemi
