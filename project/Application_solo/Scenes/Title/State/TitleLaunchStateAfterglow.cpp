#include "TitleLaunchStateAfterglow.h"
#include "Scenes/Title/TitleSceneDirectorComponent.h"
#include "Scenes/Title/TitleCosmicNebulaComponent.h"
#include "Framework/GameObject/GameObject.h"

void TitleLaunchStateAfterglow::Enter(TitleSceneDirectorComponent* director) {
    if (!director) {
        return;
    }

    // 自機を画面外へ退避（Breakの極小収縮を経て完全消失）
    if (auto ship = director->GetShipObject().lock()) {
        ship->SetActive(false);
    }

    // 星雲特異点のインプロージョン最大崩壊状態を維持（暗転完了へシームレスに合流）
    if (auto nebulaComp = director->GetNebulaComponent()) {
        nebulaComp->SetCollapseProgress(1.0f);
        nebulaComp->SetSwirlMultiplier(4.5f);
    }

    // 安全弁: Break側で未発火だった場合は即座に重力特異点跳躍（暗転）を発火
    if (!director->HasTriggeredSceneTransition()) {
        director->TriggerSceneTransition();
    }
}

void TitleLaunchStateAfterglow::Update(TitleSceneDirectorComponent* director, float dt) {
    if (!director) {
        return;
    }

    auto asteroids = director->GetAsteroidInstances();

    // 暗転完了（シーン切り替え）までの短い余韻中、UpdateAsteroidSimulation() で除外されている
    // 爆風適用済みの小惑星のみ固有のタンブリング速度で自然な自転を継続
    for (auto& ast : asteroids) {
        if (ast.currentScale.x <= 0.0f) {
            continue;
        }
        if (ast.blastVelocity.x != 0.0f || ast.blastVelocity.y != 0.0f || ast.blastVelocity.z != 0.0f) {
            ast.rotation.x += dt * ast.tumbleSpeed.x;
            ast.rotation.y += dt * ast.tumbleSpeed.y;
            ast.rotation.z += dt * ast.tumbleSpeed.z;
        }
    }
}
