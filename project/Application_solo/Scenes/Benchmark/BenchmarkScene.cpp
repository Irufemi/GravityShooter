#include "Scenes/Benchmark/BenchmarkScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Data/DirectionalLight.h"
#include "Scenes/Benchmark/GpuDrivenVirtualEntityBenchmarkCase.h"
#include "Scenes/Benchmark/LegacyCpuCullingBatchBenchmarkCase.h"
#include "Scenes/Benchmark/LegacyOopObjectsBenchmarkCase.h"
#include "Scenes/Benchmark/RenderGraphAliasingBenchmarkCase.h"

Irufemi::BenchmarkConfig BenchmarkScene::nextConfig_{};

BenchmarkScene::~BenchmarkScene() {
    runner_.Stop();
}

void BenchmarkScene::ConfigureNextRun(const Irufemi::BenchmarkConfig& config) {
    nextConfig_ = config;
}

const Irufemi::BenchmarkConfig& BenchmarkScene::GetConfiguredRun() {
    return nextConfig_;
}

void BenchmarkScene::Initialize(IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);

    SetupFixedCameraAndLighting();
    RegisterDefaultSuite();

    runner_.Start(engine_, this, nextConfig_);
}

void BenchmarkScene::Update() {
    Irufemi::BaseScene::Update();

    const float dt = engine_ ? engine_->GetRealDeltaTime() : (1.0f / 60.0f);
    runner_.Update(dt);
}

void BenchmarkScene::Draw() {
    Irufemi::BaseScene::Draw();
    runner_.Draw();
}

void BenchmarkScene::Finalize() {
    runner_.Stop();
    Irufemi::BaseScene::Finalize();
}

void BenchmarkScene::SetupFixedCameraAndLighting() {
    if (!engine_) {
        return;
    }

    // 再現性確保のためカメラ位置・姿勢を完全固定
    if (auto* camMgr = engine_->GetCameraManager()) {
        if (auto* cam = camMgr->GetActiveCamera()) {
            cam->SetTranslate({0.0f, 18.0f, -75.0f});
            cam->SetRotate({0.15f, 0.0f, 0.0f});
            cam->UpdateMatrix();
        }
    }

    // 平行光源も固定条件へ統一
    if (auto* dirLight = GetDirectionalLight()) {
        dirLight->color = {1.0f, 1.0f, 1.0f, 1.0f};
        dirLight->direction = {0.3f, -0.8f, 0.5f};
        dirLight->intensity = 1.2f;
    }
}

void BenchmarkScene::RegisterDefaultSuite() {
    // 1. 大量オブジェクト3段階比較（1,000体 / 10,000体）＋ 実ゲーム標準密度（100体）
    runner_.AddCase(std::make_unique<GpuDrivenVirtualEntityBenchmarkCase>(100));
    runner_.AddCase(std::make_unique<LegacyOopObjectsBenchmarkCase>(1000));
    runner_.AddCase(std::make_unique<LegacyCpuCullingBatchBenchmarkCase>(1000));
    runner_.AddCase(std::make_unique<GpuDrivenVirtualEntityBenchmarkCase>(1000));
    runner_.AddCase(std::make_unique<LegacyOopObjectsBenchmarkCase>(10000));
    runner_.AddCase(std::make_unique<LegacyCpuCullingBatchBenchmarkCase>(10000));
    runner_.AddCase(std::make_unique<GpuDrivenVirtualEntityBenchmarkCase>(10000));

    // 2. RenderGraph 動的パスカリング ＆ PlacedResource メモリエイリアシング比較
    runner_.AddCase(std::make_unique<RenderGraphAliasingBenchmarkCase>(false, 1000));
    runner_.AddCase(std::make_unique<RenderGraphAliasingBenchmarkCase>(true, 1000));
}
