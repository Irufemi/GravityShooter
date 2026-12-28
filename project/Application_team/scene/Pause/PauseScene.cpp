#include "PauseScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Irufemi.h"

// デストラクタ
PauseScene::~PauseScene() = default;

// 初期化
void PauseScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);
}

// 更新
void PauseScene::Update() {
    Irufemi::BaseScene::Update();

#if defined(_DEBUG) || defined(DEVELOPMENT)
    // F8キーで遷移テスト
    if (IsKeyPressed(VK_F8)) {
        if (engine_ && engine_->GetSceneManager()) {
            engine_->GetSceneManager()->TransitionTo("Clear", Irufemi::SceneTransition::Type::Slide, 1.0f);
        }
    }
#endif
}

void PauseScene::Draw() {
    Irufemi::BaseScene::Draw();
}
