#pragma once
#include "Framework/Component/Component.h"
#include "Core/Math/Vector3.h"
#include <cstdint>
#include <string>

namespace Irufemi {
class BaseScene;
}

/// @brief セッション全体のゲームプレイ統計（ResultSceneへの引き渡しデータ）
struct GameplaySessionStats {
    int32_t totalScore = 0;
    int32_t maxMultiKill = 0;     //!< 最大同時撃破数 (1〜5)
    int32_t multiKillCount = 0;   //!< マルチキル(2機以上一斉)を達成した総回数
    int32_t enemiesKilled = 0;    //!< 撃破総数
    int32_t bulletsBlocked = 0;   //!< ガレキで防御した敵弾数
    int32_t damageTakenCount = 0; //!< 被弾回数
    float clearTimeSeconds = 0.0f;
};

/// @brief 戦闘ポップアップ通知の種類
enum class CombatPopupType {
    None,
    Kill,          //!< 撃破 (HIT! / MULTI KILL)
    Guard,         //!< ガレキ防御 (GUARD! +50 PTS)
    DamagePenalty, //!< 被弾減点 (DAMAGE! -500 PTS)
    NoDebris,      //!< 弾切れ空撃ち警告 (NO DEBRIS - PULL!)
    MaxStock       //!< ガレキ満タン (MAX STOCK!)
};

/// @brief 戦闘ポップアップ通知データ
struct CombatPopupData {
    CombatPopupType type = CombatPopupType::None;
    int32_t killCount = 0;             //!< 1〜5 (Kill用)
    int32_t scoreGained = 0;           //!< 今回の獲得スコア / 変動量
    float remainingDisplayTime = 0.0f; //!< ポップ表示残時間（秒）
    bool isNew = false;
};

/// @brief 画面中央の特大バナー通知データ（ボスシールド破壊等）
struct CenterBannerData {
    std::wstring title;
    std::wstring subTitle;
    float remainingDisplayTime = 0.0f;
    float maxDisplayTime = 1.2f;
    Irufemi::Vector4 color = {1.0f, 0.85f, 0.2f, 1.0f};
    bool isNew = false;
};

/**
 * @class ScoreManagerComponent
 * @brief マルチロック一斉撃破ボーナス（Rez思想）とスコア統計を一元管理するモデルコンポーネント
 */
class ScoreManagerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    ScoreManagerComponent();
    ~ScoreManagerComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 開始処理を行う
    void Start() override;
    /// @brief 毎フレームの更新処理を行う
    void Update() override;
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;

    // --- イベントリスナー通知関数（戦闘アクターから呼ばれる疎結合API） ---
    /// @brief 敵撃破イベントを通知し、スコア加算・マルチキル集計を行う
    /// @param baseScore 基本スコア
    /// @param isMultiLock マルチロック撃破かどうか
    /// @param batchCount 同時撃破数
    void NotifyEnemyKilled(int32_t baseScore = 100, bool isMultiLock = false, int32_t batchCount = 1);
    /// @brief ガレキによる敵弾防御イベントを通知する
    void NotifyBulletBlocked();
    /// @brief ボスコアへのダメージイベントを通知する
    /// @param damage 与えたダメージ量
    void NotifyBossCoreDamaged(float damage);
    /// @brief プレイヤー被弾イベントを通知する
    void NotifyPlayerDamaged();

    // --- ゲッター（HUD表示およびリザルト集計用） ---
    /// @brief 現在スコア・累計撃破数・最大同時撃破数・セッション統計を取得する
    int32_t GetCurrentScore() const {
        return currentScore_;
    }
    int32_t GetTotalKills() const {
        return stats_.enemiesKilled;
    }
    int32_t GetMaxMultiKill() const {
        return stats_.maxMultiKill;
    }
    const GameplaySessionStats& GetStats() const {
        return stats_;
    }

    /// @brief 直近の戦闘ポップアップデータを取得
    const CombatPopupData& GetPopupData() const {
        return currentPopup_;
    }

    /// @brief 画面中央バナー通知データを取得
    const CenterBannerData& GetCenterBanner() const {
        return centerBanner_;
    }

    /// @brief 汎用戦闘ポップアップを発生させる
    void TriggerPopup(CombatPopupType type, int32_t scoreDelta = 0, float duration = 0.65f);

    /// @brief 画面中央の特大バナー通知を発生させる
    void TriggerCenterBanner(const std::wstring& title, const std::wstring& subTitle = L"",
                             const Irufemi::Vector4& color = {1.0f, 0.85f, 0.2f, 1.0f}, float duration = 1.2f);

    /// @brief アクティブな ScoreManagerComponent の静的インスタンスを取得する
    /// @return インスタンスへのポインタ（未登録時は nullptr）
    static ScoreManagerComponent* GetInstance();
    /// @brief シーンから ScoreManagerComponent を取得し、存在しない場合は自動生成して返す
    /// @param scene 検索・生成先のシーン
    /// @return ScoreManagerComponent へのポインタ
    static ScoreManagerComponent* GetOrCreate(Irufemi::BaseScene* scene);

private:
    /// @brief マルチキル集計ウィンドウを確定し、ボーナススコアとポップアップを反映する
    void FinalizeMultiKillBatch();
    /// @brief 同時撃破数に応じたマルチキルスコアを算出する
    /// @param count 同時撃破数
    /// @return 獲得スコア
    int32_t CalculateMultiKillScore(int32_t count) const;

    inline static ScoreManagerComponent* instance_ = nullptr;

    int32_t currentScore_ = 0;

    // 時間差投擲（0.15秒間隔）を吸収するマルチキル集計ウィンドウ
    float multiKillWindowTimer_ = 0.0f;
    int32_t pendingBatchKills_ = 0;
    float multiKillWindowDuration_ = 0.50f;

    // ゲームバランス・スコア配点パラメータ（外部化・エディタ調整対応）
    int32_t guardBonusScore_ = 50;
    int32_t damagePenaltyScore_ = 500;
    float bossCoreDamageMultiplier_ = 10.0f;
    std::vector<int32_t> multiKillScores_ = {100, 300, 700, 1500, 3500};

    CombatPopupData currentPopup_{};
    CenterBannerData centerBanner_{};
    GameplaySessionStats stats_{};
};
