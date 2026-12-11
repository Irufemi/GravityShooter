#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Core/Utility/ObjectPool.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "Core/Math/Vector3.h"
#include <memory>
#include <vector>
#include <functional>
#include <queue>
#include <unordered_map>
#include <utility>

namespace Irufemi {

class GameObject;
class ModelBatchRendererComponent;

/**
 * @struct VirtualInstance
 * @brief 仮想オブジェクトのデータ
 */
struct VirtualInstance {
    int32_t id = -1;
    Irufemi::Vector3 position = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 rotation = {0.0f, 0.0f, 0.0f};
    Irufemi::Vector3 scale = {1.0f, 1.0f, 1.0f};
    bool isPromoted = false;
    bool isDestroyed = false;
    Irufemi::ObjectPool<GameObject>::Handle promotedHandle;
};

/**
 * @class VirtualEntityManagerComponent
 * @brief 大量のインスタンスをデータとして管理し、必要に応じてGameObjectとして実体化（Promote）するコンポーネント
 */
class VirtualEntityManagerComponent : public Component {
public:
    VirtualEntityManagerComponent();
    ~VirtualEntityManagerComponent() override;

    /**
     * @brief Initialize を実行する。
     */
    void Initialize() override;
    /**
     * @brief 生成時の自己完結初期化（ModelBatchRendererComponentの取得とGPUカリング設定）を行います
     */
    void OnAwake() override;
    /**
     * @brief Update を実行する。
     */
    void Update() override;
    /**
     * @brief シーン開始前（WarmUpRenderState）に初回フレーム分のバッチインスタンスを事前提出する
     */
    void SyncRenderState() override;
    /**
     * @brief コンポーネント破棄時の処理。プール内の全GameObjectを安全にDestroyする。
     */
    void OnDestroy() override;
    /**
     * @brief ComponentName を取得する。
     * @return 取得された ComponentName
     */
    std::string GetComponentName() const override {
        return "VirtualEntityManagerComponent";
    }
    /**
     * @brief OnRegisterProperties を実行する。
     */
    void OnRegisterProperties() override;

    /**
     * @brief プールとファクトリの設定を行う
     * @param poolSize 実体化（GameObject）用プールの最大サイズ
     * @param maxVirtualInstances 仮想インスタンスの最大予約数
     * @param factory GameObjectを生成するファクトリ関数
     */
    void Setup(int32_t poolSize, int32_t maxVirtualInstances, std::function<std::shared_ptr<GameObject>()> factory);

    /**
     * @brief 内部ObjectPoolの未生成スロットを指定個数だけ事前生成（プリウォーム）する
     * @details
     * シーン遷移中のLoadingWait（StepPriming）等で呼ぶことで、プレイ中の初回Promote時アロケーションスパイクを防止します。
     * @param count 事前生成する最大個数
     * @return 実際に生成した個数
     */
    size_t PrewarmPool(size_t count);

    /**
     * @brief 仮想インスタンスを追加する
     * @return 割り当てられたID
     */
    int32_t AddVirtualInstance(const Irufemi::Vector3& pos, const Irufemi::Vector3& rot = {0, 0, 0},
                               const Irufemi::Vector3& scale = {1, 1, 1});

    /**
     * @brief 仮想インスタンスを論理削除する
     */
    void RemoveVirtualInstance(int32_t id);

    /**
     * @brief 仮想インスタンスをGameObjectに昇格させる
     * @return 昇格した実体（プールが枯渇した場合はnullptr）
     */
    std::shared_ptr<GameObject> Promote(int32_t id);

    /**
     * @brief GameObjectを仮想インスタンスに降格させ、プールに返却する
     */
    void Demote(int32_t id);

    /**
     * @brief データ配列（密配列・連続メモリ）を取得（読み取り専用）
     */
    const std::vector<VirtualInstance>& GetDenseInstances() const {
        return dense_;
    }

    /**
     * @brief データ配列（密配列・連続メモリ）を取得（変更可能）
     */
    std::vector<VirtualInstance>& EditDenseInstances() {
        return dense_;
    }

    /**
     * @brief 仮想インスタンス群のデフォルト描画属性を型安全に設定する（推奨）
     * @param[in] mode 適用するポストプロセスモード（通常描画時は PostProcessMode::None）
     * @param[in] effectParam エフェクトパラメータ
     * @param[in] enableMask G-Buffer マスクを有効化するか
     */
    void SetDefaultEffectAttributes(PostProcessMode mode, float effectParam, bool enableMask) {
        defaultEffectType_ = static_cast<float>(mode);
        defaultEffectParam_ = effectParam;
        defaultEnableMask_ = enableMask;
    }

