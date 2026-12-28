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
    /// @brief コンストラクタ・デストラクタ
    RailRelativeFollowerComponent() = default;
    ~RailRelativeFollowerComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時に追従対象ターゲットの参照を解決する
    void Start() override;
    /// @brief ターゲットの進行距離とオフセットに基づき自身の位置・姿勢を更新する
    void Update() override;

    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "RailRelativeFollowerComponent";
    }

    /// @brief オブジェクトID再割り当て時に追従対象IDを更新する
    /// @param idMap 旧IDから新IDへの対応マップ
    void OnIDRemapped(const std::unordered_map<uint64_t, uint64_t>& idMap) override;

    /// @brief ターゲット前方との距離オフセット（m）を取得・設定する
    float GetDistanceOffset() const {
        return distanceOffset_;
    }
    void SetDistanceOffset(float offset) {
        distanceOffset_ = offset;
    }

    /// @brief レール中心からのローカルオフセットを取得・設定する
    const Irufemi::Vector3& GetLocalOffset() const {
        return localOffset_;
    }
    void SetLocalOffset(const Irufemi::Vector3& offset) {
        localOffset_ = offset;
    }
    void SetLocalOffsetY(float offsetY) {
        localOffset_.y = offsetY;
    }

    static constexpr int32_t kSearchRetryInterval = 30;    ///< ターゲット検索リトライ間隔 (フレーム数)
    static constexpr float kDefaultDistanceOffset = 80.0f; ///< ターゲット前方の基準オフセット距離 (m)

private:
    uint64_t targetObjectID_ = 0;                       ///< 追従する基準となるターゲットのオブジェクトID
    float distanceOffset_ = kDefaultDistanceOffset;     ///< ターゲットからどれだけ前方に離れるか (m)
    Irufemi::Vector3 localOffset_ = {0.0f, 0.0f, 0.0f}; ///< レール中心からのXYローカルオフセット

    std::weak_ptr<Irufemi::GameObject> targetObject_;
    SplineFollowerComponent* targetFollower_ = nullptr;
    Irufemi::SplineComponent* cachedPath_ = nullptr; ///< ターゲットが乗っているレール（スプライン）
    int32_t retryCounter_ = 0;                       ///< シーン検索リトライ用カウンター
};
