#pragma once
#include "Scenes/Title/State/ITitleMenuState.h"

/**
 * @class TitleMenuStateOpeningModal
 * @brief モーダル決定演出ステート（Click Punch・フェード・PushScene発火）
 */
class TitleMenuStateOpeningModal : public ITitleMenuState {
public:
    /// @brief コンストラクタ・デストラクタ
    TitleMenuStateOpeningModal() = default;
    ~TitleMenuStateOpeningModal() override = default;

    /// @brief モーダル決定演出タイマーを初期化する
    /// @param menu 対象のタイトルメニューコントローラー
    void Enter(TitleMenuControllerComponent* menu) override;
    /// @brief 決定押し込みアニメーションを更新し完了後にモーダルシーンをPushする
    /// @param menu 対象のタイトルメニューコントローラー
    /// @param dt デルタタイム（秒）
    void Update(TitleMenuControllerComponent* menu, float dt) override;
    /// @brief モーダル決定演出状態終了時の後処理を行う
    /// @param menu 対象のタイトルメニューコントローラー
    void Exit(TitleMenuControllerComponent* menu) override;

    /// @brief 現在のステートタイプ（OpeningModal）を取得する
    TitleMenuStateType GetStateType() const override {
        return TitleMenuStateType::OpeningModal;
    }
};
