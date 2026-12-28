#pragma once
#include "Scenes/Title/State/ITitleMenuState.h"

/**
 * @class TitleMenuStateLaunching
 * @brief 出撃演出ステート（白光フラッシュ＆ディスミス拡散 ➔ InGame遷移）
 */
class TitleMenuStateLaunching : public ITitleMenuState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleMenuStateLaunching() = default;
    ~TitleMenuStateLaunching() override = default;

    /// @brief 出撃決定演出と出撃シーケンスを開始する
    /// @param menu 対象のタイトルメニューコントローラー
    void Enter(TitleMenuControllerComponent* menu) override;
    /// @brief UIディゾルブ拡散アニメーションを更新する
    /// @param menu 対象のタイトルメニューコントローラー
    /// @param dt デルタタイム（秒）
    void Update(TitleMenuControllerComponent* menu, float dt) override;
    /// @brief 出撃演出状態終了時の後処理を行う
    /// @param menu 対象のタイトルメニューコントローラー
    void Exit(TitleMenuControllerComponent* menu) override;

    /// @brief 現在のステートタイプ（Launching）を取得する
    TitleMenuStateType GetStateType() const override {
        return TitleMenuStateType::Launching;
    }
};
