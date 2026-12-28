#pragma once
#include "Scenes/Title/State/ITitleMenuState.h"

/**
 * @class TitleMenuStateSuspended
 * @brief 背面休眠ステート（モーダル表示中のメニュー非表示＆入力停止）
 */
class TitleMenuStateSuspended : public ITitleMenuState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleMenuStateSuspended() = default;
    ~TitleMenuStateSuspended() override = default;

    /// @brief 背面休眠時にメニューUIと仮想カーソルを非表示にする
    /// @param menu 対象のタイトルメニューコントローラー
    void Enter(TitleMenuControllerComponent* menu) override;
    /// @brief 背面休眠中の更新処理（入力待機停止）
    /// @param menu 対象のタイトルメニューコントローラー
    /// @param dt デルタタイム（秒）
    void Update(TitleMenuControllerComponent* menu, float dt) override;
    /// @brief 背面休眠解除時にメニューUIを再表示する
    /// @param menu 対象のタイトルメニューコントローラー
    void Exit(TitleMenuControllerComponent* menu) override;

    /// @brief 現在のステートタイプ（Suspended）を取得する
    TitleMenuStateType GetStateType() const override {
        return TitleMenuStateType::Suspended;
    }
};
