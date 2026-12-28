#pragma once

#include "ITitleLaunchState.h"

/**
 * @class TitleLaunchStateAccelerate
 * @brief [Phase 2: 咆哮] アフターバーナー点火・急加速・動的FOVフェーズ
 * @details 0.95s〜2.75s の間に臨界蓄圧（マイクロフリーズ・身震い）、
 *          臨界解放マイルストーン発火、自機の4次急加速突進および動的FOVを制御します。
 */
class TitleLaunchStateAccelerate : public ITitleLaunchState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleLaunchStateAccelerate() = default;
    ~TitleLaunchStateAccelerate() override = default;

    /// @brief 急加速フェーズ開始時の初期化を行う
    /// @param director 対象のディレクターコンポーネント
    void Enter(TitleSceneDirectorComponent* director) override;
    /// @brief 臨界蓄圧・解放・4次急加速および動的FOVを更新する
    /// @param director 対象のディレクターコンポーネント
    /// @param dt デルタタイム（秒）
    void Update(TitleSceneDirectorComponent* director, float dt) override;
    /// @brief 現在のステートタイプ（Accelerate）を取得する
    TitleLaunchStateType GetStateType() const override {
        return TitleLaunchStateType::Accelerate;
    }
};
