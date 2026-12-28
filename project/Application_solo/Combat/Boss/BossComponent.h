#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Combat/IDamageable.h"
#include "Combat/IShieldHolder.h"
#include "Core/Math/Vector3.h"
#include "Core/Math/Matrix4x4.h"
#include "Combat/Boss/IBossState.h"
#include "Renderer/Data/LightningConfig.h"
#include "RHI/DirectX12/ConstantBuffer.h"
#include <vector>
#include <memory>
#include <string>
#include <functional>

class DebrisManagerComponent;
namespace Irufemi {
class GameObject;
}
class EnemyBeamComponent;
class DroneManagerComponent;
class BossBulletManagerComponent;

/**
 * @class BossComponent
 * @brief ボスキャラクターのHP・シールド・ステート遷移および撃破演出を統括するコンポーネント
 */
class BossComponent : public Irufemi::Component, public IDamageable, public IShieldHolder {
public:
    /// @brief コンストラクタ・デストラクタ
    BossComponent();
    ~BossComponent() override {
        onDamageTakenListeners_.clear();
        onBossDiedListeners_.clear();
    }

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;
    /// @brief 毎フレームの更新処理を行う
    void Update() override;

    /**
     * @brief ボス自律AI（ステート更新・弾幕・ドローン等）の有効/無効を設定する（チュートリアル演出制御用）
     */
    void SetAIEnabled(bool enabled) {
        isAIEnabled_ = enabled;
    }

    /**
     * @brief ボス自律AIが有効かどうか
     */
    bool IsAIEnabled() const {
        return isAIEnabled_;
    }

    using ListenerId = uint32_t;

    /**
     * @brief 撃破演出シーケンス完了時のコールバックを設定する
     * @param[in] callback 呼び出される関数オブジェクト
     */
    void SetOnDeathSequenceFinished(std::function<void()> callback) {
        onDeathSequenceFinished_ = std::move(callback);
    }

    /**
     * @brief 撃破演出用放電定数バッファを必要に応じて初期化し、全フレーム分を更新してGPU仮想アドレスを返す
     * @param[in] dxCommon DirectX12共通基盤
     * @param[in] config 放電設定データ
     * @return 現在バックバッファのCBV仮想アドレス（失敗時は0）
     */
    D3D12_GPU_VIRTUAL_ADDRESS UpdateLightningConfigAll(Irufemi::DirectXCommon* dxCommon,
                                                       const Irufemi::LightningConfig& config) {
        if (!dxCommon) {
            return 0;
        }
        if (!lightningBuffer_.IsInitialized()) {
            lightningBuffer_.Initialize(dxCommon);
        }
        lightningBuffer_.UpdateAll(config);
        return lightningBuffer_.GetGPUVirtualAddress(dxCommon->GetCurrentBackBufferIndex());
    }

    /**
     * @brief 撃破演出用放電定数バッファの指定フレームを更新し、GPU仮想アドレスを返す
     * @param[in] config 放電設定データ
     * @param[in] frameIndex バックバッファインデックス
     * @return 指定フレームのCBV仮想アドレス（未初期化時は0）
     */
    D3D12_GPU_VIRTUAL_ADDRESS UpdateLightningConfigFrame(const Irufemi::LightningConfig& config, uint32_t frameIndex) {
        if (!lightningBuffer_.IsInitialized()) {
            return 0;
        }
        lightningBuffer_.Update(config, frameIndex);
        return lightningBuffer_.GetGPUVirtualAddress(frameIndex);
    }

