#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include <memory>
#include <string>

namespace Irufemi {
class SplineComponent;
}
class Line3DBatch;

/**
 * @class SplineFollowerComponent
 * @brief 指定されたスプラインレール上を移動し、自身のTransformを更新するコンポーネント
 */
class SplineFollowerComponent : public Irufemi::Component {
public:
    SplineFollowerComponent() = default;
    ~SplineFollowerComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;
    void OnRegisterProperties() override;
    std::string GetComponentName() const override {
        return "SplineFollowerComponent";
    }

    float GetCurrentDistance() const {
        return currentDistance_;
    }
    Irufemi::SplineComponent* GetCachedPath() const {
        return cachedPath_;
    }
    uint64_t GetTargetPathID() const {
        return targetPathID_;
    }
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

    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

private:
    /// @brief 指定距離の水平曲率から目標ロール角（ラジアン）を算出する
    float ComputeTargetBankRoll(float dist) const;

    /// @brief 指定距離へ位置・姿勢を更新する（immediate == true でロール補間を即時反映）
    void UpdatePoseAtDistance(float dist, float dt, bool immediate);

    float currentDistance_ = 0.0f;                   ///< ルート（軌道）上の進み具合 (m)
    float speed_ = 10.0f;                            ///< 自動前進するスピード (m/s)
    float speedMultiplier_ = 1.0f;                   ///< 演出用の一時的スピード倍率（標準: 1.0）
    bool isLooping_ = false;                         ///< 終端到達時に始点へループするか
    bool enableCurveBanking_ = true;                 ///< カーブ曲率に応じたロール（Banking on Curve）を有効にするか
    float bankingStrength_ = 4.0f;                   ///< 水平曲率に対するロール倍率
    float maxBankAngleDeg_ = 20.0f;                  ///< 最大バンク角（度・カメラ酔い防止クランプ）
    float bankingSmoothSpeed_ = 6.0f;                ///< バンク角の指数平滑化追従速度
    float currentBankRoll_ = 0.0f;                   ///< 現在のロール角 (rad)
    uint64_t targetPathID_ = 0;                      ///< 追従対象のオブジェクトID
    Irufemi::SplineComponent* cachedPath_ = nullptr; ///< キャッシュされた対象のパス
};
