#include "Renderer/PostProcess/Effects/BloomEffect.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraph.h"
#include "Renderer/Data/RenderContext.h"
#include "Renderer/DrawManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Utility/ErrorUtility.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/RenderTexture.h"
#include "RHI/DirectX12/DirectXUtils.h"
#include "RHI/DirectX12/RootSignatureConfig.h"
#include "RHI/DirectX12/ShaderManager.h"
#include <algorithm>

namespace Irufemi {

void BloomEffect::SyncConstantBuffersForFrame(uint32_t frameIndex) {
    if (!constantBuffers_[0].IsInitialized()) {
        return;
    }

    // スロット 0: Extract / Combine 用
    constantBuffers_[0].Update(params_, frameIndex);

    // スロット 1: BlurH (水平) 用
    BloomParams blurHParams = params_;
    blurHParams.direction = {1.0f, 0.0f};
    constantBuffers_[1].Update(blurHParams, frameIndex);

    // スロット 2: BlurV (垂直) 用
    BloomParams blurVParams = params_;
    blurVParams.direction = {0.0f, 1.0f};
    constantBuffers_[2].Update(blurVParams, frameIndex);
}

void BloomEffect::SetParams(const BloomParams& params) {
    params_ = params;
    if (constantBuffers_[0].IsInitialized()) {
        constantBuffers_[0].UpdateAll(params_);

        BloomParams blurHParams = params_;
        blurHParams.direction = {1.0f, 0.0f};
        constantBuffers_[1].UpdateAll(blurHParams);

        BloomParams blurVParams = params_;
        blurVParams.direction = {0.0f, 1.0f};
        constantBuffers_[2].UpdateAll(blurVParams);
    }
}

void BloomEffect::Initialize(ID3D12Device* device, DirectXCommon* dxCommon, ID3D12RootSignature* rootSig,
                             D3D12_SHADER_BYTECODE vsBytecode, DXGI_FORMAT rtvFormat) {
    if (!device || !dxCommon || !rootSig || !vsBytecode.pShaderBytecode) {
        return;
    }

    dxCommon_ = dxCommon;

    // 1. マルチバッファ対応定数バッファの生成 (Extract/Combine, BlurH, BlurV の3スロット)
    for (auto& cb : constantBuffers_) {
        cb.Initialize(dxCommon_);
    }
    SetParams(params_);

    // 2. 専用PSOの生成
    auto* shaderManager = dxCommon_->GetShaderManager();
    if (!shaderManager) {
        return;
    }

    ShaderCompileOptions options;
#if defined(_DEBUG) || defined(DEVELOPMENT) || defined(EditorMode)
    options.isDebug = true;
#endif

    auto extractPS = shaderManager->GetOrCompile(L"HighLuminanceExtract.PS.hlsl", options);
    auto blurPS = shaderManager->GetOrCompile(L"GaussianBlur.PS.hlsl", options);
    auto combinePS = shaderManager->GetOrCompile(L"BloomCombine.PS.hlsl", options);

    if (extractPS && blurPS && combinePS) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC bloomDesc{};
        bloomDesc.pRootSignature = rootSig;
        bloomDesc.VS = vsBytecode;
        bloomDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        bloomDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
        bloomDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        bloomDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        bloomDesc.DepthStencilState.DepthEnable = FALSE;
        bloomDesc.DepthStencilState.StencilEnable = FALSE;
        bloomDesc.InputLayout = {nullptr, 0};
        bloomDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        bloomDesc.NumRenderTargets = 1;
        bloomDesc.RTVFormats[0] = rtvFormat;
        bloomDesc.SampleDesc.Count = 1;

        HRESULT hr = S_OK;
        bloomDesc.PS = {extractPS->GetBufferPointer(), extractPS->GetBufferSize()};
        hr = device->CreateGraphicsPipelineState(&bloomDesc, IID_PPV_ARGS(&extractPSO_));
        IRUFEMI_ASSERT_HR(hr, "BloomEffect: Failed to create extractPSO_");

        bloomDesc.PS = {blurPS->GetBufferPointer(), blurPS->GetBufferSize()};
        hr = device->CreateGraphicsPipelineState(&bloomDesc, IID_PPV_ARGS(&blurPSO_));
        IRUFEMI_ASSERT_HR(hr, "BloomEffect: Failed to create blurPSO_");

        bloomDesc.PS = {combinePS->GetBufferPointer(), combinePS->GetBufferSize()};
        hr = device->CreateGraphicsPipelineState(&bloomDesc, IID_PPV_ARGS(&combinePSO_));
        IRUFEMI_ASSERT_HR(hr, "BloomEffect: Failed to create combinePSO_");

        bloomDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        hr = device->CreateGraphicsPipelineState(&bloomDesc, IID_PPV_ARGS(&finalCombinePSO_));
        IRUFEMI_ASSERT_HR(hr, "BloomEffect: Failed to create finalCombinePSO_");
    }
}

