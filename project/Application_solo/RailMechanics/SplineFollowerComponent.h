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

    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

private:
    float currentDistance_ = 0.0f;                   ///< ルート（軌道）上の進み具合 (m)
    float speed_ = 10.0f;                            ///< 自動前進するスピード (m/s)
    float speedMultiplier_ = 1.0f;                   ///< 演出用の一時的スピード倍率（標準: 1.0）
    bool isLooping_ = false;                         ///< 終端到達時に始点へループするか
    uint64_t targetPathID_ = 0;                      ///< 追従対象のオブジェクトID
    Irufemi::SplineComponent* cachedPath_ = nullptr; ///< キャッシュされた対象のパス
};
