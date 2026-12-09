#pragma once
#include "Framework/Component/Component.h"
#include "Core/Utility/ObjectPool.h"
#include "Core/Math/Vector3.h"
#include "Core/System/ResourceHandle.h"
#include <memory>
#include <string>

namespace Irufemi {
class GameObject;
}
namespace Irufemi {
class BaseScene;
}
class EnemyBulletComponent;

/**
 * @class EnemyBulletManagerComponent
 * @brief 雑魚敵が発射する弾を一元プール管理（ゼロアロケーション）するマネージャーコンポーネント
 */
class EnemyBulletManagerComponent : public Irufemi::Component {
public:
    EnemyBulletManagerComponent();
    ~EnemyBulletManagerComponent() override = default;

    void Initialize() override;
    void Start() override;
    void OnDestroy() override;
    void OnRegisterProperties() override;

    std::string GetComponentName() const override {
        return "EnemyBulletManagerComponent";
    }

    /**
     * @brief アクティブな EnemyBulletManagerComponent の静的インスタンスを取得する（O(1)）
     * @return EnemyBulletManagerComponent のポインタ（未登録時は nullptr）
     */
    static EnemyBulletManagerComponent* GetInstance() {
        return instance_;
    }

    /**
     * @brief シーンから EnemyBulletManagerComponent を取得し、存在しない場合は自動生成して返す
     * @param scene 検索・生成先のシーン
     * @return EnemyBulletManagerComponent のポインタ（失敗時は nullptr）
     */
    static EnemyBulletManagerComponent* GetOrCreate(Irufemi::BaseScene* scene);

    /**
     * @brief プールから弾を取得し、指定のパラメータで射出する
     * @param origin 発射起点座標
     * @param direction 飛翔方向の単位ベクトル
     * @param speed 飛翔速度
     * @param damage 被弾ダメージ
     * @param scale 弾のスケール・コライダー半径
     * @return 射出された弾の Irufemi::GameObject ポインタ（プール枯渇時は nullptr）
     */
    Irufemi::GameObject* FireBullet(const Irufemi::Vector3& origin, const Irufemi::Vector3& direction,
                                    float speed = 30.0f, int32_t damage = 10, float scale = 0.4f);

    /**
     * @brief 寿命終了または衝突した弾コンポーネントを受け取り、O(1) でプールへ返却する
     * @param bulletComp 返却する弾の EnemyBulletComponent
     */
    void ReturnBullet(EnemyBulletComponent* bulletComp);

    /**
     * @brief 寿命終了または衝突した弾オブジェクトを受け取り、プールへ返却する（互換用）
     * @param bullet 返却する弾の Irufemi::GameObject
     */
    void ReturnBullet(Irufemi::GameObject* bullet);

    /**
     * @brief 自機撃破時、空間内の全敵弾を特異点へ吸収・一括回収する
     */
    void AbsorbAndClearAllBullets();

    /**
     * @brief 弾丸プールおよびモデルをロード画面中に先行ウォームアップする
     */
    void WarmupPool();

private:
    static inline EnemyBulletManagerComponent* instance_ = nullptr; //!< 静的サービスロケータインスタンス

    int32_t maxBullets_ = 64;                                                     //!< プール最大容量
    std::string bulletModelPath_ = "resources/model/EnemyBullet/EnemyBullet.obj"; //!< 弾の3Dモデルパス
    Irufemi::ResourceHandle bulletModelHandle_;                                   //!< 事前ロードした弾モデルハンドル
    std::unique_ptr<Irufemi::ObjectPool<Irufemi::GameObject>> bulletPool_;        //!< 弾のオブジェクトプール
    bool isWarmedUp_ = false;                                                     //!< 事前ウォームアップ完了フラグ
};
