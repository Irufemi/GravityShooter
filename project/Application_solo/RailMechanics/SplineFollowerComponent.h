#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include <algorithm>
#include <memory>
#include <string>

namespace Irufemi {
class SplineComponent;
}

/**
 * @class SplineFollowerComponent
 * @brief 指定されたスプラインレール上を移動し、自身のTransformを更新するコンポーネント
 */
class SplineFollowerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    SplineFollowerComponent() = default;
    ~SplineFollowerComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時に追従対象スプラインを解決し初期位置へ配置する
    void Start() override;
    /// @brief 毎フレーム進行距離を進め、スプライン上の位置と姿勢を更新する
    void Update() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "SplineFollowerComponent";
    }

    /// @brief スプライン上の現在の進行距離（m）を取得する
    float GetCurrentDistance() const {
        return currentDistance_;
    }
    /// @brief キャッシュ済みの追従対象スプラインコンポーネントを取得する
    /// @return スプラインコンポーネントのポインタ（未取得時は nullptr）
    Irufemi::SplineComponent* GetCachedPath() const;
    /// @brief 追従対象スプラインのオブジェクトIDを取得する
    uint64_t GetTargetPathID() const {
        return targetPathID_;
    }
    /// @brief 基本前進速度（m/s）を取得する
    float GetSpeed() const {
        return speed_;
    }

    /**
     * @brief 一時的な進行速度の倍率を取得します。
     * @return float 速度倍率（標準: 1.0）
     */
    float GetSpeedMultiplier() const {
        return speedMultiplier_;
    }

    /**
     * @brief 一時的な進行速度の倍率を設定します（演出用ブースト・スロー用）。
     * @param[in] mult 速度倍率
     */
    void SetSpeedMultiplier(float mult) {
        speedMultiplier_ = (std::max)(0.0f, mult);
    }

    /**
     * @brief 指定した進行距離に即時スナップし、Transformの座標と回転を更新します。
     * @param dist スプライン上の距離 (m)
     */
    void SnapToDistance(float dist);

    /**
     * @brief レール終端到達時のループ周回を有効/無効にする（チュートリアル練習用）
     */
    void SetLooping(bool looping) {
        isLooping_ = looping;
    }

    /**
     * @brief ループ周回が有効かどうかを取得する
     */
    bool IsLooping() const {
        return isLooping_;
    }

    /**
     * @brief カーブ時の自動ロール（Banking on Curve）を有効/無効にする
     * @param[in] enabled 有効にする場合は true
     */
    void SetCurveBankingEnabled(bool enabled) {
        enableCurveBanking_ = enabled;
    }

    /**
     * @brief カーブ時の自動ロール（Banking on Curve）が有効かどうかを取得する
     * @return 有効なら true
     */
    bool IsCurveBankingEnabled() const {
        return enableCurveBanking_;
    }

    /**
     * @brief 現在のカーブ・ロール角（ラジアン）を取得する
     * @return 現在のZ軸ロール角 (rad)
     */
    float GetCurrentBankAngle() const {
        return currentBankRoll_;
    }

    /**
     * @brief 接線回転（Pitch / Yaw）のスムージング追従を有効/無効にする
     * @param[in] enabled 有効にする場合は true
     */
    void SetRotationSmoothingEnabled(bool enabled) {
        enableRotationSmoothing_ = enabled;
    }

    /**
     * @brief 接線回転（Pitch / Yaw）のスムージング追従が有効かどうかを取得する
     * @return 有効なら true
     */
    bool IsRotationSmoothingEnabled() const {
        return enableRotationSmoothing_;
    }

    /**
     * @brief 接線回転（Pitch / Yaw）のスムージング追従速度を設定する
     * @param[in] speed 指数平滑化の追従速度（大きいほど機敏）
     */
    void SetRotationSmoothSpeed(float speed) {
        rotationSmoothSpeed_ = (std::max)(0.0f, speed);
    }

    /**
     * @brief 接線回転（Pitch / Yaw）のスムージング追従速度を取得する
     * @return 追従速度
     */
    float GetRotationSmoothSpeed() const {
        return rotationSmoothSpeed_;
    }

    /// @brief オブジェクトID再割り当て時に追従対象スプラインIDを更新する
    /// @param idMap 旧IDから新IDへの対応マップ
    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

private:
    /// @brief 指定距離の水平曲率から目標ロール角（ラジアン）を算出する
    float ComputeTargetBankRoll(float dist) const;

    /// @brief 指定距離へ位置・姿勢を更新する（immediate == true でロール補間を即時反映）
    void UpdatePoseAtDistance(float dist, float dt, bool immediate);

    float currentDistance_ = 0.0f;                     ///< ルート（軌道）上の進み具合 (m)
    float speed_ = 10.0f;                              ///< 自動前進するスピード (m/s)
    float speedMultiplier_ = 1.0f;                     ///< 演出用の一時的スピード倍率（標準: 1.0）
    bool isLooping_ = false;                           ///< 終端到達時に始点へループするか
    bool enableCurveBanking_ = true;                   ///< カーブ曲率に応じたロール（Banking on Curve）を有効にするか
    float bankingStrength_ = 4.0f;                     ///< 水平曲率に対するロール倍率
    float maxBankAngleDeg_ = 20.0f;                    ///< 最大バンク角（度・カメラ酔い防止クランプ）
    float bankingSmoothSpeed_ = 6.0f;                  ///< バンク角の指数平滑化追従速度
    float currentBankRoll_ = 0.0f;                     ///< 現在のロール角 (rad)
    bool enableRotationSmoothing_ = false;             ///< 接線方向（Pitch/Yaw）の回転スムージングを有効にするか
    float rotationSmoothSpeed_ = 12.0f;                ///< 回転スムージングの指数平滑化追従速度
    float currentPitch_ = 0.0f;                        ///< 現在のピッチ角 (rad)
    float currentYaw_ = 0.0f;                          ///< 現在のヨー角 (rad)
    uint64_t targetPathID_ = 0;                        ///< 追従対象のオブジェクトID
    std::weak_ptr<Irufemi::GameObject> cachedPathObj_; ///< 追従対象スプラインの GameObject 弱参照
};
