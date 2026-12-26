#include "Renderer/Pipeline/RenderGraph/MainTransparentPass.h"
#include <cstdint>
#include "Renderer/DrawManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/Fluid/FluidSimulation2D.h"
#include "RHI/DirectX12/ShadowMap.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"
#include "Renderer/Pipeline/RenderGraph/RenderPassUtils.h"
#include "RHI/DirectX12/RootSignatureConfig.h"
#include "Renderer/Data/RenderContext.h"
#include <algorithm>

namespace Irufemi {

void MainTransparentPass::Setup(RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
    auto* drawManager = rc.drawManager;
    auto* engine = rc.engine;

    if (drawManager) {
        if (auto shadowMap = drawManager->GetShadowMap()) {
            builder.RequireState(shadowMap->GetResource(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
        if (auto dx = drawManager->GetDxCommon()) {
            builder.RequireState(dx->GetDepthStencilResource(),
                                 D3D12_RESOURCE_STATE_DEPTH_READ | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
        // GPUParticleのリソースを読み取り専用として要求
        for (const auto& p : drawManager->GetGPUParticleQueue()) {
            if (p.particleResource) {
                builder.RequireState(p.particleResource, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                                                             D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            }
        }
    }

    if (engine) {
        // G-Bufferをレンダーターゲットとして要求
        if (auto tex = engine->GetMainRenderTexture()) {
            builder.RequireState(tex->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        if (auto tex = engine->GetEffectMaskTexture()) {
            builder.RequireState(tex->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        if (auto tex = engine->GetNormalTexture()) {
            builder.RequireState(tex->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        if (auto tex = engine->GetMaterialTexture()) {
            builder.RequireState(tex->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        if (auto tex = engine->GetVelocityTexture()) {
            builder.RequireState(tex->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        }

        // 半透明・水面膜等で参照される流体テクスチャをピクセルシェーダー読み取り状態として自動要求
        // Ping-Pong 実行後の面切替に依らず常に SRV 状態を保証するため両面を要求する
        if (auto fluid = engine->GetFluidSimulation()) {
            for (int32_t i = 0; i < 2; ++i) {
                if (auto* vel = fluid->GetVelocityResource(i)) {
                    builder.RequireState(vel, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                }
                if (auto* den = fluid->GetDensityResource(i)) {
                    builder.RequireState(den, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                }
            }
        }
    }
}

void MainTransparentPass::Execute(const Irufemi::RenderContext& rc) {
    auto* drawManager = rc.drawManager;
    auto* engine = rc.engine;
    if (!drawManager || !engine) {
        return;
    }
    auto cmdList = engine->GetCommandList();
    auto dxCommon = engine->GetDirectXCommon();
    auto* mainTex = engine->GetMainRenderTexture();
    auto* effectMaskTex = engine->GetEffectMaskTexture();
    if (!cmdList || !dxCommon || !mainTex || !effectMaskTex) {
        return;
    }

    // 1. ReadOnly DSV をセット (深度リソースの状態遷移は RenderGraph が自動管理)
    D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles[2] = {mainTex->GetRtvHandle(), effectMaskTex->GetRtvHandle()};
    D3D12_CPU_DESCRIPTOR_HANDLE readOnlyDsvHandle = dxCommon->GetReadOnlyDSVCPUDescriptorHandle();

    // Transparent 3D (Object3D PSO) は MRT (2 RTV) を使用する
    cmdList->OMSetRenderTargets(2, rtvHandles, false, &readOnlyDsvHandle);
    cmdList->SetGraphicsRootDescriptorTable(static_cast<UINT>(RootSlot::DepthMap), dxCommon->GetDepthSRVGPUHandle());

    RenderStateTracker tracker;

    auto ApplyAndDrawPacket = [&](const auto& p, auto drawFunc, bool isParticle, bool isLine, bool isDebugPrimitive,
                                  bool isGPUParticle = false) {
        auto applyDefault = [&]() {
            if (isParticle) {
                engine->ApplyPSO("Particle");
            } else if (isLine) {
                engine->ApplyPSO("LineBatch");
            } else if (isDebugPrimitive) {
                engine->ApplyPSO("DebugPrimitive");
            } else if (isGPUParticle) {
                engine->ApplyPSO("GpuParticle");
            } else {
                engine->ApplyPSO("Object3D");
            }
        };
        tracker.ApplyAndDraw(
            engine, p, applyDefault, [&](ID3D12PipelineState* pso) { drawManager->BindPSO(pso); }, drawFunc);
    };

    auto DrawWithPSO = [&](const auto& queue, auto drawFunc, bool isParticle = false, bool isLine = false,
                           bool isDebugPrimitive = false, bool isGPUParticle = false) {
        if (queue.empty()) {
            return;
        }
        tracker.Reset();
        for (const auto& p : queue) {
            ApplyAndDrawPacket(p, drawFunc, isParticle, isLine, isDebugPrimitive, isGPUParticle);
        }
    };

    auto DrawIndexedWithPSO = [&](const auto& queue, const auto& sortKeys, auto drawFunc, bool isParticle = false,
                                  bool isLine = false, bool isDebugPrimitive = false) {
        if (sortKeys.empty()) {
            return;
        }
        tracker.Reset();
        for (const auto& key : sortKeys) {
            ApplyAndDrawPacket(queue[key.packetIndex], drawFunc, isParticle, isLine, isDebugPrimitive);
        }
    };

    // 2.5 Stage BeforeTransparent (不透明完了後・半透明パーティクル前のカスタムパス)
    const auto& beforeTransparentQueue = drawManager->GetCustomPassQueue(Irufemi::RenderStage::BeforeTransparent);
    for (auto& func : beforeTransparentQueue) {
        func();
    }

    // 3. Transparent 3D (エフェクト・半透明) - MRT(2)が必要
    const auto& transparentQueue = drawManager->GetTransparent3DQueue(); // コピーを撤廃し参照渡し
    if (!transparentQueue.empty()) {
        sortKeys_.clear();
        sortKeys_.reserve(transparentQueue.size());
        for (uint32_t i = 0; i < static_cast<uint32_t>(transparentQueue.size()); ++i) {
            sortKeys_.push_back({transparentQueue[i].distanceToCamera, i});
        }

        // 8バイトの軽量キー配列のみをソート (Back-to-Front)
        std::sort(sortKeys_.begin(), sortKeys_.end(), [](const TransparentSortKey& a, const TransparentSortKey& b) {
            return a.distanceToCamera > b.distanceToCamera;
        });

        DrawIndexedWithPSO(
            transparentQueue, sortKeys_, [&](const auto& p) { drawManager->DrawStandard3D(p); }, false, false);
    }

    // 全て MRT(2) に対応済みのため、ここでは切り替えずにそのまま描画
    DrawWithPSO(
        drawManager->GetLineQueue(), [&](const auto& p) { drawManager->DrawLineInstanced(p); }, false, true, false);

    // 4.5 DebugPrimitive
    DrawWithPSO(
        drawManager->GetDebugPrimitiveQueue(), [&](const auto& p) { drawManager->DrawDebugPrimitive(p); }, false, false,
        true);

    // 6. GPU Particles
    DrawWithPSO(
        drawManager->GetGPUParticleQueue(), [&](const auto& p) { drawManager->DrawGPUParticle(p); }, false, false,
        false, true);
    // 7. Irufemi::Voxel Particles
    const auto& voxelParticleQueue = drawManager->GetVoxelParticleQueue();
    if (!voxelParticleQueue.empty()) {
        for (const auto& p : voxelParticleQueue) {
            drawManager->DrawVoxelParticle(p);
        }
    }
}

} // namespace Irufemi
