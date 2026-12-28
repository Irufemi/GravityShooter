#pragma once

#include "Renderer/PostProcess/PostProcessManager.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector4.h"
#include <vector>
#include <memory>
#include <optional>

namespace Irufemi {

/**
 * @class ITransitionDriver
 * @brief シーン遷移演出の個別エフェクト制御を担当する戦略インターフェース (Strategy Pattern)
 */
class ITransitionDriver {
public:
    virtual ~ITransitionDriver() = default;

    /// @brief 遷移演出の開始時にポストプロセスモードを有効化する
    /// @param[in] ppm ポストプロセスマネージャ
    /// @param[in,out] activeModes 有効化したモードの追跡リスト
    virtual void OnStart(PostProcessManager* ppm, std::vector<PostProcessMode>& activeModes) = 0;
    /// @brief 遷移進行度 factor に応じてポストプロセス演出を更新する
    /// @param[in] ppm ポストプロセスマネージャ
    /// @param[in] factor 遷移進行度 (0.0f〜1.0f)
    virtual void OnUpdate(PostProcessManager* ppm, float factor) = 0;
};

/**
 * @class FadeTransitionDriver
 * @brief フェード遷移ドライバ
 */
class FadeTransitionDriver : public ITransitionDriver {
public:
    /// @brief フェード遷移演出の開始・更新処理を実行する
    void OnStart(PostProcessManager* ppm, std::vector<PostProcessMode>& activeModes) override;
    void OnUpdate(PostProcessManager* ppm, float factor) override;
};

/**
 * @class DissolveTransitionDriver
 * @brief ディゾルブ遷移ドライバ
 */
class DissolveTransitionDriver : public ITransitionDriver {
public:
    /// @brief ディゾルブ遷移演出の開始・更新処理を実行する
    void OnStart(PostProcessManager* ppm, std::vector<PostProcessMode>& activeModes) override;
    void OnUpdate(PostProcessManager* ppm, float factor) override;
};

/**
 * @class SlideTransitionDriver
 * @brief スライド遷移ドライバ
 */
class SlideTransitionDriver : public ITransitionDriver {
public:
    /// @brief スライド遷移演出の開始・更新処理を実行する
    void OnStart(PostProcessManager* ppm, std::vector<PostProcessMode>& activeModes) override;
    void OnUpdate(PostProcessManager* ppm, float factor) override;
};

/**
 * @class RadialBlurTransitionDriver
 * @brief 放射状ブラー遷移ドライバ（黒 / 白 両対応）
 */
class RadialBlurTransitionDriver : public ITransitionDriver {
public:
    explicit RadialBlurTransitionDriver(bool isWhite = false,
                                        const std::optional<Irufemi::Vector4>& customColor = std::nullopt)
        : isWhite_(isWhite), customColor_(customColor) {}

    /// @brief フェード先カスタムカラーを設定する
    /// @param[in] color カスタムカラー（std::nullopt で既定色）
    void SetCustomColor(const std::optional<Irufemi::Vector4>& color) {
        customColor_ = color;
    }

    /// @brief 放射状ブラー遷移演出の開始・更新処理を実行する
    void OnStart(PostProcessManager* ppm, std::vector<PostProcessMode>& activeModes) override;
    void OnUpdate(PostProcessManager* ppm, float factor) override;

private:
    bool isWhite_ = false;
    std::optional<Irufemi::Vector4> customColor_;
};

/**
 * @class GravitySingularityTransitionDriver
 * @brief 重力特異点跳躍（Gravity Singularity）遷移ドライバ
 * @details 空間歪み（RadialBlur）、重力赤方偏移（ChromaticAberration）、事象の地平線（Fade）、
 *          および 2D GPGPU 流体シミュレーション（FluidSimulation2D）の重力渦インパルスを統合制御します。
 */
class GravitySingularityTransitionDriver : public ITransitionDriver {
public:
    explicit GravitySingularityTransitionDriver(const std::optional<Irufemi::Vector4>& customColor = std::nullopt)
        : customColor_(customColor) {}

    /// @brief フェード先カスタムカラーを設定する
    /// @param[in] color カスタムカラー（std::nullopt で既定色）
    void SetCustomColor(const std::optional<Irufemi::Vector4>& color) {
        customColor_ = color;
    }

    /**
     * @brief 重力特異点の中心座標（正規化スクリーンUV）を設定する
     * @param[in] center 中心座標（デフォルト {0.5f, 0.5f}）
     */
    void SetSingularityCenter(const Irufemi::Vector2& center) {
        singularityCenter_ = center;
    }

    /// @brief 重力特異点遷移演出の開始・更新処理を実行する
    void OnStart(PostProcessManager* ppm, std::vector<PostProcessMode>& activeModes) override;
    void OnUpdate(PostProcessManager* ppm, float factor) override;

private:
    std::optional<Irufemi::Vector4> customColor_;
    Irufemi::Vector2 singularityCenter_{0.5f, 0.5f};
};

} // namespace Irufemi
