#include "ClearScene.h"
#include "Framework/Scene/SceneManager.h"
#include "Irufemi.h"

// デストラクタ
ClearScene::~ClearScene() = default;

// 初期化
void ClearScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);
}

// 更新
void ClearScene::Update() {
    Irufemi::BaseScene::Update();

#if defined(_DEBUG) || defined(DEVELOPMENT)
    // F8キーで遷移テスト
    if (IsKeyPressed(VK_F8)) {
        if (engine_ && engine_->GetSceneManager()) {
            engine_->GetSceneManager()->TransitionTo("Select", Irufemi::SceneTransition::Type::Slide, 1.0f);
        }
    }
#endif
}

void ClearScene::Draw() {
    Irufemi::BaseScene::Draw();
}
