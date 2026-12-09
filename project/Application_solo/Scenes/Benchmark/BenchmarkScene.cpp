#include "Scenes/Benchmark/BenchmarkScene.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Camera/Camera.h"
#include "Renderer/Camera/CameraManager.h"
#include "Renderer/Data/DirectionalLight.h"
#include "Scenes/Benchmark/GpuDrivenVirtualEntityBenchmarkCase.h"
#include "Scenes/Benchmark/LegacyCpuCullingBatchBenchmarkCase.h"
#include "Scenes/Benchmark/LegacyOopObjectsBenchmarkCase.h"
#include "Scenes/Benchmark/RenderGraphAliasingBenchmarkCase.h"
#include <cstdint>

namespace {

// 再現性確保用の固定カメラパラメータ
const Irufemi::Vector3 kFixedCameraTranslate = {0.0f, 18.0f, -75.0f};
const Irufemi::Vector3 kFixedCameraRotate = {0.15f, 0.0f, 0.0f};

// 再現性確保用の固定平行光源パラメータ
const Irufemi::Vector4 kFixedLightColor = {1.0f, 1.0f, 1.0f, 1.0f};
const Irufemi::Vector3 kFixedLightDirection = {0.3f, -0.8f, 0.5f};
constexpr float kFixedLightIntensity = 1.2f;

// ベンチマークスイートのオブジェクト数設定
constexpr uint32_t kStandardDensityObjectCount = 100;
constexpr uint32_t kMediumScaleObjectCount = 1000;
constexpr uint32_t kLargeScaleObjectCount = 10000;
constexpr uint32_t kRenderGraphBackgroundObjectCount = 1000;

} // namespace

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

void BenchmarkScene::Initialize(Irufemi::IrufemiEngine* engine) {
    Irufemi::BaseScene::Initialize(engine);

    SetupFixedCameraAndLighting();
    RegisterDefaultSuite();

    runner_.Start(engine_, this, nextConfig_);
}

void BenchmarkScene::Update() {
    Irufemi::BaseScene::Update();

    if (!engine_) {
        return;
    }
    runner_.Update(engine_->GetRealDeltaTime());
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
            cam->SetTranslate(kFixedCameraTranslate);
            cam->SetRotate(kFixedCameraRotate);
            cam->UpdateMatrix();
        }
    }

    // 平行光源も固定条件へ統一
    if (auto* dirLight = GetDirectionalLight()) {
        dirLight->color = kFixedLightColor;
        dirLight->direction = kFixedLightDirection;
        dirLight->intensity = kFixedLightIntensity;
    }
}

void BenchmarkScene::RegisterDefaultSuite() {
    // 1. 大量オブジェクト3段階比較（1,000体 / 10,000体）＋ 実ゲーム標準密度（100体）
    runner_.AddCase(std::make_unique<GpuDrivenVirtualEntityBenchmarkCase>(kStandardDensityObjectCount));
    runner_.AddCase(std::make_unique<LegacyOopObjectsBenchmarkCase>(kMediumScaleObjectCount));
    runner_.AddCase(std::make_unique<LegacyCpuCullingBatchBenchmarkCase>(kMediumScaleObjectCount));
    runner_.AddCase(std::make_unique<GpuDrivenVirtualEntityBenchmarkCase>(kMediumScaleObjectCount));
    runner_.AddCase(std::make_unique<LegacyOopObjectsBenchmarkCase>(kLargeScaleObjectCount));
    runner_.AddCase(std::make_unique<LegacyCpuCullingBatchBenchmarkCase>(kLargeScaleObjectCount));
    runner_.AddCase(std::make_unique<GpuDrivenVirtualEntityBenchmarkCase>(kLargeScaleObjectCount));

    // 2. RenderGraph 動的パスカリング ＆ PlacedResource メモリエイリアシング比較
    runner_.AddCase(std::make_unique<RenderGraphAliasingBenchmarkCase>(false, kRenderGraphBackgroundObjectCount));
    runner_.AddCase(std::make_unique<RenderGraphAliasingBenchmarkCase>(true, kRenderGraphBackgroundObjectCount));
}
