#pragma once

#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector3.h"

namespace Irufemi {

/**
 * @class FogComponent
 * @brief シーンの大気・距離フォグを制御するコンポーネント
 */
class FogComponent : public Component {
public:
    FogComponent() = default;
    ~FogComponent() override = default;

    /// @brief 開始時にエンジンへフォグ設定を反映する
    void Start() override;
    /// @brief 毎フレーム更新処理（変更時にエンジンへ同期）
    void Update() override;
    /// @brief 無効化時にフォグ設定を解除する
    void OnDisable() override;
    /// @brief 破棄時にフォグ設定を解除する
    void OnDestroy() override;
    /// @brief インスペクター編集用プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief エディットモード中に Update を実行するかどうかを返す
    /// @return 実行可能なら true
    bool CanUpdateInEditMode() const override {
        return true;
    }

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "FogComponent";
    }

    /// @brief コンポーネントのクローンを作成する
    /// @return 複製されたコンポーネント
    std::shared_ptr<Component> Clone() override;

    /// @brief フォグ設定を JSON へシリアライズする
    /// @return シリアライズされた JSON
    nlohmann::json Serialize() override;
    /// @brief JSON からフォグ設定をデシリアライズする
    /// @param[in] j 読み込む JSON データ
    void Deserialize(const nlohmann::json& j) override;

    // ゲッター・セッター
    /// @brief フォグ色を取得・設定する
    const Irufemi::Vector3& GetFogColor() const {
        return fogColor_;
    }
    void SetFogColor(const Irufemi::Vector3& color) {
        fogColor_ = color;
        isDirty_ = true;
    }

    /// @brief フォグ開始距離を取得・設定する
    float GetFogStart() const {
        return fogStart_;
    }
    void SetFogStart(float start) {
        fogStart_ = start;
        isDirty_ = true;
    }

    /// @brief フォグ終了距離を取得・設定する
    float GetFogEnd() const {
        return fogEnd_;
    }
    void SetFogEnd(float end) {
        fogEnd_ = end;
        isDirty_ = true;
    }

    /// @brief フォグ密度を取得・設定する
    float GetFogDensity() const {
        return fogDensity_;
    }
    void SetFogDensity(float density) {
        fogDensity_ = density;
        isDirty_ = true;
    }

    /// @brief フォグ種別（Linear / Exponential）を取得・設定する
    int32_t GetFogType() const {
        return fogType_;
    }
    void SetFogType(int32_t type) {
        fogType_ = type;
        isDirty_ = true;
    }

    /// @brief フォグの有効/無効を取得・設定する
    bool IsFogEnabled() const {
        return enabled_;
    }
    void SetFogEnabled(bool enabled) {
        enabled_ = enabled;
        isDirty_ = true;
    }

private:
    /// @brief 現在のフォグパラメータをエンジン側へ同期する
    void SyncToEngine();

private:
    Irufemi::Vector3 fogColor_ = {0.65f, 0.70f, 0.85f}; ///< フォグ色 (淡いラベンダーブルー)
    float fogStart_ = 200.0f;                           ///< 開始距離 (m)
    float fogEnd_ = 2000.0f;                            ///< 終了距離 (m)
    float fogDensity_ = 1.0f;                           ///< 密度
    int32_t fogType_ = 0;                               ///< 0: Linear, 1: Exponential
    bool enabled_ = true;                               ///< 有効/無効フラグ
    bool isDirty_ = true;                               ///< エンジン同期フラグ
};

} // namespace Irufemi
