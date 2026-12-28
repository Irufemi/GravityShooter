#pragma once

#include "Renderer/PostProcess/PostProcessManager.h"
#include <memory>
#include "Core/Utility/JsonUtility.h"

namespace Irufemi {

/**
 * @class IScreenEffectDriver
 * @brief 個別ポストエフェクトのパラメータ管理・補間・シリアライズを担当する戦略インターフェース (Strategy Pattern)
 */
class IScreenEffectDriver {
public:
    virtual ~IScreenEffectDriver() = default;

    /// @brief 対応するポストプロセスモードを取得する
    /// @return ポストプロセスモード
    virtual PostProcessMode GetMode() const = 0;
    /// @brief 演出開始前のベースパラメータをキャッシュする
    /// @param[in] ppm 対象の PostProcessManager
    virtual void CacheBaseParams(PostProcessManager* ppm) = 0;
    /// @brief 補間係数 t に応じたエフェクトパラメータを適用する
    /// @param[in] ppm 対象の PostProcessManager
    /// @param[in] t 補間係数 (0.0f〜1.0f)
    virtual void ApplyInterpolation(PostProcessManager* ppm, float t) = 0;
    /// @brief キャッシュ済みのベースパラメータを復元する
    /// @param[in] ppm 対象の PostProcessManager
    virtual void RestoreBaseParams(PostProcessManager* ppm) = 0;
    /// @brief ドライバ設定を JSON へシリアライズ／JSON からデシリアライズする
    virtual nlohmann::json Serialize() const = 0;
    virtual void Deserialize(const nlohmann::json& j) = 0;
    /// @brief ドライバのクローンを作成する
    /// @return 複製されたドライバ
    virtual std::unique_ptr<IScreenEffectDriver> Clone() const = 0;
};

/**
 * @class GlitchEffectDriver
 * @brief グリッチエフェクト専用ドライバ
 */
class GlitchEffectDriver : public IScreenEffectDriver {
public:
    /// @brief IScreenEffectDriver インターフェース実装（モード取得・補間・復元・シリアライズ・複製）
    PostProcessMode GetMode() const override {
        return PostProcessMode::Glitch;
    }
    void CacheBaseParams(PostProcessManager* ppm) override;
    void ApplyInterpolation(PostProcessManager* ppm, float t) override;
    void RestoreBaseParams(PostProcessManager* ppm) override;
    nlohmann::json Serialize() const override;
    void Deserialize(const nlohmann::json& j) override;
    std::unique_ptr<IScreenEffectDriver> Clone() const override;

    /// @brief グリッチ目標パラメータを編集・取得・設定する
    PostProcessManager::GlitchParams& EditTargetParams() {
        return targetParams_;
    }
    const PostProcessManager::GlitchParams& GetTargetParams() const {
        return targetParams_;
    }
    void SetTargetParams(const PostProcessManager::GlitchParams& p) {
        targetParams_ = p;
    }

private:
    PostProcessManager::GlitchParams baseParams_{};
    PostProcessManager::GlitchParams targetParams_{};
};

/**
 * @class VignetteEffectDriver
 * @brief ビネットエフェクト専用ドライバ
 */
class VignetteEffectDriver : public IScreenEffectDriver {
public:
    /// @brief IScreenEffectDriver インターフェース実装（モード取得・補間・復元・シリアライズ・複製）
    PostProcessMode GetMode() const override {
        return PostProcessMode::Vignette;
    }
    void CacheBaseParams(PostProcessManager* ppm) override;
    void ApplyInterpolation(PostProcessManager* ppm, float t) override;
    void RestoreBaseParams(PostProcessManager* ppm) override;
    nlohmann::json Serialize() const override;
    void Deserialize(const nlohmann::json& j) override;
    std::unique_ptr<IScreenEffectDriver> Clone() const override;

    /// @brief ビネット目標パラメータを編集・取得・設定する
    PostProcessManager::VignetteParams& EditTargetParams() {
        return targetParams_;
    }
    const PostProcessManager::VignetteParams& GetTargetParams() const {
        return targetParams_;
    }
    void SetTargetParams(const PostProcessManager::VignetteParams& p) {
        targetParams_ = p;
    }

private:
    PostProcessManager::VignetteParams baseParams_{};
    PostProcessManager::VignetteParams targetParams_{};
};

/**
 * @class ChromaticAberrationEffectDriver
 * @brief 色収差エフェクト専用ドライバ
 */
class ChromaticAberrationEffectDriver : public IScreenEffectDriver {
public:
    /// @brief IScreenEffectDriver インターフェース実装（モード取得・補間・復元・シリアライズ・複製）
    PostProcessMode GetMode() const override {
        return PostProcessMode::ChromaticAberration;
    }
    void CacheBaseParams(PostProcessManager* ppm) override;
    void ApplyInterpolation(PostProcessManager* ppm, float t) override;
    void RestoreBaseParams(PostProcessManager* ppm) override;
    nlohmann::json Serialize() const override;
    void Deserialize(const nlohmann::json& j) override;
    std::unique_ptr<IScreenEffectDriver> Clone() const override;

    /// @brief 色収差目標パラメータを編集・取得・設定する
    PostProcessManager::ChromaticAberrationParams& EditTargetParams() {
        return targetParams_;
    }
    const PostProcessManager::ChromaticAberrationParams& GetTargetParams() const {
        return targetParams_;
    }
    void SetTargetParams(const PostProcessManager::ChromaticAberrationParams& p) {
        targetParams_ = p;
    }

private:
    PostProcessManager::ChromaticAberrationParams baseParams_{};
    PostProcessManager::ChromaticAberrationParams targetParams_{};
};

/**
 * @class RadialBlurEffectDriver
 * @brief 放射状ブラーエフェクト専用ドライバ
 */
class RadialBlurEffectDriver : public IScreenEffectDriver {
public:
    /// @brief IScreenEffectDriver インターフェース実装（モード取得・補間・復元・シリアライズ・複製）
    PostProcessMode GetMode() const override {
        return PostProcessMode::RadialBlur;
    }
    void CacheBaseParams(PostProcessManager* ppm) override;
    void ApplyInterpolation(PostProcessManager* ppm, float t) override;
    void RestoreBaseParams(PostProcessManager* ppm) override;
    nlohmann::json Serialize() const override;
    void Deserialize(const nlohmann::json& j) override;
    std::unique_ptr<IScreenEffectDriver> Clone() const override;

    /// @brief 放射状ブラー目標パラメータを編集・取得・設定する
    PostProcessManager::RadialBlurParams& EditTargetParams() {
        return targetParams_;
    }
    const PostProcessManager::RadialBlurParams& GetTargetParams() const {
        return targetParams_;
    }
    void SetTargetParams(const PostProcessManager::RadialBlurParams& p) {
        targetParams_ = p;
    }

private:
    PostProcessManager::RadialBlurParams baseParams_{};
    PostProcessManager::RadialBlurParams targetParams_{};
};

/**
 * @class ScreenEffectDriverFactory
 * @brief ドライバ生成ファクトリ (Factory Pattern)
 */
class ScreenEffectDriverFactory {
public:
    /// @brief ポストプロセスモードに対応するエフェクトドライバを生成する
    /// @param[in] mode ポストプロセスモード
    /// @return 生成されたドライバ（未対応モード時は nullptr）
    static std::unique_ptr<IScreenEffectDriver> CreateDriver(PostProcessMode mode);
};

} // namespace Irufemi
