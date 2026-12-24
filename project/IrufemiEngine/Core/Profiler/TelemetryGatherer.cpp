#include "Core/Profiler/TelemetryGatherer.h"
#include "Core/Profiler/TelemetrySender.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/System/ThreadPool.h"
#include "Renderer/System/ParticleGPU/GPUParticleManager.h"
#include "Renderer/System/VoxelParticle/VoxelParticleManager.h"
#include "Core/Profiler/GpuProfiler.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Framework/Component/VirtualEntity/VirtualEntityManagerComponent.h"

namespace Irufemi {

void TelemetryGatherer::RegisterMetric(const std::string& name, std::function<float()> fetcher) {
    metrics_.push_back({name, std::move(fetcher)});
    if (sender_) {
        metricIds_.push_back(sender_->RegisterScalarMetric(name));
    }
    valueScratch_.resize(metrics_.size(), 0.0f);
}

void TelemetryGatherer::Initialize(IrufemiEngine* engine) {
    if (!engine) {
        return;
    }
    metrics_.clear();
    metricIds_.clear();
    valueScratch_.clear();
    sender_ = engine->GetTelemetrySender();

    // ==========================================
    // System Metrics
    // ==========================================
    RegisterMetric("System/FPS", [engine]() { return engine->GetEmaFps(); });

    RegisterMetric("System/FrameTime_ms", [engine]() { return engine->GetRealDeltaTime() * 1000.0f; });

    RegisterMetric("System/CPU_Time_ms", [engine]() { return engine->GetPureCpuTimeMs(); });

    RegisterMetric("System/GPU_Time_ms", [engine]() {
        if (auto* dx = engine->GetDirectXCommon()) {
            if (auto* profiler = dx->GetGpuProfiler()) {
                return profiler->GetLastFrameGpuTimeMs();
            }
        }
        return 0.0f;
    });

    // ==========================================
    // Thread Pool Metrics
    // ==========================================
    RegisterMetric("System/ThreadPool_Active", [engine]() -> float {
        if (auto* tp = engine->GetThreadPool()) {
            return static_cast<float>(tp->GetActiveThreadCount());
        }
        return 0.0f;
    });

    RegisterMetric("System/ThreadPool_Queued", [engine]() -> float {
        if (auto* tp = engine->GetThreadPool()) {
            return static_cast<float>(tp->GetQueuedTaskCount());
        }
        return 0.0f;
    });

    // ==========================================
    // Entity Metrics
    // ==========================================
    RegisterMetric("System/VirtualEntities_Active", []() -> float {
        return static_cast<float>(VirtualEntityManagerComponent::GetTotalActiveVirtualInstances());
    });

    // ==========================================
    // Particle Metrics
    // ==========================================
    RegisterMetric("GPU_Particle/Active_Systems", [engine]() -> float {
        if (auto* gpm = engine->GetGPUParticleManager()) {
            return static_cast<float>(gpm->GetActiveSystemCount());
        }
        return 0.0f;
    });

    RegisterMetric("GPU_Particle/Total_Emitters", [engine]() -> float {
        if (auto* gpm = engine->GetGPUParticleManager()) {
            return static_cast<float>(gpm->GetTotalEmittersUsed());
        }
        return 0.0f;
    });

    RegisterMetric("Voxel_Particle/Active_Systems", [engine]() -> float {
        if (auto* vpm = engine->GetVoxelParticleManager()) {
            return static_cast<float>(vpm->GetActiveSystemCount());
        }
        return 0.0f;
    });

    RegisterMetric("Voxel_Particle/Total_Emitters", [engine]() -> float {
        if (auto* vpm = engine->GetVoxelParticleManager()) {
            return static_cast<float>(vpm->GetTotalEmittersUsed());
        }
        return 0.0f;
    });
}

void TelemetryGatherer::DispatchAll() {
    if (!sender_) {
        return;
    }

    if (metricIds_.size() != metrics_.size()) {
        metricIds_.clear();
        metricIds_.reserve(metrics_.size());
        for (const auto& metric : metrics_) {
            metricIds_.push_back(sender_->RegisterScalarMetric(metric.name));
        }
    }

    valueScratch_.resize(metrics_.size());
    for (size_t i = 0; i < metrics_.size(); ++i) {
        valueScratch_[i] = metrics_[i].fetcher();
    }

    // 1回のロックでフラット配列を更新し、送信スレッドへフレーム終了を通知
    sender_->UpdateScalarMetricsAndFlush(metricIds_, valueScratch_);
}

} // namespace Irufemi
