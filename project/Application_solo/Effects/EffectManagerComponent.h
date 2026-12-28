#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/MathFunction.h"
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>
#include "Core/Utility/ObjectPool.h"

namespace Irufemi {
class GameObject;
}

/**
 * @brief 演出（エフェクト）のPrefabを一元管理し、再生（Instantiate または Poolからの取得）を行うマネージャー。
 *        シーン内に1つだけ配置されることを想定。
 */
class EffectManagerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    EffectManagerComponent();
    ~EffectManagerComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;
    /// @brief 毎フレームの再生中エフェクト回収処理を行う
    void Update() override;
    /// @brief 破棄時のクリーンアップ処理を行う
    void OnDestroy() override;
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "EffectManagerComponent";
    }

    /**
     * @brief アクティブな EffectManagerComponent の静的インスタンスを取得する（O(1)）
     * @return EffectManagerComponent のポインタ（未登録時は nullptr）
     */
    static EffectManagerComponent* GetInstance() {
        return sInstance;
    }

    /**
     * @brief 指定したキーのエフェクトを指定したワールド座標で再生する
     * @param effectKey "Hit" などのエフェクトの種類を示すキー
     * @param worldPosition 再生する座標
     */
    void PlayEffect(const std::string& effectKey, const Irufemi::Vector3& worldPosition);

    /**
     * @brief 指定したGameObjectの子としてエフェクトをアタッチし、親の移動・3軸回転に自動追従させる (Niagara
     * SpawnAttached方式)
     * @param effectKey エフェクトプレハブの識別キー ("Thruster" 等)
     * @param parent 追従先の親Irufemi::GameObject (自機、敵戦闘機等)
     * @param localOffset 親ローカル空間での配置オフセット
     * @return 生成されたエフェクトGameObjectへの共有ポインタ
     */
    std::shared_ptr<Irufemi::GameObject> PlayAttachedEffect(const std::string& effectKey,
                                                            std::shared_ptr<Irufemi::GameObject> parent,
                                                            const Irufemi::Vector3& localOffset = {0.0f, 0.0f, 0.0f});

private:
    static inline EffectManagerComponent* sInstance = nullptr; //!< 静的サービスロケータインスタンス
    // エディタから設定する、代表的なエフェクトのPrefabパス
    std::string hitEffectPath_ = "resources/prefabs/normal_attack_hit_effect.json";
    std::string dustEffectPath_ = "resources/prefabs/debris_dust_effect.json";
    std::string thrusterEffectPath_ = "resources/prefabs/player_gravity_aura_effect.json";
    std::string bossExplosionEffectPath_ = "resources/prefabs/boss_explosion_effect.json";
    std::string enemyExplosionEffectPath_ = "resources/prefabs/enemy_explosion_effect.json";
    std::string debrisTrailEffectPath_ = "resources/prefabs/debris_trail_effect.json";
    std::string gravityCastPulseEffectPath_ = "resources/prefabs/player_gravity_cast_pulse.json";

    // 内部的にキーからパスを引くための辞書
    std::unordered_map<std::string, std::string> effectDictionary_;

    /**
     * @brief 指定したキーのエフェクトプールを取得またはオンデマンド生成する
     * @param effectKey エフェクトキー
     * @param prefabPath プレハブパス
     * @return エフェクトプールへの生ポインタ
     */
    Irufemi::ObjectPool<Irufemi::GameObject>* GetOrCreatePool(const std::string& effectKey,
                                                              const std::string& prefabPath);

    int32_t maxHitEffects_ = 50;
    int32_t maxDustEffects_ = 50;
    int32_t maxBossExplosions_ = 5;
    int32_t maxEnemyExplosions_ = 40;
    std::unordered_map<std::string, std::unique_ptr<Irufemi::ObjectPool<Irufemi::GameObject>>> effectPools_;

    /**
     * @struct ActiveEffect
     * @brief 再生中のプール済みエフェクトのハンドルと識別キーの組
     */
    struct ActiveEffect {
        Irufemi::ObjectPool<Irufemi::GameObject>::Handle handle;
        std::string effectKey;
    };
    std::vector<ActiveEffect> activeEffects_;
};