    /**
     * @brief 被弾時のイベントリスナーを追加する（マルチキャスト）
     * @param[in] callback 呼び出される関数オブジェクト
     * @return 登録解除用のリスナーID (ListenerId)
     */
    ListenerId AddOnDamageTakenListener(std::function<void(float damage)> callback) {
        ListenerId id = ++nextDamageTakenListenerId_;
        onDamageTakenListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief 登録済みの被弾リスナーをIDで解除する
     * @param[in] id AddOnDamageTakenListener が返却したListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnDamageTakenListener(ListenerId id);

    /**
     * @brief すべての被弾リスナーを一括解除する
     */
    void ClearOnDamageTakenListeners() {
        onDamageTakenListeners_.clear();
    }

    /**
     * @brief 撃破時のイベントリスナーを追加する（マルチキャスト）
     * @param[in] callback 呼び出される関数オブジェクト
     * @return 登録解除用のリスナーID (ListenerId)
     */
    ListenerId AddOnBossDiedListener(std::function<void()> callback) {
        ListenerId id = ++nextBossDiedListenerId_;
        onBossDiedListeners_.push_back({id, std::move(callback)});
        return id;
    }

    /**
     * @brief 登録済みの撃破リスナーをIDで解除する
     * @param[in] id AddOnBossDiedListener が返却したListenerId
     * @return 正常に解除できた場合 true
     */
    bool RemoveOnBossDiedListener(ListenerId id);

    /**
     * @brief すべての撃破リスナーを一括解除する
     */
    void ClearOnBossDiedListeners() {
        onBossDiedListeners_.clear();
    }

    /**
     * @brief 被弾を通知する
     */
    void NotifyDamageTaken(float damage);

    /**
     * @brief 撃破を通知する
     */
    void NotifyBossDied();

    /**
     * @brief 撃破演出シーケンス完了を通知する
     */
    void NotifyDeathSequenceFinished();

    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "BossComponent";
    }

    /// @brief JSONファイルからボスのステータスデータを読み込む
    void LoadStatusFromJson();

    /// @brief ステータスJSONファイルパスの取得・設定を行う
    std::string GetStatusDataPath() const {
        return statusDataPath_;
    }
    void SetStatusDataPath(const std::string& path) {
        statusDataPath_ = path;
    }

    /**
     * @brief シールド（ガレキ）を1つ剥がし、本物のガレキとしてスポーンさせる
     */
    std::shared_ptr<Irufemi::GameObject> ExtractDebris();

    /**
     * @brief 特定のシールドをリストから除外する（破壊・強奪時など）
     */
    void RemoveShield(std::shared_ptr<Irufemi::GameObject> shield) override;

    /**
     * @brief 現在有効なシールドが1枚以上残っているかを判定する
     */
    bool HasActiveShield() const override {
        return !IsShieldDepleted();
    }

    /**
     * @brief ボス撃破時、付随するドローン群・周回シールド・弾幕を一括回収・停止する
     */
    void CleanupSubEntities();

    /**
     * @brief ボスにダメージを与える
     */
    void TakeDamage(float damage) override;

    /// @brief ダメージ対象の種別を取得する
    /// @return ボス種別（DamageableType::Boss）
    DamageableType GetDamageableType() const override {
        return DamageableType::Boss;
    }

    /**
     * @brief ステートの切り替え
     */
    void ChangeState(std::unique_ptr<IBossState> newState);

    /// @brief 現在HP・最大HPを取得する
    float GetHp() const {
        return hp_;
    }
    float GetMaxHp() const {
        return maxHp_;
    }

    /**
     * @brief 現在有効なシールド残数を取得する
     */
    int32_t GetActiveShieldCount() const {
        int32_t count = 0;
        for (const auto& w : shields_) {
            if (!w.expired()) {
                ++count;
            }
        }
        return count;
    }

    /**
     * @brief 最大シールド数（初期展開数）を取得する
     */
    int32_t GetMaxShieldCount() const {
        return (initialShieldsSpawned_ > 0) ? initialShieldsSpawned_ : maxShieldCount_;
    }

    /**
     * @brief コアが露出している（ターゲット可能）状態かどうかを返す
     */
    bool IsCoreExposed() const {
        return currentState_ ? currentState_->IsCoreExposed() : false;
    }

