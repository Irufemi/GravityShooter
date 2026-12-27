#include "Scenes/Result/ResultScene.h"
#include "Core/ResultManagerComponent.h"
#include "Framework/GameObject/GameObject.h"
#include "Framework/Component/TransformComponent.h"
#include "Engine/Irufemi.h"

// ライフサイクル管理と状態クリーンアップ
// ※ sIsClearPending は Initialize() でワンタイム消費済みのため、破棄時に次回分の保留フラグを誤消去しない
ResultScene::~ResultScene() {
    sCurrentSessionClear = false;
    isClearResult_ = false;
}

void ResultScene::OnExit() {
    Irufemi::BaseScene::OnExit();
    sCurrentSessionClear = false;
}

void ResultScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);

    // 静的保留フラグからインスタンス状態へ引き渡し、静的フラグはワンタイム消費して初期化（状態残留防止）
    isClearResult_ = sIsClearPending;
    sCurrentSessionClear = isClearResult_;
    sIsClearPending = false;

    // 本来は "Result.json" などから DataDriven にロードすべきですが、
    // 今回は空のシーンに対して、UI・進行を管理する ResultManagerComponent を持った
    // GameObject を一つだけ生成して配置します。
    auto managerObj = std::make_shared<Irufemi::GameObject>("ResultManager");
    AddGameObject(managerObj);

    auto t = managerObj->GetTransform();
    if (t) {
        float centerX = engine_ ? (engine_->GetGameResolution().x * 0.5f) : 640.0f;
        t->SetPosition({centerX, 85.0f, 0.0f});
    }

    // ResultManagerComponent にすべてのロジックを委譲する
    managerObj->AddComponent<ResultManagerComponent>();

    managerObj->Initialize();
}