void BloomEffect::DeclareResources(RenderGraphBuilder& builder, const D3D12_RESOURCE_DESC& baseDesc) {
    D3D12_RESOURCE_DESC workDesc = baseDesc;
    workDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    extractHandle_ = builder.CreateTransientResource("Bloom_Extract", workDesc);
    blurHandle_ = builder.CreateTransientResource("Bloom_Blur", workDesc);
    builder.RequireTransientState(extractHandle_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    builder.RequireTransientState(blurHandle_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void BloomEffect::ResolveResources(RenderGraph* renderGraph) {
    if (renderGraph) {
        extractTex_ =
            (extractHandle_ != kInvalidHandle) ? renderGraph->GetTransientRenderTexture(extractHandle_) : nullptr;
        blurTex_ = (blurHandle_ != kInvalidHandle) ? renderGraph->GetTransientRenderTexture(blurHandle_) : nullptr;
    }
}

void BloomEffect::Render(const PostProcessRenderContext& context) {
    auto* manager = context.manager;
    auto* commandList = context.commandList;
    auto* currentSource = context.sourceTexture;
    D3D12_CPU_DESCRIPTOR_HANDLE targetHandle = context.targetRtv;
    bool writeToScreen = context.writeToScreen;

    RenderTexture* bloomExtract = extractTex_;
    RenderTexture* blurH = blurTex_;
    RenderTexture* blurV = extractTex_;

    if (!bloomExtract || !blurH || !blurV || !manager) {
        return;
    }

    if (dxCommon_) {
        SyncConstantBuffersForFrame(dxCommon_->GetFrameIndex());
    }
    const D3D12_GPU_VIRTUAL_ADDRESS cbvExtract = GetConstantBufferAddress(0);
    const D3D12_GPU_VIRTUAL_ADDRESS cbvBlurH = GetConstantBufferAddress(1);
    const D3D12_GPU_VIRTUAL_ADDRESS cbvBlurV = GetConstantBufferAddress(2);

    // 1. High Luminance Extract Pass
    DirectXUtils::TransitionBarrier(commandList, bloomExtract->GetResource(),
                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    manager->DrawSinglePass(commandList, PostProcessManager::Mode::Bloom, currentSource, bloomExtract->GetRtvHandle(),
                            false, extractPSO_.Get(), cbvExtract);
    DirectXUtils::TransitionBarrier(commandList, bloomExtract->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET,
                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    // 2. Horizontal Blur Pass
    DirectXUtils::TransitionBarrier(commandList, blurH->GetResource(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                    D3D12_RESOURCE_STATE_RENDER_TARGET);
    manager->DrawSinglePass(commandList, PostProcessManager::Mode::Bloom, bloomExtract, blurH->GetRtvHandle(), false,
                            blurPSO_.Get(), cbvBlurH);
    DirectXUtils::TransitionBarrier(commandList, blurH->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET,
                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    // 3. Vertical Blur Pass
    DirectXUtils::TransitionBarrier(commandList, blurV->GetResource(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                                    D3D12_RESOURCE_STATE_RENDER_TARGET);
    manager->DrawSinglePass(commandList, PostProcessManager::Mode::Bloom, blurH, blurV->GetRtvHandle(), false,
                            blurPSO_.Get(), cbvBlurV);
    DirectXUtils::TransitionBarrier(commandList, blurV->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET,
                                    D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

    // 4. Combine Pass
    commandList->OMSetRenderTargets(1, &targetHandle, false, nullptr);
    float clearColor[] = {0.0f, 0.0f, 0.0f, 1.0f};
    commandList->ClearRenderTargetView(targetHandle, clearColor, 0, nullptr);
    commandList->SetPipelineState(writeToScreen ? finalCombinePSO_.Get() : combinePSO_.Get());
    commandList->SetGraphicsRootSignature(manager->GetRootSignature());
    commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    PostProcessManager::BindlessParams bindlessParams{};
    bindlessParams.mainTextureIndex = currentSource ? currentSource->GetSrvIndex() : 0;
    bindlessParams.extraTextureIndex = blurV ? blurV->GetSrvIndex() : 0;
    const D3D12_GPU_VIRTUAL_ADDRESS bindlessAddr = manager->UploadBindlessCB(bindlessParams);
    commandList->SetGraphicsRootConstantBufferView((UINT)RootSlot::LightCommon, bindlessAddr);

    if (cbvExtract != 0) {
        commandList->SetGraphicsRootConstantBufferView((UINT)RootSlot::Material, cbvExtract);
    }
    commandList->DrawInstanced(3, 1, 0, 0);
}

void BloomEffect::PopulatePasses(RenderGraph* renderGraph, PostProcessManager* manager,
                                 TransientResourceHandle inputHandle, TransientResourceHandle outputHandle,
                                 bool writeToScreen) {
    if (!renderGraph || !manager) {
        return;
    }

    const auto* inputDesc = renderGraph->GetTransientDesc(inputHandle);
    if (!inputDesc) {
        return;
    }
    D3D12_RESOURCE_DESC desc = *inputDesc;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    extractHandle_ = renderGraph->GetOrCreateTransientResource("Bloom_Extract", desc);
    blurHandle_ = renderGraph->GetOrCreateTransientResource("Bloom_Blur", desc);

    // 1. High Luminance Extract Pass
    renderGraph->AddPass(
        "Bloom_Extract",
        [this, inputHandle](RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
            builder.RequireTransientState(inputHandle, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            builder.RequireTransientState(extractHandle_, D3D12_RESOURCE_STATE_RENDER_TARGET);
        },
        [this, manager, inputHandle](const Irufemi::RenderContext& rc) {
            auto* dxCommon = rc.drawManager->GetDxCommon();
            auto* cmdList = dxCommon->GetCommandList();
            auto* inputTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(inputHandle);
            auto* extractTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(extractHandle_);
            if (!inputTex || !extractTex) {
                return;
            }
            const uint32_t frameIndex = dxCommon->GetFrameIndex();
            SyncConstantBuffersForFrame(frameIndex);
            const D3D12_GPU_VIRTUAL_ADDRESS cbvExtract =
                constantBuffers_[0].IsInitialized() ? constantBuffers_[0].GetGPUVirtualAddress(frameIndex) : 0;
            manager->DrawSinglePass(cmdList, PostProcessManager::Mode::Bloom, inputTex, extractTex->GetRtvHandle(),
                                    false, extractPSO_.Get(), cbvExtract);
        });

    // 2. Horizontal Blur Pass
    renderGraph->AddPass(
        "Bloom_BlurH",
        [this](RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
            builder.RequireTransientState(extractHandle_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            builder.RequireTransientState(blurHandle_, D3D12_RESOURCE_STATE_RENDER_TARGET);
        },
        [this, manager](const Irufemi::RenderContext& rc) {
            auto* dxCommon = rc.drawManager->GetDxCommon();
            auto* cmdList = dxCommon->GetCommandList();
            auto* extractTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(extractHandle_);
            auto* blurTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(blurHandle_);
            if (!extractTex || !blurTex) {
                return;
            }
            const uint32_t frameIndex = dxCommon->GetFrameIndex();
            const D3D12_GPU_VIRTUAL_ADDRESS cbvBlurH =
                constantBuffers_[1].IsInitialized() ? constantBuffers_[1].GetGPUVirtualAddress(frameIndex) : 0;
            manager->DrawSinglePass(cmdList, PostProcessManager::Mode::Bloom, extractTex, blurTex->GetRtvHandle(),
                                    false, blurPSO_.Get(), cbvBlurH);
        });

    // 3. Vertical Blur Pass
    renderGraph->AddPass(
        "Bloom_BlurV",
        [this](RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
            builder.RequireTransientState(blurHandle_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            builder.RequireTransientState(extractHandle_, D3D12_RESOURCE_STATE_RENDER_TARGET);
        },
        [this, manager](const Irufemi::RenderContext& rc) {
            auto* dxCommon = rc.drawManager->GetDxCommon();
            auto* cmdList = dxCommon->GetCommandList();
            auto* extractTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(extractHandle_);
            auto* blurTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(blurHandle_);
            if (!extractTex || !blurTex) {
                return;
            }
            const uint32_t frameIndex = dxCommon->GetFrameIndex();
            const D3D12_GPU_VIRTUAL_ADDRESS cbvBlurV =
                constantBuffers_[2].IsInitialized() ? constantBuffers_[2].GetGPUVirtualAddress(frameIndex) : 0;
            manager->DrawSinglePass(cmdList, PostProcessManager::Mode::Bloom, blurTex, extractTex->GetRtvHandle(),
                                    false, blurPSO_.Get(), cbvBlurV);
        });

    // 4. Combine Pass
    renderGraph->AddPass(
        "Bloom_Combine",
        [this, inputHandle, outputHandle, writeToScreen](RenderGraphBuilder& builder,
                                                         const Irufemi::RenderContext& rc) {
            builder.RequireTransientState(inputHandle, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            builder.RequireTransientState(extractHandle_, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            if (outputHandle != kInvalidHandle) {
                builder.RequireTransientState(outputHandle, D3D12_RESOURCE_STATE_RENDER_TARGET);
            } else if (rc.engine && rc.engine->GetMainRenderTexture()) {
                builder.RequireState(rc.engine->GetMainRenderTexture()->GetResource(),
                                     D3D12_RESOURCE_STATE_RENDER_TARGET);
            }
        },
        [this, manager, inputHandle, outputHandle, writeToScreen](const Irufemi::RenderContext& rc) {
            auto* dxCommon = rc.drawManager->GetDxCommon();
            auto* cmdList = dxCommon->GetCommandList();
            auto* inputTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(inputHandle);
            auto* extractTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(extractHandle_);
            D3D12_CPU_DESCRIPTOR_HANDLE targetRtv{};
            if (outputHandle != kInvalidHandle) {
                auto* outTex = rc.drawManager->GetRenderGraph()->GetTransientRenderTexture(outputHandle);
                if (!outTex) {
                    return;
                }
                targetRtv = outTex->GetRtvHandle();
            } else {
                if (!rc.engine || !rc.engine->GetMainRenderTexture()) {
                    return;
                }
                targetRtv = rc.engine->GetMainRenderTexture()->GetRtvHandle();
            }

            const uint32_t frameIndex = dxCommon->GetFrameIndex();
            const D3D12_GPU_VIRTUAL_ADDRESS cbvExtract =
                constantBuffers_[0].IsInitialized() ? constantBuffers_[0].GetGPUVirtualAddress(frameIndex) : 0;

            cmdList->OMSetRenderTargets(1, &targetRtv, false, nullptr);
            float clearColor[] = {0.0f, 0.0f, 0.0f, 1.0f};
            cmdList->ClearRenderTargetView(targetRtv, clearColor, 0, nullptr);
            cmdList->SetPipelineState(writeToScreen ? finalCombinePSO_.Get() : combinePSO_.Get());
            cmdList->SetGraphicsRootSignature(manager->GetRootSignature());
            cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

            PostProcessManager::BindlessParams bindlessParams{};
            bindlessParams.mainTextureIndex = inputTex ? inputTex->GetSrvIndex() : 0;
            bindlessParams.extraTextureIndex = extractTex ? extractTex->GetSrvIndex() : 0;
            const D3D12_GPU_VIRTUAL_ADDRESS bindlessAddr = manager->UploadBindlessCB(bindlessParams);
            cmdList->SetGraphicsRootConstantBufferView((UINT)RootSlot::LightCommon, bindlessAddr);

            if (cbvExtract != 0) {
                cmdList->SetGraphicsRootConstantBufferView((UINT)RootSlot::Material, cbvExtract);
            }
            cmdList->DrawInstanced(3, 1, 0, 0);
        });
}

} // namespace Irufemi
