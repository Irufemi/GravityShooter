#pragma once
#include "Framework/Component/Component.h"
#include <cstdint>
#include "Combat/IDamageable.h"
#include <string>

class DebrisManagerComponent;
class EffectManagerComponent;

/**
 * @class DestructibleEnvironmentComponent
 * @brief 破壊可能な環境物（ビルや壁など）にアタッチされるコンポーネント。
 * @details
 * EnvironmentManagerComponentによって動的に付与され、瓦礫がヒットした際のダメージ判定と破壊イベント（瓦礫の飛散）を管理します。
 */
class DestructibleEnvironmentComponent : public Irufemi::Component, public IDamageable {
public:
    /// @brief コンストラクタ・デストラクタ
    DestructibleEnvironmentComponent() = default;
    ~DestructibleEnvironmentComponent() override = default;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;

    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "DestructibleEnvironmentComponent";
    }

    /**
     * @brief 破壊時にスポーンする破片の数を設定する
     * @param[in] count 破片の個数
     */
    void SetDebrisSpawnCount(int32_t count) {
        debrisSpawnCount_ = count;
    }
    /**
     * @brief 破壊時にスポーンする破片の数を取得する
     * @return 破片の個数
     */
    int32_t GetDebrisSpawnCount() const {
        return debrisSpawnCount_;
    }

    /// @brief ダメージを受け、HPが0以下になれば環境オブジェクトを破壊して破片を飛散させる
    /// @param damage 与えるダメージ量
    void TakeDamage(float damage) override {
        int32_t intDamage = CalculateIntegerDamage(damage);
        if (intDamage > 0) {
            TakeDamage(intDamage);
        }
    }
    void TakeDamage(int32_t damage);

    /// @brief ダメージ対象の種別を取得する
    /// @return 環境物種別（DamageableType::Environment）
    DamageableType GetDamageableType() const override {
        return DamageableType::Environment;
    }

private:
    /**
     * @brief 破片生成マネージャーを取得する（キャッシュ付き）
     */
    DebrisManagerComponent* GetDebrisManager();

    /**
     * @brief 破壊エフェクトマネージャーを取得する（キャッシュ付き）
     */
    EffectManagerComponent* GetEffectManager();

    int32_t hp_ = 1;
    int32_t debrisSpawnCount_ = 3;

    DebrisManagerComponent* debrisManager_ = nullptr; ///< 破片生成マネージャーへの参照
    /**
     * @brief 破壊エフェクトを再生するためのエフェクトマネージャーへの参照
     */
    EffectManagerComponent* effectManager_ = nullptr;
};
