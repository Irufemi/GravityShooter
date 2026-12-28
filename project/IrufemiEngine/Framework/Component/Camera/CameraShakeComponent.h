#pragma once

#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector3.h"
#include <vector>

namespace Irufemi {

class CameraComponent;
class PerlinNoise;

/**
 * @brief カメラシェイクの再生イベント情報
 */
struct ShakeEvent {
    float maxIntensity = 0.0f;                                  ///< 最大位置振幅
    float maxRotationIntensity = 0.0f;                          ///< 最大回転振幅 (rad)
    float duration = 0.0f;                                      ///< 継続時間（秒）
    float currentTime = 0.0f;                                   ///< 経過時間（秒）
    float frequency = 10.0f;                                    ///< 揺れの周波数
    Irufemi::Vector3 axisIntensity{1.0f, 1.0f, 0.5f};           ///< 位置軸ごとの揺れ比率
    Irufemi::Vector3 rotationAxisIntensity{0.35f, 0.35f, 1.0f}; ///< 回転軸ごとの揺れ比率 (Pitch/Yaw/Roll、Zロール主体)
    unsigned int seed = 0;                                      ///< ノイズシード値
};

/**
 * @class CameraShakeComponent
 * @brief 多重加算・パーリンノイズ・イージング減衰を用いたカメラシェイクコンポーネント
 */
class CameraShakeComponent : public Component {
public:
    CameraShakeComponent();
    ~CameraShakeComponent() override;

    /// @brief コンポーネントの初期化処理を行う
    void Initialize() override;
    /// @brief 生成時の初期セットアップ（CameraComponent 取得等）を行う
    void OnAwake() override;
    /// @brief 毎フレームのシェイク更新処理を行う
    void Update() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "CameraShakeComponent";
    }

    /**
     * @brief カメラシェイクを再生します
     * @param intensity 揺れの強さ (位置振幅)
     * @param durationFrames 揺れの長さ (フレーム数。内部で秒に変換)
     * @param frequency 揺れの速さ (周波数)
     * @param rotationIntensity 回転シェイク振幅 (rad)。負値指定時は intensity * defaultRotationRatio_ を自動適用
     */
    void PlayShake(float intensity, int32_t durationFrames, float frequency = 10.0f, float rotationIntensity = -1.0f);

    /**
     * @brief カメラシェイクを再生します (秒指定)
     * @param intensity 揺れの強さ (位置振幅)
     * @param durationSeconds 揺れの長さ (秒)
     * @param frequency 揺れの速さ (周波数)
     * @param rotationIntensity 回転シェイク振幅 (rad)。負値指定時は intensity * defaultRotationRatio_ を自動適用
     */
    void PlayShakeSeconds(float intensity, float durationSeconds, float frequency = 10.0f,
                          float rotationIntensity = -1.0f);

    /**
     * @brief 現在シェイクが再生中かどうかを判定する
     * @return 再生中ならtrue
     */
    bool IsPlaying() const {
        return !activeShakes_.empty();
    }

protected:
    /// @brief インスペクター編集用プロパティを登録する
    void OnRegisterProperties() override;

private:
    std::vector<ShakeEvent> activeShakes_;
    CameraComponent* cameraComp_ = nullptr;
    std::shared_ptr<Irufemi::PerlinNoise> perlinNoise_;

    float globalIntensityMultiplier_ = 1.0f;
    float globalRotationIntensityMultiplier_ = 1.0f; ///< 回転シェイク全体倍率
    float defaultRotationRatio_ = 0.025f;            ///< 位置振幅に対する自動回転シェイク比率 (rad / unit)
};

} // namespace Irufemi
