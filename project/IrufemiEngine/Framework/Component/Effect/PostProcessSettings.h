#pragma once
#include <memory>
#include <string>
#include "Core/Utility/JsonUtility.h"
#include "Renderer/PostProcess/PostProcessManager.h"

namespace Irufemi {

/**
 * @struct IPostProcessSettings
 * @brief ポストプロセスエフェクト設定のシリアライズ・適用を抽象化する基底インターフェース
 */
struct IPostProcessSettings {
    virtual ~IPostProcessSettings() = default;

    /// @brief エフェクトの識別子（PostProcessMode）を取得する
    /// @return 対応するポストプロセスモード
    virtual PostProcessMode GetMode() const = 0;

    /// @brief UI 用の表示名を取得する
    /// @return 表示名文字列
    virtual const char* GetName() const = 0;

    /// @brief PostProcessManager へ設定を適用する
    /// @param[in] manager 適用先の PostProcessManager
    virtual void ApplyToManager(class PostProcessManager* manager) = 0;

    /// @brief 設定を JSON へシリアライズ／JSON からデシリアライズする
    virtual void Serialize(nlohmann::json& j) const = 0;
    virtual void Deserialize(const nlohmann::json& j) = 0;

    /// @brief 設定のクローンを作成する
    /// @return 複製された設定インスタンス
    virtual std::shared_ptr<IPostProcessSettings> Clone() const = 0;

    bool enabled = true;
};

// ---------------------------------------------------------
// Bloom Settings
// ---------------------------------------------------------
struct BloomSettings : public IPostProcessSettings {
    /// @brief モード識別子と UI 表示名を取得する
    PostProcessMode GetMode() const override {
        return PostProcessMode::Bloom;
    }
    const char* GetName() const override {
        return "Bloom";
    }

    /// @brief PostProcessManager への適用・JSON シリアライズ・デシリアライズ・クローンを行う
    void ApplyToManager(PostProcessManager* manager) override;
    void Serialize(nlohmann::json& j) const override;
    void Deserialize(const nlohmann::json& j) override;
    std::shared_ptr<IPostProcessSettings> Clone() const override;

    float intensity = 1.8f;
    float threshold = 0.6f;
    float sigma = 4.0f;
};

// ---------------------------------------------------------
// Color Grading Settings (ToneMapping + HSV)
// ---------------------------------------------------------
struct ColorGradingSettings : public IPostProcessSettings {
    /// @brief モード識別子（代表として ToneMapping）と UI 表示名を取得する
    PostProcessMode GetMode() const override {
        return PostProcessMode::ToneMapping;
    }
    const char* GetName() const override {
        return "Color Grading";
    }

    /// @brief PostProcessManager への適用・JSON シリアライズ・デシリアライズ・クローンを行う
    void ApplyToManager(PostProcessManager* manager) override;
    void Serialize(nlohmann::json& j) const override;
    void Deserialize(const nlohmann::json& j) override;
    std::shared_ptr<IPostProcessSettings> Clone() const override;

    float exposure = 1.0f;
    float hue = 0.0f;
    float saturation = 0.0f;
    float value = 0.0f;
};

// ---------------------------------------------------------
// Vignette Settings
// ---------------------------------------------------------
struct VignetteSettings : public IPostProcessSettings {
    /// @brief モード識別子と UI 表示名を取得する
    PostProcessMode GetMode() const override {
        return PostProcessMode::Vignette;
    }
    const char* GetName() const override {
        return "Vignette";
    }

    /// @brief PostProcessManager への適用・JSON シリアライズ・デシリアライズ・クローンを行う
    void ApplyToManager(PostProcessManager* manager) override;
    void Serialize(nlohmann::json& j) const override;
    void Deserialize(const nlohmann::json& j) override;
    std::shared_ptr<IPostProcessSettings> Clone() const override;

    float radius = 0.8f;
    float softness = 0.5f;
};

// ---------------------------------------------------------
// Outline Settings
// ---------------------------------------------------------
/**
 * @brief アウトライン描画設定構造体
 */
struct OutlineSettings : public IPostProcessSettings {
    /// @brief モード識別子と UI 表示名を取得する
    PostProcessMode GetMode() const override {
        return PostProcessMode::DepthBasedOutline;
    }
    const char* GetName() const override {
        return "Outline";
    }

    /// @brief PostProcessManager への適用・JSON シリアライズ・デシリアライズ・クローンを行う
    void ApplyToManager(PostProcessManager* manager) override;
    void Serialize(nlohmann::json& j) const override;
    void Deserialize(const nlohmann::json& j) override;
    std::shared_ptr<IPostProcessSettings> Clone() const override;

    float intensity = 6.0f;    ///< アウトライン強度
    int32_t maskMaxRadius = 5; ///< マスクベースアウトラインの最大探索半径
};

// ---------------------------------------------------------
// Bande Dessinee Outline Settings
// ---------------------------------------------------------
/**
 * @brief バンド・デシネ調 スタイライズド・アウトライン描画設定構造体
 */
struct BandeDessineeOutlineSettings : public IPostProcessSettings {
    /// @brief モード識別子と UI 表示名を取得する
    PostProcessMode GetMode() const override {
        return PostProcessMode::BandeDessineeOutline;
    }
    const char* GetName() const override {
        return "BandeDessineeOutline";
    }

    /// @brief PostProcessManager への適用・JSON シリアライズ・デシリアライズ・クローンを行う
    void ApplyToManager(PostProcessManager* manager) override;
    void Serialize(nlohmann::json& j) const override;
    void Deserialize(const nlohmann::json& j) override;
    std::shared_ptr<IPostProcessSettings> Clone() const override;

    Irufemi::Vector4 inkColor = {0.08f, 0.08f, 0.12f, 1.0f}; ///< インク色 (Charcoal Navy)
    float intensity = 1.2f;                                  ///< 全体感度
    float depthWeight = 0.8f;                                ///< 深度主線の重み
    float normalWeight = 0.8f;                               ///< 法線内部ペン画の重み
    float distanceFadeStart = 20.0f;                         ///< 距離減衰開始
    float distanceFadeEnd = 120.0f;                          ///< 距離減衰終了
};

// ---------------------------------------------------------
// Factory
// ---------------------------------------------------------
class PostProcessSettingsFactory {
public:
    /// @brief ポストプロセスモードまたは型名から対応する設定インスタンスを生成する
    /// @return 生成された設定インスタンス（未対応時は nullptr）
    static std::shared_ptr<IPostProcessSettings> Create(PostProcessMode mode);
    static std::shared_ptr<IPostProcessSettings> Create(const std::string& typeName);
};

} // namespace Irufemi
