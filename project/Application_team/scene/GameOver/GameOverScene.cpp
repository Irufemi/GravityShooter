#include "GameOverScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Irufemi.h"

// デストラクタ
GameOverScene::~GameOverScene() = default;

// 初期化
void GameOverScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);
}

// 更新
void GameOverScene::Update() {
    Irufemi::BaseScene::Update();

#if defined(_DEBUG) || defined(DEVELOPMENT)
    // F8キーで遷移テスト
    if (IsKeyPressed(VK_F8)) {
        if (engine_ && engine_->GetSceneManager()) {
            engine_->GetSceneManager()->TransitionTo("Title", Irufemi::SceneTransition::Type::Slide, 1.0f);
        }
    }
#endif
}

void GameOverScene::Draw() {
    Irufemi::BaseScene::Draw();
}
