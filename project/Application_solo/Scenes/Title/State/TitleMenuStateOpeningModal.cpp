#include "Scenes/Title/State/TitleMenuStateOpeningModal.h"
#include "Scenes/Title/TitleMenuControllerComponent.h"
#include "UI/UISound.h"

void TitleMenuStateOpeningModal::Enter(TitleMenuControllerComponent* menu) {
    if (!menu) {
        return;
    }
    menu->ResetStateTimer();
    UISound::PlayDecide();
}

void TitleMenuStateOpeningModal::Update(TitleMenuControllerComponent* menu, float dt) {
    if (!menu) {
        return;
    }
    menu->UpdateOpeningModalAnimation(dt);
}

void TitleMenuStateOpeningModal::Exit(TitleMenuControllerComponent* /*menu*/) {
    // 強制中断時にキャンセルされたモーダルが誤って Push されないよう、
    // PushPendingModalScene() はアニメーション正常完了時（UpdateOpeningModalAnimation）で明示的に実行する
}