    /**
     * @brief 仮想インスタンス群のデフォルト描画属性を設定する（後方互換用）
     * @param[in] effectType PostProcessMode に対応する数値
     * @param[in] effectParam エフェクトパラメータ
     * @param[in] enableMask G-Buffer マスクを有効化するか
     */
    void SetDefaultEffectAttributes(float effectType, float effectParam, bool enableMask) {
        defaultEffectType_ = effectType;
        defaultEffectParam_ = effectParam;
        defaultEnableMask_ = enableMask;
    }

    /**
     * @brief 未昇格（仮想）インスタンスの彩度乗数を設定する（負値でマテリアル既定値を使用）
     * @param[in] saturation 0.0: グレースケール, 1.0: 元色そのまま, >1.0: 彩度強調
     */
    void SetVirtualSaturation(float saturation) {
        virtualSaturation_ = saturation;
    }

    /**
     * @brief 昇格済み（実体）インスタンスの彩度乗数を設定する（負値でマテリアル既定値を使用）
     * @param[in] saturation 0.0: グレースケール, 1.0: 元色そのまま, >1.0: 彩度強調
     */
    void SetPromotedSaturation(float saturation) {
        promotedSaturation_ = saturation;
    }

    /**
     * @brief 仮想IDからインスタンスを取得する（読み取り専用、存在しない場合はnullptr）
     * @param[in] virtualId 仮想ID
     * @return インスタンスポインタ
     */
    const VirtualInstance* GetInstance(int32_t virtualId) const {
        int32_t index = GetSparseIndex(virtualId);
        if (index >= 0 && index < static_cast<int32_t>(dense_.size())) {
            return &dense_[index];
        }
        return nullptr;
    }

    /**
     * @brief 仮想IDからインスタンスを取得する（存在しない場合はnullptr）
     * @param[in] virtualId 仮想ID
     * @return インスタンスポインタ
     */
    VirtualInstance* GetInstance(int32_t virtualId) {
        return const_cast<VirtualInstance*>(std::as_const(*this).GetInstance(virtualId));
    }

    /**
     * @brief プールから取得した実体（仮想インスタンスに紐付いていない場合など）を直接プールに返却する
     */
    void ReleaseGameObject(const std::shared_ptr<GameObject>& obj);

    /**
     * @brief 現在アクティブな自インスタンスの総数を取得する
     */
    int32_t GetActiveInstanceCount() const {
        return static_cast<int32_t>(dense_.size());
    }

    /**
     * @brief 仮想インスタンスの最大予約数を取得する
     */
    int32_t GetMaxVirtualInstances() const {
        return maxVirtualInstances_;
    }

    /**
     * @brief 実体化用オブジェクトプールの最大サイズを取得する
     */
    int32_t GetMaxPoolSize() const {
        return maxPoolSize_;
    }

    /**
     * @brief 描画用 ModelBatchRendererComponent を取得する
     */
    ModelBatchRendererComponent* GetBatchRenderer() const {
        return batchRenderer_;
    }

    /**
     * @brief 現在アクティブな全ての仮想インスタンスの総数を取得する
     */
    static int32_t GetTotalActiveVirtualInstances();

private:
    /**
     * @brief 仮想IDから密配列のインデックスを取得（内部ヘルパー）
     */
    int32_t GetSparseIndex(int32_t virtualId) const {
        if (virtualId >= 0 && virtualId < static_cast<int32_t>(sparse_.size())) {
            return sparse_[virtualId];
        }
        return -1;
    }

    /**
     * @brief プール内のオブジェクトを安全に解放・破棄する
     */
    void CleanUpPool();

    /**
     * @brief 現在の仮想・実体インスタンス群をバッチレンダラーへリセット＆提出する（Reset-then-Push）
     */
    void SubmitInstancesToBatch();

    // --- 内部データ構造 ---
    static std::vector<VirtualEntityManagerComponent*> instances_;
    std::vector<VirtualInstance> dense_;
    std::vector<int32_t> sparse_;
    std::queue<int32_t> freeIds_;
    int32_t activeInstanceCount_ = 0;
    int32_t maxVirtualInstances_ = 0;

    std::unique_ptr<Irufemi::ObjectPool<GameObject>> pool_;
    int32_t maxPoolSize_ = 0;

    ModelBatchRendererComponent* batchRenderer_ = nullptr;
    std::unordered_map<GameObject*, Irufemi::ObjectPool<GameObject>::Handle> activeHandles_;

    float defaultEffectType_ = 0.0f;
    float defaultEffectParam_ = 0.0f;
    bool defaultEnableMask_ = false;
    float virtualSaturation_ = -1.0f;  ///< 未昇格インスタンスの彩度乗数（<0でマテリアル既定値）
    float promotedSaturation_ = -1.0f; ///< 昇格済みインスタンスの彩度乗数（<0でマテリアル既定値）
};

} // namespace Irufemi
