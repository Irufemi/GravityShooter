#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Vector4.h"
#include "Player/TargetableComponent.h"
#include <vector>
#include <deque>
#include <memory>
#include <future>
#include <unordered_map>
#include <cstdint>
#include <functional>

#include "Physics/CollisionManager.h"

namespace Irufemi {
class GameObject;
}
class LockonMarkerUIComponent;

/**
 * @class PlayerTargetingComponent
 * @brief プレイヤーのマルチロックオン、手動マーキング、レイキャスト遮蔽判定を行うコンポーネント
 */
class PlayerTargetingComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    PlayerTargetingComponent() = default;
    ~PlayerTargetingComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief シーン開始時にロックオンマーカーUIの検索を行う
    void Start() override;
    /// @brief 毎フレームのホバーターゲット更新・非同期レイキャスト結果回収・アウトライン更新を行う
    void Update() override;
    /// @brief 破棄時に非同期タスクとアウトラインハイライトを解放する
    void OnDestroy() override;
    /// @brief インスペクター公開プロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "PlayerTargetingComponent";
    }

    /**
     * @brief 右クリック時に呼ばれる。スコアが最も高い敵をキューに追加する
     * @param maxLockOn ロックオンの最大上限数
     */
    void MarkTarget(size_t maxLockOn);

    /**
     * @brief 手動キャンセル(Rキー)などで呼ばれる。キューを全クリア
     * @param playCancelSE trueの場合、クリア対象が存在していた時にキャンセルSEを再生する
     */
    void ClearTargets(bool playCancelSE = false);

    /**
     * @brief 指定したターゲットをロックオンキューに明示的に追加する（デモ演出・イベント用）
     * @param target ロックオン対象オブジェクト
     */
    void AddExplicitTarget(const std::shared_ptr<Irufemi::GameObject>& target);

    /// @brief 現在ロックオンキューに積まれているターゲット一覧を取得する
    /// @return ターゲットオブジェクトのキュー参照
    const std::deque<std::shared_ptr<Irufemi::GameObject>>& GetQueuedTargets() const {
        return queuedTargets_;
    }

    /**
     * @brief 現在レティクルが合っているホバー中のターゲットを取得する
     */
    std::shared_ptr<Irufemi::GameObject> GetHoverTarget() const {
        return hoverTarget_;
    }

    /**
     * @brief キューの先頭を取り出して返す（発射用）
     */
    std::shared_ptr<Irufemi::GameObject> PopTarget();

    /// @brief 最大ロックオン上限数を設定する
    /// @param count 設定する最大ロックオン数
    void SetMaxLockonCount(size_t count) {
        maxLockonCount_ = static_cast<int32_t>(count);
    }

    /**
     * @brief マウスカーソル位置に基づくワールド空間の照準座標（レイキャスト着地点）を算出する
     * @param maxDistance レイキャストの最大到達距離
     * @return 算出したワールド照準座標
     */
    Irufemi::Vector3 CalculateAimPoint(float maxDistance = 1000.0f) const;

    // --- ターゲット種別の能動的フィルタリングAPI ---
    /**
     * @brief ロックオン対象とするターゲット種別マスクを一括設定する
     */
    void SetTargetTypeMask(uint32_t mask) {
        targetTypeMask_ = mask;
    }

    /**
     * @brief 指定したターゲット種別をロックオン対象に追加する
     */
    void EnableTargetType(TargetType type) {
        targetTypeMask_ |= static_cast<uint32_t>(type);
    }

    /**
     * @brief 指定したターゲット種別をロックオン対象から除外する
     */
    void DisableTargetType(TargetType type) {
        targetTypeMask_ &= ~static_cast<uint32_t>(type);
    }

    /**
     * @brief 現在のターゲット種別マスクを取得する
     */
    uint32_t GetTargetTypeMask() const {
        return targetTypeMask_;
    }

    /**
     * @brief 指定したターゲット種別が現在ロックオン許可されているか判定する
     */
    bool IsTargetTypeAllowed(TargetType type) const {
        return (targetTypeMask_ & static_cast<uint32_t>(type)) != 0;
    }

    /**
     * @brief ターゲティング処理の有効/無効を切り替える（死亡演出時やイベント演出用）
     * @param enabled falseで全ターゲット・アウトラインを即時クリアし、探索を完全停止
     */
    void SetEnabled(bool enabled);

    /// @brief ターゲティング処理が有効か判定する
    /// @return 有効な場合 true
    bool IsEnabled() const {
        return isEnabled_;
    }

    /**
     * @brief ロックオン確定時のコールバックを設定する（チュートリアル進捗検知用）
     * @param callback (現在の確定ロック総数)
     */
    void SetOnTargetMarkedCallback(std::function<void(size_t)> callback) {
        onTargetMarkedCallback_ = std::move(callback);
    }

