#include "Scenes/Benchmark/RenderGraphAliasingBenchmarkCase.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/PostProcess/PostProcessManager.h"

RenderGraphAliasingBenchmarkCase::RenderGraphAliasingBenchmarkCase(bool enableHeavyPostProcess, uint32_t objectCount)
    : enableHeavyPostProcess_(enableHeavyPostProcess), objectCount_(objectCount) {}

std::string RenderGraphAliasingBenchmarkCase::GetName() const {
    return enableHeavyPostProcess_ ? "RenderGraph_GravityPP_ON" : "RenderGraph_GravityPP_OFF";
}

std::string RenderGraphAliasingBenchmarkCase::GetNotes() const {
    return enableHeavyPostProcess_ ? "Pre-UI GravityDistortion + Bloom + DepthOfField + ToneMapping (Aliasing Active)"
                                   : "Pre-UI PostProcess OFF (Dynamic Pass Culling Verification)";
}

void RenderGraphAliasingBenchmarkCase::Setup(Irufemi::IrufemiEngine* engine, Irufemi::BaseScene* scene) {
    Teardown();
    engine_ = engine;

    sceneContent_ = std::make_unique<GpuDrivenVirtualEntityBenchmarkCase>(objectCount_);
    sceneContent_->Setup(engine, scene);

    if (engine_) {
        if (auto* ppMgr = engine_->GetPostProcessManager()) {
            ppMgr->ClearActiveModes(Irufemi::PostProcessManager::Layer::PreUI);
            if (enableHeavyPostProcess_) {
                // 本編の重力演出構成を RAII ハンドルで安全に有効化
                effectHandles_.push_back(ppMgr->ActivateScoped(Irufemi::PostProcessManager::Mode::GravityDistortion,
                                                               Irufemi::PostProcessManager::Layer::PreUI, 10));
                effectHandles_.push_back(ppMgr->ActivateScoped(Irufemi::PostProcessManager::Mode::Bloom,
                                                               Irufemi::PostProcessManager::Layer::PreUI, 20));
                effectHandles_.push_back(ppMgr->ActivateScoped(Irufemi::PostProcessManager::Mode::DepthOfField,
                                                               Irufemi::PostProcessManager::Layer::PreUI, 30));
                effectHandles_.push_back(ppMgr->ActivateScoped(Irufemi::PostProcessManager::Mode::ToneMapping,
                                                               Irufemi::PostProcessManager::Layer::PreUI, 40));
            }
            ppMgr->CommitPendingModes();
        }
    }
}

void RenderGraphAliasingBenchmarkCase::Update(float deltaTime) {
    if (sceneContent_) {
        sceneContent_->Update(deltaTime);
    }
}

void RenderGraphAliasingBenchmarkCase::Draw() {
    if (sceneContent_) {
        sceneContent_->Draw();
    }
}

void RenderGraphAliasingBenchmarkCase::Teardown() {
    // ScopedEffectHandle の破棄によりポストプロセス状態を確実に復元
    effectHandles_.clear();
    if (engine_) {
        if (auto* ppMgr = engine_->GetPostProcessManager()) {
            ppMgr->CommitPendingModes();
        }
    }
    if (sceneContent_) {
        sceneContent_->Teardown();
        sceneContent_.reset();
    }
    engine_ = nullptr;
}
