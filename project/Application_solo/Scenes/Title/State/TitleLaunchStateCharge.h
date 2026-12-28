#pragma once

#include "ITitleLaunchState.h"
#include <memory>

namespace Irufemi {
class GameObject;
}

/**
 * @class TitleLaunchStateCharge
 * @brief [Phase 1: 蓄勢] 出撃エネルギー充填・重力収束フェーズ
 * @details 0.00s〜0.95s の間に自機の沈み込みと水平整流、ガレキの収束、
 *          BGMフェードアウトおよびチャージSE再生を制御します。
 */
class TitleLaunchStateCharge : public ITitleLaunchState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleLaunchStateCharge() = default;
    ~TitleLaunchStateCharge() override = default;

    /// @brief 蓄勢フェーズ開始時のチャージSE再生・姿勢遷移を開始する
    /// @param director 対象のディレクターコンポーネント
    void Enter(TitleSceneDirectorComponent* director) override;
    /// @brief 沈み込み・水平整流・ガレキ収束・BGMフェードを更新する
    /// @param director 対象のディレクターコンポーネント
    /// @param dt デルタタイム（秒）
    void Update(TitleSceneDirectorComponent* director, float dt) override;
    /// @brief 現在のステートタイプ（Charge）を取得する
    TitleLaunchStateType GetStateType() const override {
        return TitleLaunchStateType::Charge;
    }

private:
    std::weak_ptr<Irufemi::GameObject> bgmPlayerObj_; ///< Enter時にキャッシュしたBGMPlayer参照
};
