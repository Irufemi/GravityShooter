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

    bool RequiresSeparatePass() const override {
        return false;
    }
    void Render(const PostProcessRenderContext& context) override;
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
    ToneMappingParams& EditToneMappingParams() {
        return toneMappingParams_;
    }
    const ToneMappingParams& GetToneMappingParams() const {
        return toneMappingParams_;
    }
    void SetToneMappingParams(const ToneMappingParams& p) {
        toneMappingParams_ = p;
    }

    HSVParams& EditHSVParams() {
        return hsvParams_;
    }
    const HSVParams& GetHSVParams() const {
        return hsvParams_;
    }
    void SetHSVParams(const HSVParams& p) {
        hsvParams_ = p;
    }

    VignetteParams& EditVignetteParams() {
        return vignetteParams_;
    }
    const VignetteParams& GetVignetteParams() const {
        return vignetteParams_;
    }
    void SetVignetteParams(const VignetteParams& p) {
        vignetteParams_ = p;
    }

    OutlineParams& EditOutlineParams() {
        return outlineParams_;
    }
    const OutlineParams& GetOutlineParams() const {
        return outlineParams_;
    }
    void SetOutlineParams(const OutlineParams& p) {
        outlineParams_ = p;
    }

    RadialBlurParams& EditRadialBlurParams() {
        return radialBlurParams_;
    }
    const RadialBlurParams& GetRadialBlurParams() const {
        return radialBlurParams_;
    }

    FadeParams& EditFadeParams() {
        return fadeParams_;
    }
    const FadeParams& GetFadeParams() const {
        return fadeParams_;
    }

    SlideParams& EditSlideParams() {
        return slideParams_;
    }
    const SlideParams& GetSlideParams() const {
        return slideParams_;
    }

    DissolveParams& EditDissolveParams() {
        return dissolveParams_;
    }
    const DissolveParams& GetDissolveParams() const {
        return dissolveParams_;
    }

    NoiseParams& EditNoiseParams() {
        return noiseParams_;
    }
    const NoiseParams& GetNoiseParams() const {
        return noiseParams_;
    }

    GlitchParams& EditGlitchParams() {
        return glitchParams_;
    }
    const GlitchParams& GetGlitchParams() const {
        return glitchParams_;
    }

    LuminanceOutlineParams& EditLuminanceOutlineParams() {
        return luminanceOutlineParams_;
    }
    const LuminanceOutlineParams& GetLuminanceOutlineParams() const {
        return luminanceOutlineParams_;
    }

    PixelationParams& EditPixelationParams() {
        return pixelationParams_;
    }
    const PixelationParams& GetPixelationParams() const {
        return pixelationParams_;
    }

    PointillismParams& EditPointillismParams() {
        return pointillismParams_;
    }
    const PointillismParams& GetPointillismParams() const {
        return pointillismParams_;
    }

    PosterizationParams& EditPosterizationParams() {
        return posterizationParams_;
    }
    const PosterizationParams& GetPosterizationParams() const {
        return posterizationParams_;
    }

    NightVisionParams& EditNightVisionParams() {
        return nightVisionParams_;
    }
    const NightVisionParams& GetNightVisionParams() const {
        return nightVisionParams_;
    }

    KaleidoscopeParams& EditKaleidoscopeParams() {
        return kaleidoscopeParams_;
    }
    const KaleidoscopeParams& GetKaleidoscopeParams() const {
        return kaleidoscopeParams_;
    }

    ChromaticAberrationParams& EditChromaticAberrationParams() {
        return chromaticAberrationParams_;
    }
    const ChromaticAberrationParams& GetChromaticAberrationParams() const {
        return chromaticAberrationParams_;
    }

    DisplacementMapParams& EditDisplacementMapParams() {
        return displacementMapParams_;
    }
    const DisplacementMapParams& GetDisplacementMapParams() const {
        return displacementMapParams_;
    }

    DirectionalBlurParams& EditDirectionalBlurParams() {
        return directionalBlurParams_;
    }
    const DirectionalBlurParams& GetDirectionalBlurParams() const {
        return directionalBlurParams_;
    }

    HalftoneParams& EditHalftoneParams() {
        return halftoneParams_;
    }
    const HalftoneParams& GetHalftoneParams() const {
        return halftoneParams_;
    }

    DepthOfFieldParams& EditDepthOfFieldParams() {
        return dofParams_;
    }
    const DepthOfFieldParams& GetDepthOfFieldParams() const {
        return dofParams_;
    }

    SmoothingParams& EditSmoothingParams() {
        return smoothingParams_;
    }
    const SmoothingParams& GetSmoothingParams() const {
        return smoothingParams_;
    }

    GaussianParams& EditGaussianParams() {
        return gaussianParams_;
    }
    const GaussianParams& GetGaussianParams() const {
        return gaussianParams_;
    }

    GravityDistortionParams& EditGravityDistortionParams() {
        return gravityDistortionParams_;
    }
    const GravityDistortionParams& GetGravityDistortionParams() const {
        return gravityDistortionParams_;
    }

    BlackHoleSupernovaParams& EditBlackHoleSupernovaParams() {
        return blackHoleSupernovaParams_;
    }
    const BlackHoleSupernovaParams& GetBlackHoleSupernovaParams() const {
        return blackHoleSupernovaParams_;
    }

    BandeDessineeOutlineParams& EditBandeDessineeOutlineParams() {
        return bdOutlineParams_;
    }
    const BandeDessineeOutlineParams& GetBandeDessineeOutlineParams() const {
        return bdOutlineParams_;
    }

    LightningCataclysmParams& EditLightningCataclysmParams() {
        return lightningCataclysmParams_;
    }
    const LightningCataclysmParams& GetLightningCataclysmParams() const {
        return lightningCataclysmParams_;
    }

    // MultiPass/voidエフェクト用ダミースタブ（SSOTマクロ自動展開時の完全な構文合法性を保証）
    struct DummyParam {
        template <typename T> DummyParam& operator=(const T&) {
            return *this;
        }
    };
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
