#pragma once
#include "Framework/Component/Component.h"
#include "Combat/IDamageable.h"
#include <string>

/**
 * @class BossDroneComponent
 * @brief ボス周囲を公転する護衛ドローンの耐久値・破壊・確定リソースドロップを制御するコンポーネント
 * @details
 * IDamageable を実装し、投擲ガレキによるロックオン撃墜を可能にします。
 * 撃墜時は爆発エフェクト・スコア通知・自機手前方向への確定ガレキドロップ（DOOM Eternal型リソース循環）を実行し、
 * 非アクティブ化によって DroneManagerComponent のプールへ自動返却されます。
 */
class BossDroneComponent : public Irufemi::Component, public IDamageable {
public:
    /// @brief コンストラクタ・デストラクタ
    BossDroneComponent() = default;
    ~BossDroneComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 有効化時に耐久値・撃破フラグをリセットする
    void OnEnable() override;
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "BossDroneComponent";
    }

    /**
     * @brief ダメージを受け、HPが0以下になれば撃破処理を実行する
     * @param[in] damage ダメージ量
     */
    void TakeDamage(float damage) override;

    /// @brief ダメージ対象の種別を取得する
    /// @return 敵種別（DamageableType::Enemy）
    DamageableType GetDamageableType() const override {
        return DamageableType::Enemy;
    }

private:
    float maxHp_ = 50.0f;         ///< 最大耐久値（投擲ガレキ1発で爽快に撃墜可能）
    float hp_ = 50.0f;            ///< 現在耐久値
    int32_t dropDebrisCount_ = 2; ///< 撃破時の確定ガレキドロップ数（収支+1の資源循環）
    int32_t scorePoints_ = 100;   ///< 撃破時スコア加算値
    bool isDead_ = false;         ///< 多重撃破防止フラグ
};
