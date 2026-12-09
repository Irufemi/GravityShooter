#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Math/Vector3.h"
#include <string>
#include <memory>

namespace Irufemi {
class GameObject;
}
class SplineFollowerComponent;
namespace Irufemi {
class SplineComponent;
}

/**
 * @brief レール上の指定ターゲット（Player等）から、一定の距離（Zオフセット）を保って追従するコンポーネント。
 *        ボスなどがプレイヤーの前方を一定距離保ったまま並走・逃走する挙動を実現する。
 */
class RailRelativeFollowerComponent : public Irufemi::Component {
public:
    RailRelativeFollowerComponent() = default;
    ~RailRelativeFollowerComponent() override = default;

    void Initialize() override;
    void Start() override;
    void Update() override;

    void OnRegisterProperties() override;
    std::string GetComponentName() const override {
        return "RailRelativeFollowerComponent";
    }

    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

    float GetDistanceOffset() const {
        return distanceOffset_;
    }
    void SetDistanceOffset(float offset) {
        distanceOffset_ = offset;
    }

    const Irufemi::Vector3& GetLocalOffset() const {
        return localOffset_;
    }
    void SetLocalOffset(const Irufemi::Vector3& offset) {
        localOffset_ = offset;
    }
    void SetLocalOffsetY(float offsetY) {
        localOffset_.y = offsetY;
    }

    static constexpr int32_t kSearchRetryInterval = 30;        ///< ターゲット検索リトライ間隔 (フレーム数)
    static constexpr float kDefaultDistanceOffset = 80.0f; ///< ターゲット前方の基準オフセット距離 (m)

private:
    uint64_t targetObjectID_ = 0;                       ///< 追従する基準となるターゲットのオブジェクトID
    float distanceOffset_ = kDefaultDistanceOffset;     ///< ターゲットからどれだけ前方に離れるか (m)
    Irufemi::Vector3 localOffset_ = {0.0f, 0.0f, 0.0f}; ///< レール中心からのXYローカルオフセット

    std::weak_ptr<Irufemi::GameObject> targetObject_;
    SplineFollowerComponent* targetFollower_ = nullptr;
    Irufemi::SplineComponent* cachedPath_ = nullptr; ///< ターゲットが乗っているレール（スプライン）
    int32_t retryCounter_ = 0;                           ///< シーン検索リトライ用カウンター
};
