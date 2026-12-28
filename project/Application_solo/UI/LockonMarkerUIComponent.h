#pragma once
#include "Framework/Component/Component.h"
#include "Renderer/Object/2D/SpriteBatch/SpriteBatch.h"
#include "Core/Math/Vector2.h"
#include <memory>
#include <vector>
#include <string>
#include <unordered_map>
#include <cstdint>

namespace Irufemi {
class GameObject;
}

/**
 * @struct LockonMarkerState
 * @brief 個々のロックオンマーカーの追従対象とスケールアニメーション状態
 */
struct LockonMarkerState {
    std::weak_ptr<Irufemi::GameObject> target;
    float currentScale = 2.0f; ///< 初期は大きく（シュッと縮小させるため）
    float targetScale = 1.0f;  ///< 最終的なスケール（距離に依存）
    float animationT = 0.0f;   ///< イージング用タイマー (0.0 ～ 1.0)
};

/**
 * @class LockonMarkerUIComponent
 * @brief ロックオンマーカーのUI描画およびアニメーションを管理するコンポーネント
 */
class LockonMarkerUIComponent : public Irufemi::Component,
                                public std::enable_shared_from_this<LockonMarkerUIComponent> {
public:
    /// @brief コンストラクタ・デストラクタ
    LockonMarkerUIComponent() = default;
    ~LockonMarkerUIComponent() override = default;

    /// @brief マーカー描画用SpriteBatchを初期化する
    void Initialize() override;
    /// @brief 毎フレームの各マーカーのスクリーン投影・スケールアニメーション・バッチ描画を更新する
    void Update() override;

    /**
     * @brief 確定ロックオン対象とホバー中ターゲットを分離して同期する
     * @param confirmedTargets 手動マーキングで確定済みのターゲットリスト（重複可）
     * @param hoverTarget 現在照準がホバーしている未確定ターゲット（任意）
     */
    void SyncTargets(const std::vector<std::shared_ptr<Irufemi::GameObject>>& confirmedTargets,
                     const std::shared_ptr<Irufemi::GameObject>& hoverTarget = nullptr);
    /// @brief 表示する最大ロックオン数を設定する
    /// @param count 最大ロックオン数
    void SetMaxLockonCount(size_t count) {
        maxLockonCount_ = count;
    }

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "LockonMarkerUIComponent";
    }

private:
    size_t maxLockonCount_ = 1;
    std::vector<LockonMarkerState> activeMarkers_;
    std::weak_ptr<Irufemi::GameObject> hoverTarget_; ///< 照準ホバー中（未確定）のターゲット
    std::unique_ptr<Irufemi::SpriteBatch> markerBatch_;

    // ゼロアロケーション用のキャッシュコンテナ
    std::vector<LockonMarkerState> nextMarkersCache_;
    std::unordered_map<uint64_t, int32_t> targetCountsCache_;
    std::unordered_map<uint64_t, int32_t> drawCountsCache_;
};
