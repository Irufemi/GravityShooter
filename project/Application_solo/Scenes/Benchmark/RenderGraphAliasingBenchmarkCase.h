#pragma once

#include "Core/Profiler/IBenchmarkCase.h"
#include "Renderer/PostProcess/PostProcessHandle.h"
#include "Scenes/Benchmark/GpuDrivenVirtualEntityBenchmarkCase.h"
#include <memory>
#include <vector>

/**
 * @class RenderGraphAliasingBenchmarkCase
 * @brief RenderGraph の多重重力ポストプロセス実行時の VRAM
 * エイリアシング削減率および動的パスカリング効果を計測するケース
 * @details 既存の PostProcessManager::ActivateScoped（RAII）を用いて重力歪み・Bloom・DoF・ToneMapping を
 *          安全に有効化・復元し、OFF vs ON でのパス数・バリア数・一時リソースVRAM削減率を計測します。
 */
class RenderGraphAliasingBenchmarkCase : public Irufemi::IBenchmarkCase {
public:
    /**
     * @brief コンストラクタ
     * @param[in] enableHeavyPostProcess true で多重重力ポストプロセス群を有効化、false
     * で完全OFF（動的パスカリング確認）
     * @param[in] objectCount 背景として描画するガレキ数（既定: 1000）
     */
    explicit RenderGraphAliasingBenchmarkCase(bool enableHeavyPostProcess, uint32_t objectCount = 1000);
    ~RenderGraphAliasingBenchmarkCase() override = default;

    std::string GetName() const override;
    std::string GetCategory() const override {
        return "RenderGraph";
    }
    uint32_t GetObjectCount() const override {
        return objectCount_;
    }

    void Setup(Irufemi::IrufemiEngine* engine, Irufemi::BaseScene* scene) override;
    void Update(float deltaTime) override;
    void Draw() override;
    void Teardown() override;
    std::string GetNotes() const override;

private:
    bool enableHeavyPostProcess_ = true;
    uint32_t objectCount_ = 1000;
    Irufemi::IrufemiEngine* engine_ = nullptr;
    std::unique_ptr<GpuDrivenVirtualEntityBenchmarkCase> sceneContent_;
    std::vector<Irufemi::ScopedEffectHandle> effectHandles_;
};
