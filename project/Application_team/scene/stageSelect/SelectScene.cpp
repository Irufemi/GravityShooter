#include "SelectScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Irufemi.h"

// デストラクタ
SelectScene::~SelectScene() = default;

// 初期化
void SelectScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);
}

// 更新
void SelectScene::Update() {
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

void SelectScene::Draw() {
    Irufemi::BaseScene::Draw();
}
