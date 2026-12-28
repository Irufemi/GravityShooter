#pragma once
#include "Core/GameApplication.h"
#include "Framework/Component/Component.h"
#include "Combat/ScoreManagerComponent.h"
#include <string>
#include <memory>
#include <vector>

namespace Irufemi {
class SpriteRendererComponent;
}
namespace Irufemi {
class TextRendererComponent;
}

/**
 * @class ResultManagerComponent
 * @brief リザルト画面のスコア集計表示・ランク演出・装飾UIアニメーションを統括するコンポーネント
 */
class ResultManagerComponent : public Irufemi::Component {
public:
    /// @brief コンストラクタ・デストラクタ
    ResultManagerComponent() = default;
    ~ResultManagerComponent() override;

    /// @brief 初期化処理を行う
    void Initialize() override;
    /// @brief 毎フレームの演出進行・入力監視処理を行う
    void Update() override;
    /// @brief インスペクタ・シリアライズ対象のプロパティを登録する
    void OnRegisterProperties() override;
    /// @brief コンポーネント名を取得する
    /// @return コンポーネント名文字列
    std::string GetComponentName() const override {
        return "ResultManagerComponent";
    }

private:
    float timer_ = 0.0f;
    float resultDelayTime_ = 2.0f;
    float timeScaleResetDelayTime_ = 1.5f;   // スローモーションを解除するまでの時間
    float timeScaleRecoveryDuration_ = 0.5f; // スローモーションから等倍速に戻るまでの時間(イージング時間)
    bool canReturnToTitle_ = false;
    bool isExiting_ = false; // 多重入力・多重遷移ガード
    bool hasResetTimeScale_ = false;
    bool hasPlayedSnapSE_ = false;

    // イージング用状態変数
    bool isRecoveringTimeScale_ = false;
    float timeScaleRecoveryTimer_ = 0.0f;
    float startTimeScale_ = 0.0f;

    // プロパティ化してエディタで設定可能にする
    std::string nextSceneName_ = std::string(GameScenes::Title);
    float baseTitleScale_ = 48.0f;
    std::string fontId_ = "toro_glitch";

    /// @brief リザルト導入時のポストプロセス演出を適用する
    void ApplyEntryPostProcess();
    /// @brief リザルト導入ポストプロセスの進行度を更新する
    /// @param progress 演出進行度（0.0f〜1.0f）
    void UpdateEntryPostProcess(float progress);
    /// @brief リザルト導入ポストプロセスを解除する
    void RemoveEntryPostProcess();

    bool isPostProcessActive_ = false;
    bool hasWhiteFlash_ = false;

    std::weak_ptr<Irufemi::GameObject> darkBackdropObj_;
    std::weak_ptr<Irufemi::GameObject> pressSpaceObj_;

    // --- リザルト集計・統計＆ランク演出用 ---
    enum class ResultPhase {
        TitleSnap, //!< 0.0s〜0.45s: タイトル文字スナップ出現
        RollStats, //!< 0.45s〜1.45s: 統計行が順次カウントアップ開示 (se_data_sync)
        PreStamp,  //!< 1.45s〜1.60s: 一瞬の静寂・タメ
        StampRank, //!< 1.60s〜2.00s: ランク巨大スタンプ着弾 (se_rank_stamp)
        Ready      //!< 2.00s〜: リターン待機 (SPACE/Aでタイトルへ)
    };
    ResultPhase phase_ = ResultPhase::TitleSnap;
    float phaseTimer_ = 0.0f;

    GameplaySessionStats stats_{};
    std::wstring rankText_ = L"S";
    Irufemi::Vector4 rankColor_ = {1.0f, 0.85f, 0.2f, 1.0f};

    bool hasPlayedDataSyncSE_ = false;
    bool hasPlayedRankSE_ = false;

    // 統計行UIのGameObject保持
    struct StatRowUI {
        std::weak_ptr<Irufemi::GameObject> labelObj;
        std::weak_ptr<Irufemi::GameObject> valueObj;
        std::wstring targetValueStr;
    };
    std::vector<StatRowUI> statRows_;
    std::weak_ptr<Irufemi::GameObject> rankLabelObj_;
    std::weak_ptr<Irufemi::GameObject> rankValueObj_;

    // パネル階層コンテナおよび装飾オブジェクト
    std::weak_ptr<Irufemi::GameObject> panelContainerObj_;
    /**
     * @struct DecorSpriteUI
     * @brief フェード連動する装飾スプライトUIとその基準不透明度
     */
    struct DecorSpriteUI {
        std::weak_ptr<Irufemi::SpriteRendererComponent> sprite;
        float baseAlpha = 1.0f;
    };
    std::vector<DecorSpriteUI> panelDecorSprites_;

    /**
     * @struct DecorTextUI
     * @brief フェード連動する装飾テキストUIとその基準不透明度
     */
    struct DecorTextUI {
        std::weak_ptr<Irufemi::TextRendererComponent> text;
        float baseAlpha = 1.0f;
    };
    std::vector<DecorTextUI> panelDecorTexts_;

    /// @brief 統計表示用UIオブジェクト群を構築する
    void SetupStatsUI();
    /// @brief 統計項目のカウントアップロール演出を更新する
    /// @param dt 経過時間（秒）
    void UpdateStatsRoll(float dt);
    /// @brief ランク評価のスタンプ着弾演出を発火する
    void TriggerRankStamp();
    /// @brief 演出をスキップしてリターン待機状態（Ready）へ即時移行する
    void SkipToReady();
};
