#include "Scenes/Title/State/TitleMenuStateLaunching.h"
#include "Scenes/Title/TitleMenuControllerComponent.h"

void TitleMenuStateLaunching::Enter(TitleMenuControllerComponent* menu) {
    if (!menu) {
        return;
    }
    // 白飛びフラッシュは行わず、暗黒宇宙とスラスター噴流・流体のコントラストを維持したまま出撃演出へ移行
    menu->StartDismissAnimation();
    menu->TriggerLaunchSequence();
}

void TitleMenuStateLaunching::Update(TitleMenuControllerComponent* menu, float dt) {
    if (!menu) {
        return;
    }
    menu->UpdateDismissAnimation(dt);
}

void TitleMenuStateLaunching::Exit(TitleMenuControllerComponent* /*menu*/) {}
