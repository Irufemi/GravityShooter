#include "Renderer/PostProcess/Effects/KawaseBlurEffect.h"
#include <cstdint>
#include "Renderer/PostProcess/Effects/PostProcessEffectUtils.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraph.h"
#include "RHI/DirectX12/ShaderManager.h"
#include "Renderer/Data/RenderContext.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Renderer/DrawManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/ErrorUtility.h"
#include "RHI/DirectX12/RenderTexture.h"
#include "RHI/DirectX12/DirectXUtils.h"
#include <algorithm>
#include <string>

namespace Irufemi {

void KawaseBlurEffect::Initialize(ID3D12Device* device, DirectXCommon* dxCommon, ID3D12RootSignature* rootSig,
                                  D3D12_SHADER_BYTECODE vsBytecode, DXGI_FORMAT rtvFormat) {
    if (!device || !dxCommon || !rootSig || !vsBytecode.pShaderBytecode) {
        return;
    }

    dxCommon_ = dxCommon;

    // 1. マルチバッファ対応定数バッファの生成
    constantBuffer_.Initialize(dxCommon_);
    constantBuffer_.UpdateAll(params_);

    // 2. 専用PSOの生成
    auto* shaderManager = dxCommon_->GetShaderManager();
    if (!shaderManager) {
        return;
    }

    ShaderCompileOptions options;
#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    options.isDebug = true;
#endif
    auto kawaseDownPS = shaderManager->GetOrCompile(L"DualKawaseDownsample.PS.hlsl", options);
    auto kawaseUpPS = shaderManager->GetOrCompile(L"DualKawaseUpsample.PS.hlsl", options);

    if (kawaseDownPS && kawaseUpPS) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC kwDesc{};
        kwDesc.pRootSignature = rootSig;
        kwDesc.VS = vsBytecode;
        kwDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        kwDesc.SampleMask = UINT_MAX;
        kwDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        kwDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        kwDesc.RasterizerState.DepthClipEnable = TRUE;
        kwDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        kwDesc.NumRenderTargets = 1;
        kwDesc.SampleDesc.Count = 1;

        HRESULT hr = S_OK;
        kwDesc.RTVFormats[0] = rtvFormat;
        kwDesc.PS = {kawaseDownPS->GetBufferPointer(), kawaseDownPS->GetBufferSize()};
        hr = device->CreateGraphicsPipelineState(&kwDesc, IID_PPV_ARGS(&downsamplePSO_));
        IRUFEMI_ASSERT_HR(hr, "KawaseBlurEffect: Failed to create downsamplePSO_");

        kwDesc.PS = {kawaseUpPS->GetBufferPointer(), kawaseUpPS->GetBufferSize()};
        hr = device->CreateGraphicsPipelineState(&kwDesc, IID_PPV_ARGS(&upsamplePSO_));
        IRUFEMI_ASSERT_HR(hr, "KawaseBlurEffect: Failed to create upsamplePSO_");

        kwDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        hr = device->CreateGraphicsPipelineState(&kwDesc, IID_PPV_ARGS(&finalUpsamplePSO_));
        IRUFEMI_ASSERT_HR(hr, "KawaseBlurEffect: Failed to create finalUpsamplePSO_");
    }
}