    /**
     * @brief ボス関連の動的オブジェクト（ドローン、弾など）をまとめる汎用コンテナを取得する
     */
    std::shared_ptr<Irufemi::GameObject> GetBossContainer() const {
        return bossContainer_.lock();
    }
    /**
     * @brief ビーム攻撃のタイマーを進め、周期が来たらビームを発射する
     * @param[in] deltaTime フレーム経過時間
     */
    void UpdateBeamAttack(float deltaTime);

    /**
     * @brief シールドがすべて破壊された状態かどうか
     * @return 有効なシールドがゼロかつ初期化完了していれば true
     */
    bool IsShieldDepleted() const {
        if (!isShieldsInitialized_ || initialShieldsSpawned_ <= 0) {
            return false;
        }
        for (const auto& w : shields_) {
            if (!w.expired()) {
                return false;
            }
        }
        return true;
    }

    /**
     * @brief ボスコアにダメージを適用する（HP減算と撃破遷移）
     * @param[in] damage ダメージ量
     */
    void ApplyCoreDamage(float damage);

    /**
     * @brief ボス周辺にデブリクラスター（破片）をスポーンさせる
     * @param[in] count 生成数
     * @param[in] radius スポーン半径
     */
    void SpawnDebrisCluster(int32_t count = 2, float radius = 4.0f);

    /**
     * @brief 休眠待機中のボスを戦闘状態へ起動し、シールド・ドローンを展開する
     */
    void ActivateBossCombat();

    /**
     * @brief ボスが戦闘起動済みかどうか
     */
    bool IsCombatActive() const {
        return isCombatActive_;
    }

private:
    std::string statusDataPath_ = "resources/GameData/BossStatus.json";
    float maxHp_ = 1000.0f;
    float hp_ = 0.0f;

    int32_t maxShieldCount_ = 100;
    float shieldRadius_ = 8.0f;

    std::unique_ptr<IBossState> currentState_;

    std::weak_ptr<Irufemi::GameObject> bossContainer_;
    std::vector<std::weak_ptr<Irufemi::GameObject>> shields_;
    /**
     * @struct DamageTakenListenerEntry
     * @brief ボス被弾時コールバックのリスナー登録エントリ
     */
    struct DamageTakenListenerEntry {
        ListenerId id;
        std::function<void(float damage)> callback;
    };
    /**
     * @struct BossDiedListenerEntry
     * @brief ボス撃破時コールバックのリスナー登録エントリ
     */
    struct BossDiedListenerEntry {
        ListenerId id;
        std::function<void()> callback;
    };

    std::vector<DamageTakenListenerEntry> onDamageTakenListeners_;
    ListenerId nextDamageTakenListenerId_ = 0;
    std::vector<BossDiedListenerEntry> onBossDiedListeners_;
    ListenerId nextBossDiedListenerId_ = 0;
    std::function<void()> onDeathSequenceFinished_;

    DebrisManagerComponent* debrisManager_ = nullptr;
    DroneManagerComponent* droneManager_ = nullptr;
    BossBulletManagerComponent* bulletManager_ = nullptr;

    bool isShieldsInitialized_ = false;
    int32_t initialShieldsSpawned_ = 0;
    int32_t initialDroneCount_ = 10;
    bool autoActivateOnStart_ = true;
    bool isCombatActive_ = false;
    bool isAIEnabled_ = true; ///< 自律AI更新の有効/無効（チュートリアルでのビーム単体演出時はfalse）

    // --- ビーム攻撃用 ---
    EnemyBeamComponent* beamComponent_ = nullptr;
    float beamTimer_ = 0.0f;
    float beamInterval_ = 10.0f;
    float beamOffsetZ_ = 4.0f;
    float beamOffsetY_ = -1.0f;
    float beamRange_ = 1000.0f;

    // 撃破演出用放電定数バッファ（ロード画面で先行初期化）
    Irufemi::ConstantBuffer<Irufemi::LightningConfig> lightningBuffer_;
};
