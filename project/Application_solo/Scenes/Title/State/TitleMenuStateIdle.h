#pragma once
#include "Scenes/Title/State/ITitleMenuState.h"

/**
 * @class TitleMenuStateIdle
 * @brief 通常待機ステート（ホバー・ナビゲーション入力受付中）
 */
class TitleMenuStateIdle : public ITitleMenuState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleMenuStateIdle() = default;
    ~TitleMenuStateIdle() override = default;

    /// @brief 通常待機状態開始時のボタンスケール初期化を行う
    /// @param menu 対象のタイトルメニューコントローラー
    void Enter(TitleMenuControllerComponent* menu) override;
    /// @brief ナビゲーション・決定入力およびボタンビジュアルを更新する
    /// @param menu 対象のタイトルメニューコントローラー
    /// @param dt デルタタイム（秒）
    void Update(TitleMenuControllerComponent* menu, float dt) override;
    /// @brief 通常待機状態終了時の後処理を行う
    /// @param menu 対象のタイトルメニューコントローラー
    void Exit(TitleMenuControllerComponent* menu) override;

    /// @brief 現在のステートタイプ（Idle）を取得する
    TitleMenuStateType GetStateType() const override {
        return TitleMenuStateType::Idle;
    }
};