private:
    bool isEnabled_ = true;
    int32_t maxLockonCount_ = 1;
    std::deque<std::shared_ptr<Irufemi::GameObject>> queuedTargets_;
    std::shared_ptr<Irufemi::GameObject> hoverTarget_ = nullptr;

    // ロックオン許可マスク（デフォルトは敵とボスのシールドのみ許可、環境物は除外）
    uint32_t targetTypeMask_ = static_cast<uint32_t>(TargetType::Enemy) | static_cast<uint32_t>(TargetType::BossShield);

    /** @brief 非同期レイキャストの結果待機用と時間間引き(Amortization)用キャッシュ構造体 */
    struct TargetVisibilityCache {
        std::weak_ptr<Irufemi::GameObject> targetObject; ///< 生存確認用ポインタ（UAF防止）
        bool canSee = false;                             ///< 壁裏チェック完了前はfalse（透過防止）
        bool hasCheckedOnce = false;                     ///< 初回判定が実行されたかどうか
        float lastCheckTime = -1.0f;
        std::unique_ptr<std::future<std::pair<bool, Irufemi::RaycastHit>>> pendingTask;
    };
    std::unordered_map<uint64_t, TargetVisibilityCache> visibilityCache_;
    std::vector<TargetableComponent*>
        targetSnapshotBuffer_; ///< 毎フレームのヒープ確保を排除する再利用スナップショットバッファ
    std::vector<std::shared_ptr<Irufemi::GameObject>> confirmedTargetsBuffer_; ///< SyncTargets 受け渡し用再利用バッファ
    std::vector<uint64_t> currentTargetIdsBuffer_;                             ///< ハイライト判定用再利用バッファ

    /// @brief 未完了の非同期レイキャストタスクとハイライト状態を安全にクリーンアップする
    void CleanupAsyncTasksAndHighlights();
    /// @brief 照準付近の候補から最優先のホバーターゲットを更新する
    void UpdateHoverTarget();
    /// @brief シーン内のロックオンマーカーUIコンポーネントを検索してキャッシュする
    void TryFindLockonMarkerUI();

    float lockonRadius2D_ = 200.0f; ///< スクリーン上の許容半径（ピクセル）
    float weight2D_ = 1.0f;         ///< 2D距離のスコア重み
    float weight3D_ = 10.0f;        ///< 3D深度のスコア重み

    std::weak_ptr<LockonMarkerUIComponent> lockonMarkerUI_;
    float uiSearchTimer_ = 0.0f;                     ///< UI未検出時の再試行タイマー
    static constexpr float kUISearchInterval = 0.5f; ///< UI再検索の実行間隔（秒）

    // ロックオン・ホバー時のアウトラインハイライト制御 (Juice)
    /// @brief ロックオン・ホバー対象オブジェクトのアウトライン色ハイライトを更新する
    void UpdateOutlineHighlights();
    /// @brief 変更した全オブジェクトのアウトライン色を元の色へ復元する
    void RestoreAllOutlineHighlights();
    std::unordered_map<uint64_t, Irufemi::Vector4> originalOutlineColors_; ///< ハイライト前の初期色キャッシュ
    std::function<void(size_t)> onTargetMarkedCallback_;                   ///< ロック確定時通知コールバック
};