void KawaseBlurEffect::DeclareResources(RenderGraphBuilder& builder, const D3D12_RESOURCE_DESC& baseDesc) {
    // 各ミップレベル（1/2 ずつ縮小）の一時レンダーターゲットを RenderGraph に宣言する
    D3D12_RESOURCE_DESC kwDesc = baseDesc;
    kwDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    for (int32_t i = 0; i < PostProcessManager::kMaxKawaseIterations; ++i) {
        kwDesc.Width = (std::max<UINT64>)(1, kwDesc.Width / 2);
        kwDesc.Height = (std::max<UINT>)(1, kwDesc.Height / 2);
        std::string name = "PP_Kawase_" + std::to_string(i);
        handles_[i] = builder.CreateTransientResource(name, kwDesc);
        builder.RequireTransientState(handles_[i], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
}

void KawaseBlurEffect::ResolveResources(RenderGraph* renderGraph) {
    // 宣言した一時リソースハンドルから実際の RenderTexture ポインタを解決する
    if (renderGraph) {
        for (int32_t i = 0; i < PostProcessManager::kMaxKawaseIterations; ++i) {
            textures_[i] =
                (handles_[i] != kInvalidHandle) ? renderGraph->GetTransientRenderTexture(handles_[i]) : nullptr;
        }
    }
}

void KawaseBlurEffect::Render(const PostProcessRenderContext& context) {
    auto* manager = context.manager;
    auto* commandList = context.commandList;
    auto* currentSource = context.sourceTexture;
    D3D12_CPU_DESCRIPTOR_HANDLE targetHandle = context.targetRtv;
    bool writeToScreen = context.writeToScreen;

    int32_t iterations = (std::min)(PostProcessManager::kMaxKawaseIterations, (std::max)(1, params_.iterationCount));
    RenderTexture* prevSource = currentSource;

    // パラメータを現在フレームの定数バッファへ同期
    D3D12_GPU_VIRTUAL_ADDRESS cbvGpuAddress = 0;
    if (dxCommon_ && constantBuffer_.IsInitialized()) {
        const uint32_t frameIndex = dxCommon_->GetFrameIndex();
        constantBuffer_.Update(params_, frameIndex);
        cbvGpuAddress = constantBuffer_.GetGPUVirtualAddress(frameIndex);
    }

    // 1. ダウンサンプルパス（解像度を段階的に 1/2 へ縮小しつつぼかす）
    for (int32_t i = 0; i < iterations; ++i) {
        RenderTexture* kwTex = textures_[i];
        if (!kwTex) {
            break;
        }

        D3D12_VIEWPORT viewport{};
        viewport.Width = (FLOAT)kwTex->GetWidth();
        viewport.Height = (FLOAT)kwTex->GetHeight();
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissorRect{};
        scissorRect.right = kwTex->GetWidth();
        scissorRect.bottom = kwTex->GetHeight();
        commandList->RSSetScissorRects(1, &scissorRect);

        DirectXUtils::TransitionBarrier(commandList, kwTex->GetResource(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                        D3D12_RESOURCE_STATE_RENDER_TARGET);

        manager->DrawSinglePass(commandList, PostProcessManager::Mode::DualKawaseBlur, prevSource,
                                kwTex->GetRtvHandle(), false, downsamplePSO_.Get(), cbvGpuAddress);

        DirectXUtils::TransitionBarrier(commandList, kwTex->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET,
                                        D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        prevSource = kwTex;
    }

    // 2. Upsample Pass Loop (iterations == 1 の場合も最終アップサンプルを実行して出力先へ確実に書き込む)
    for (int32_t i = (iterations > 1) ? (iterations - 2) : 0; i >= 0; --i) {
        RenderTexture* kwTex = textures_[i];
        if (!kwTex && i != 0) {
            continue;
        }

        bool isFinalUp = (i == 0);
        D3D12_CPU_DESCRIPTOR_HANDLE upHandle = isFinalUp ? targetHandle : kwTex->GetRtvHandle();

        uint32_t tw = isFinalUp ? manager->GetEngine()->GetGameResolutionWidth() : kwTex->GetWidth();
        uint32_t th = isFinalUp ? manager->GetEngine()->GetGameResolutionHeight() : kwTex->GetHeight();

        D3D12_VIEWPORT viewport{};
        viewport.Width = (FLOAT)tw;
        viewport.Height = (FLOAT)th;
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissorRect{};
        scissorRect.right = tw;
        scissorRect.bottom = th;
        commandList->RSSetScissorRects(1, &scissorRect);

        if (!isFinalUp) {
            DirectXUtils::TransitionBarrier(commandList, kwTex->GetResource(),
                                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                            D3D12_RESOURCE_STATE_RENDER_TARGET);
        }

        ID3D12PipelineState* upPso = (isFinalUp && writeToScreen) ? finalUpsamplePSO_.Get() : upsamplePSO_.Get();

        // フルスクリーン上書き描画を行うため、直前のClearRenderTargetViewは不要（GPU帯域節約）
        manager->DrawSinglePass(commandList, PostProcessManager::Mode::DualKawaseBlur, prevSource, upHandle,
                                (isFinalUp && writeToScreen), upPso, cbvGpuAddress);

        if (!isFinalUp) {
            DirectXUtils::TransitionBarrier(commandList, kwTex->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET,
                                            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }
        prevSource = kwTex;
    }

    // 3. 出力先に合わせてフル解像度のビューポート・シザー矩形を復元する
    D3D12_VIEWPORT fullViewport{};
    D3D12_RECT fullScissorRect{};

    SetupOutputViewport(manager->GetEngine(), manager->GetDxCommon(), writeToScreen && context.isBackBufferTarget,
                        writeToScreen ? context.targetViewport : nullptr,
                        writeToScreen ? context.targetScissor : nullptr, fullViewport, fullScissorRect);
    commandList->RSSetViewports(1, &fullViewport);
    commandList->RSSetScissorRects(1, &fullScissorRect);
}

void KawaseBlurEffect::PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager,
                                      TransientResourceHandle inputHandle, TransientResourceHandle outputHandle,
                                      bool writeToScreen) {
    if (!renderGraph || !manager) {
        return;
    }

    // 入力解像度を基準に各段階の縮小テクスチャを RenderGraph 上に確保する
    const auto* inputDesc = renderGraph->GetTransientDesc(inputHandle);
    if (!inputDesc) {
        return;
    }
    D3D12_RESOURCE_DESC kwDesc = *inputDesc;
    kwDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    for (int32_t i = 0; i < PostProcessManager::kMaxKawaseIterations; ++i) {
        kwDesc.Width = (std::max<UINT64>)(1, kwDesc.Width / 2);
        kwDesc.Height = (std::max<UINT>)(1, kwDesc.Height / 2);
        std::string name = "PP_Kawase_" + std::to_string(i);
        handles_[i] = renderGraph->GetOrCreateTransientResource(name, kwDesc);
    }

    int32_t iterations = (std::min)(PostProcessManager::kMaxKawaseIterations, (std::max)(1, params_.iterationCount));

    // 1. ダウンサンプルパス群を RenderGraph に登録する
    TransientResourceHandle prevHandle = inputHandle;
    for (int32_t i = 0; i < iterations; ++i) {
        TransientResourceHandle currentTargetHandle = handles_[i];
        renderGraph->AddPass(
            "Kawase_Downsample_" + std::to_string(i),
            [prevHandle, currentTargetHandle](RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
                builder.RequireTransientState(prevHandle, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                builder.RequireTransientState(currentTargetHandle, D3D12_RESOURCE_STATE_RENDER_TARGET);
            },
            [this, manager, prevHandle, currentTargetHandle, i](const Irufemi::RenderContext& rc) {
                auto* cmdList = rc.drawManager->GetDxCommon()->GetCommandList();
                auto* prevTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(prevHandle);
                auto* kwTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(currentTargetHandle);
                if (!prevTex || !kwTex) {
                    return;
                }

                D3D12_VIEWPORT viewport{};
                viewport.Width = (FLOAT)kwTex->GetWidth();
                viewport.Height = (FLOAT)kwTex->GetHeight();
                viewport.MinDepth = 0.0f;
                viewport.MaxDepth = 1.0f;
                cmdList->RSSetViewports(1, &viewport);

                D3D12_RECT scissorRect{};
                scissorRect.right = kwTex->GetWidth();
                scissorRect.bottom = kwTex->GetHeight();
                cmdList->RSSetScissorRects(1, &scissorRect);

                auto* dxCommon = rc.drawManager->GetDxCommon();
                D3D12_GPU_VIRTUAL_ADDRESS cbvGpuAddress = 0;
                if (dxCommon && constantBuffer_.IsInitialized()) {
                    const uint32_t frameIndex = dxCommon->GetFrameIndex();
                    constantBuffer_.Update(params_, frameIndex);
                    cbvGpuAddress = constantBuffer_.GetGPUVirtualAddress(frameIndex);
                }
                manager->DrawSinglePass(cmdList, PostProcessManager::Mode::DualKawaseBlur, prevTex,
                                        kwTex->GetRtvHandle(), false, downsamplePSO_.Get(), cbvGpuAddress);
            });
        prevHandle = currentTargetHandle;
    }

    // 2. Upsample Passes (iterations == 1 の場合も最終アップサンプルを実行して出力先へ確実に書き込む)
    for (int32_t i = (iterations > 1) ? (iterations - 2) : 0; i >= 0; --i) {
        bool isFinalUp = (i == 0);
        TransientResourceHandle upTargetHandle = isFinalUp ? outputHandle : handles_[i];

        renderGraph->AddPass(
            "Kawase_Upsample_" + std::to_string(i),
            [prevHandle, upTargetHandle, isFinalUp](RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
                builder.RequireTransientState(prevHandle, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
                if (isFinalUp && upTargetHandle == kInvalidHandle) {
                    if (rc.engine && rc.engine->GetMainRenderTexture()) {
                        builder.RequireState(rc.engine->GetMainRenderTexture()->GetResource(),
                                             D3D12_RESOURCE_STATE_RENDER_TARGET);
                    }
                } else if (upTargetHandle != kInvalidHandle) {
                    builder.RequireTransientState(upTargetHandle, D3D12_RESOURCE_STATE_RENDER_TARGET);
                }
            },
            [this, manager, prevHandle, upTargetHandle, i, isFinalUp, writeToScreen](const Irufemi::RenderContext& rc) {
                auto* cmdList = rc.drawManager->GetDxCommon()->GetCommandList();
                auto* prevTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(prevHandle);
                auto* kwTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(handles_[i]);
                if (!prevTex) {
                    return;
                }

                D3D12_CPU_DESCRIPTOR_HANDLE targetRtv{};
                uint32_t tw = 0;
                uint32_t th = 0;

                if (isFinalUp) {
                    if (upTargetHandle != kInvalidHandle) {
                        auto* outTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(upTargetHandle);
                        if (!outTex) {
                            return;
                        }
                        targetRtv = outTex->GetRtvHandle();
                        tw = outTex->GetWidth();
                        th = outTex->GetHeight();
                    } else {
                        if (!rc.engine || !rc.engine->GetMainRenderTexture()) {
                            return;
                        }
                        targetRtv = rc.engine->GetMainRenderTexture()->GetRtvHandle();
                        tw = rc.engine->GetGameResolutionWidth();
                        th = rc.engine->GetGameResolutionHeight();
                    }
                    cmdList->OMSetRenderTargets(1, &targetRtv, false, nullptr);
                } else {
                    if (!kwTex) {
                        return;
                    }
                    targetRtv = kwTex->GetRtvHandle();
                    tw = kwTex->GetWidth();
                    th = kwTex->GetHeight();
                }

                D3D12_VIEWPORT viewport{};
                viewport.Width = (FLOAT)tw;
                viewport.Height = (FLOAT)th;
                viewport.MinDepth = 0.0f;
                viewport.MaxDepth = 1.0f;
                cmdList->RSSetViewports(1, &viewport);

                D3D12_RECT scissorRect{};
                scissorRect.right = tw;
                scissorRect.bottom = th;
                cmdList->RSSetScissorRects(1, &scissorRect);

                auto* dxCommon = rc.drawManager->GetDxCommon();
                D3D12_GPU_VIRTUAL_ADDRESS cbvGpuAddress = 0;
                if (dxCommon && constantBuffer_.IsInitialized()) {
                    const uint32_t frameIndex = dxCommon->GetFrameIndex();
                    constantBuffer_.Update(params_, frameIndex);
                    cbvGpuAddress = constantBuffer_.GetGPUVirtualAddress(frameIndex);
                }
                ID3D12PipelineState* upPso =
                    (isFinalUp && writeToScreen) ? finalUpsamplePSO_.Get() : upsamplePSO_.Get();
                manager->DrawSinglePass(cmdList, PostProcessManager::Mode::DualKawaseBlur, prevTex, targetRtv,
                                        (isFinalUp && writeToScreen), upPso, cbvGpuAddress);
            });
        prevHandle = upTargetHandle;
    }
}

} // namespace Irufemi
