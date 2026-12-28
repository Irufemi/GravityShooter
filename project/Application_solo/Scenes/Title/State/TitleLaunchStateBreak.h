#pragma once

#include "ITitleLaunchState.h"

/**
 * @class TitleLaunchStateBreak
 * @brief [Phase 3: 突破] 超光速離脱・消滅フェーズ
 * @details 2.75s〜4.05s の間に自機が超高速で画面奥へ離脱し、
 *          スケールを光の点へ縮小させながらFOVを通常値へ復帰させます。
 */
class TitleLaunchStateBreak : public ITitleLaunchState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleLaunchStateBreak() = default;
    ~TitleLaunchStateBreak() override = default;

    /// @brief 重力の壁突破フェーズ開始時の衝撃波・演出を発火する
    /// @param director 対象のディレクターコンポーネント
    void Enter(TitleSceneDirectorComponent* director) override;
    /// @brief 超高速離脱とFOV復帰を更新し余韻フェーズへ遷移する
    /// @param director 対象のディレクターコンポーネント
    /// @param dt デルタタイム（秒）
    void Update(TitleSceneDirectorComponent* director, float dt) override;
    /// @brief 現在のステートタイプ（Break）を取得する
    TitleLaunchStateType GetStateType() const override {
        return TitleLaunchStateType::Break;
    }
};
