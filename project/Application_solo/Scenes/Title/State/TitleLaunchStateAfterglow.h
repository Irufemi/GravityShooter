#pragma once

#include "ITitleLaunchState.h"

/**
 * @class TitleLaunchStateAfterglow
 * @brief [Phase 4: 余韻] 残光・静寂・暗転フェーズ
 * @details 4.05s〜4.50s の間に自機消失後の静寂の中でガレキを整流し、
 *          InGame シーンへのフェードアウト遷移を発火します。
 */
class TitleLaunchStateAfterglow : public ITitleLaunchState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleLaunchStateAfterglow() = default;
    ~TitleLaunchStateAfterglow() override = default;

    /// @brief 余韻フェーズ開始時の初期化を行う
    /// @param director 対象のディレクターコンポーネント
    void Enter(TitleSceneDirectorComponent* director) override;
    /// @brief 残光・静寂演出を更新しシーン遷移を発火する
    /// @param director 対象のディレクターコンポーネント
    /// @param dt デルタタイム（秒）
    void Update(TitleSceneDirectorComponent* director, float dt) override;
    /// @brief 現在のステートタイプ（Afterglow）を取得する
    TitleLaunchStateType GetStateType() const override {
        return TitleLaunchStateType::Afterglow;
    }
};
