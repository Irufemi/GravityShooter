#include "Renderer/Fluid/FluidSimulation2D.h"
#include <cstdint>

#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/DescriptorPool.h"
#include "RHI/DirectX12/RootSignatureConfig.h"
#include "RHI/DirectX12/ShaderManager.h"
#include "RHI/DirectX12/DirectXUtils.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"
#include "Core/Utility/ErrorUtility.h"
#include "Core/Utility/Log.h"
#include <algorithm>
#include <functional>

namespace Irufemi {

namespace {
// ユーティリティ: UAVテクスチャの作成
Microsoft::WRL::ComPtr<ID3D12Resource> CreateUAVTexture(ID3D12Device* device, uint32_t width, uint32_t height,
                                                        DXGI_FORMAT format) {
    D3D12_HEAP_PROPERTIES heapProps{};
    heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width;
    desc.Height = height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

    Microsoft::WRL::ComPtr<ID3D12Resource> resource;
    HRESULT hr = device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON,
                                                 nullptr, IID_PPV_ARGS(resource.GetAddressOf()));
    ASSERT_IF_FAILED_MSG(hr, "Failed to create Fluid UAV Texture.");
    return resource;
}
} // namespace

FluidSimulation2D::~FluidSimulation2D() {
    for (uint32_t f = 0; f < kMaxFramesInFlight; ++f) {
        if (injectParamsCB_[f] && mappedInjectParams_[f]) {
            injectParamsCB_[f]->Unmap(0, nullptr);
            mappedInjectParams_[f] = nullptr;
        }
    }

    // エンジンの Deferred Deletion Queue / DescriptorPool 経由で GPU 完了後に安全解放
    if (dxCommon_) {
        const uint64_t fv = dxCommon_->GetCurrentFrameFenceValue();
        for (uint32_t f = 0; f < kMaxFramesInFlight; ++f) {
            if (injectParamsCB_[f]) {
                dxCommon_->ReleaseAfterFence(std::move(injectParamsCB_[f]));
            }
        }
        for (int32_t i = 0; i < 2; ++i) {
            if (velocityTex_[i]) {
                dxCommon_->ReleaseAfterFence(std::move(velocityTex_[i]));
            }
            if (densityTex_[i]) {
                dxCommon_->ReleaseAfterFence(std::move(densityTex_[i]));
            }
            if (pressureTex_[i]) {
                dxCommon_->ReleaseAfterFence(std::move(pressureTex_[i]));
            }
        }
        if (divergenceTex_) {
            dxCommon_->ReleaseAfterFence(std::move(divergenceTex_));
        }

        auto* pool = dxCommon_->GetSrvPool();
        if (pool) {
            for (int32_t i = 0; i < 2; ++i) {
                if (velocitySrvIndices_[i] != DescriptorPool::kInvalid) {
                    pool->FreeAfterFence(velocitySrvIndices_[i], fv);
                }
                if (densitySrvIndices_[i] != DescriptorPool::kInvalid) {
                    pool->FreeAfterFence(densitySrvIndices_[i], fv);
                }
                if (pressureSrvIndices_[i] != DescriptorPool::kInvalid) {
                    pool->FreeAfterFence(pressureSrvIndices_[i], fv);
                }
                if (velocityUavIndices_[i] != DescriptorPool::kInvalid) {
                    pool->FreeAfterFence(velocityUavIndices_[i], fv);
                }
                if (densityUavIndices_[i] != DescriptorPool::kInvalid) {
                    pool->FreeAfterFence(densityUavIndices_[i], fv);
                }
                if (pressureUavIndices_[i] != DescriptorPool::kInvalid) {
                    pool->FreeAfterFence(pressureUavIndices_[i], fv);
                }
            }
            if (divergenceSrvIndex_ != DescriptorPool::kInvalid) {
                pool->FreeAfterFence(divergenceSrvIndex_, fv);
            }
            if (divergenceUavIndex_ != DescriptorPool::kInvalid) {
                pool->FreeAfterFence(divergenceUavIndex_, fv);
            }
        }
    }
}

void FluidSimulation2D::Initialize(DirectXCommon* dxCommon, uint32_t width, uint32_t height) {
    if (!dxCommon || !dxCommon->GetDevice() || width == 0 || height == 0) {
        return;
    }
    dxCommon_ = dxCommon;
    width_ = width;
    height_ = height;

    CreateTextures();
    CreateDescriptors();
    CreatePipelines();

    // 起動直後のテクスチャ未初期化ゴミ（ランダム値）を排除するため、初回ゼロクリアを即時キューイング
    Reset();
}

void FluidSimulation2D::CreateTextures() {
    auto device = dxCommon_->GetDevice();

    // 速度場: RG16F (X, Y 速度)
    velocityTex_[0] = CreateUAVTexture(device, width_, height_, DXGI_FORMAT_R16G16_FLOAT);
    velocityTex_[1] = CreateUAVTexture(device, width_, height_, DXGI_FORMAT_R16G16_FLOAT);

    // 濃度場: RGBA16F (星雲カラー・濃度)
    densityTex_[0] = CreateUAVTexture(device, width_, height_, DXGI_FORMAT_R16G16B16A16_FLOAT);
    densityTex_[1] = CreateUAVTexture(device, width_, height_, DXGI_FORMAT_R16G16B16A16_FLOAT);

    // 圧力場: R16F
    pressureTex_[0] = CreateUAVTexture(device, width_, height_, DXGI_FORMAT_R16_FLOAT);
    pressureTex_[1] = CreateUAVTexture(device, width_, height_, DXGI_FORMAT_R16_FLOAT);

    // 発散場: R16F
    divergenceTex_ = CreateUAVTexture(device, width_, height_, DXGI_FORMAT_R16_FLOAT);

    // 定数バッファ生成（Frames-in-Flight マルチバッファリング対応）
    globalParams_.resolution = {static_cast<float>(width_), static_cast<float>(height_)};
    globalParams_.invResolution = {1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_)};
    globalParams_.deltaTime = deltaTime_;
    globalParams_.dissipationVel = dissipationVel_;
    globalParams_.dissipationDen = dissipationDen_;
    globalParams_.vorticityScale = vorticityScale_;

    globalParamsCB_.Initialize(dxCommon_);
    globalParamsCB_.UpdateAll(globalParams_);

    for (uint32_t f = 0; f < kMaxFramesInFlight; ++f) {
        injectParamsCB_[f] = dxCommon_->CreateBufferResource(sizeof(InjectionParamsCB) * kMaxInjectionsPerFrame);
        if (injectParamsCB_[f]) {
            HRESULT hr = injectParamsCB_[f]->Map(0, nullptr, reinterpret_cast<void**>(&mappedInjectParams_[f]));
            ASSERT_IF_FAILED_MSG(hr, "Failed to map Fluid injectParamsCB.");
        }
    }
}

void FluidSimulation2D::CreateDescriptors() {
    auto device = dxCommon_->GetDevice();
    auto* pool = dxCommon_->GetSrvPool();
    IRUFEMI_ASSERT(pool != nullptr);

    auto CreateSRV = [&](ID3D12Resource* res, DXGI_FORMAT fmt, uint32_t& outIndex) {
        outIndex = pool->Allocate();
        IRUFEMI_ASSERT(outIndex != DescriptorPool::kInvalid);
        D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
        desc.Format = fmt;
        desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        desc.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(res, &desc, pool->GetCPUHandle(outIndex));
    };

    auto CreateUAV = [&](ID3D12Resource* res, DXGI_FORMAT fmt, uint32_t& outIndex) {
        outIndex = pool->Allocate();
        IRUFEMI_ASSERT(outIndex != DescriptorPool::kInvalid);
        D3D12_UNORDERED_ACCESS_VIEW_DESC desc{};
        desc.Format = fmt;
        desc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
        device->CreateUnorderedAccessView(res, nullptr, &desc, pool->GetCPUHandle(outIndex));
    };

    // 速度場 SRV / UAV (2面)
    CreateSRV(velocityTex_[0].Get(), DXGI_FORMAT_R16G16_FLOAT, velocitySrvIndices_[0]);
    CreateSRV(velocityTex_[1].Get(), DXGI_FORMAT_R16G16_FLOAT, velocitySrvIndices_[1]);
    CreateUAV(velocityTex_[0].Get(), DXGI_FORMAT_R16G16_FLOAT, velocityUavIndices_[0]);
    CreateUAV(velocityTex_[1].Get(), DXGI_FORMAT_R16G16_FLOAT, velocityUavIndices_[1]);

    // 濃度場 SRV / UAV (2面)
    CreateSRV(densityTex_[0].Get(), DXGI_FORMAT_R16G16B16A16_FLOAT, densitySrvIndices_[0]);
    CreateSRV(densityTex_[1].Get(), DXGI_FORMAT_R16G16B16A16_FLOAT, densitySrvIndices_[1]);
    CreateUAV(densityTex_[0].Get(), DXGI_FORMAT_R16G16B16A16_FLOAT, densityUavIndices_[0]);
    CreateUAV(densityTex_[1].Get(), DXGI_FORMAT_R16G16B16A16_FLOAT, densityUavIndices_[1]);

    // 圧力場 SRV / UAV (2面)
    CreateSRV(pressureTex_[0].Get(), DXGI_FORMAT_R16_FLOAT, pressureSrvIndices_[0]);
    CreateSRV(pressureTex_[1].Get(), DXGI_FORMAT_R16_FLOAT, pressureSrvIndices_[1]);
    CreateUAV(pressureTex_[0].Get(), DXGI_FORMAT_R16_FLOAT, pressureUavIndices_[0]);
    CreateUAV(pressureTex_[1].Get(), DXGI_FORMAT_R16_FLOAT, pressureUavIndices_[1]);

    // 発散場 SRV / UAV
    CreateSRV(divergenceTex_.Get(), DXGI_FORMAT_R16_FLOAT, divergenceSrvIndex_);
    CreateUAV(divergenceTex_.Get(), DXGI_FORMAT_R16_FLOAT, divergenceUavIndex_);
}

void FluidSimulation2D::CreatePipelines() {
    auto device = dxCommon_->GetDevice();
    auto rootSig = dxCommon_->GetComputeRootSignature();
    IRUFEMI_ASSERT(rootSig != nullptr);

    auto shaderManager = dxCommon_->GetShaderManager();

    auto CompileAndCreatePSO = [&](const std::wstring& shaderName,
                                   Microsoft::WRL::ComPtr<ID3D12PipelineState>& outPSO) {
        ShaderCompileOptions options{};
        options.entryPoint = L"main";
        auto blob = shaderManager ? shaderManager->GetOrCompile(shaderName, options, L"cs_6_0") : nullptr;
        if (blob) {
            D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc{};
            psoDesc.pRootSignature = rootSig;
            psoDesc.CS = {blob->GetBufferPointer(), blob->GetBufferSize()};
            HRESULT psoHr = device->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&outPSO));
            ASSERT_IF_FAILED_MSG(psoHr, "Failed to create Fluid Compute Pipeline State.");
        }
    };

    CompileAndCreatePSO(L"FluidAdvect.CS.hlsl", psoAdvect_);
    CompileAndCreatePSO(L"FluidInject.CS.hlsl", psoInject_);
    CompileAndCreatePSO(L"FluidVorticity.CS.hlsl", psoVorticity_);
    CompileAndCreatePSO(L"FluidDivergence.CS.hlsl", psoDivergence_);
    CompileAndCreatePSO(L"FluidJacobi.CS.hlsl", psoJacobi_);
    CompileAndCreatePSO(L"FluidProject.CS.hlsl", psoProject_);
}

void FluidSimulation2D::Update(float deltaTime) {
    deltaTime_ = (deltaTime > kMinDeltaTime) ? deltaTime : kDefaultFluidTimestep;

    // CPU側キャッシュのみ更新し、GPU定数バッファへの書き込みは PreDraw 完了後の DispatchCompute() で安全に実行
    globalParams_.resolution = {static_cast<float>(width_), static_cast<float>(height_)};
    globalParams_.invResolution = {1.0f / static_cast<float>(width_), 1.0f / static_cast<float>(height_)};
    globalParams_.deltaTime = deltaTime_;
    globalParams_.dissipationVel = dissipationVel_;
    globalParams_.dissipationDen = dissipationDen_;
    globalParams_.vorticityScale = vorticityScale_;
}

void FluidSimulation2D::AddForce(const Irufemi::Vector2& uv, const Irufemi::Vector2& velocity, float radius) {
    InjectionRequest req{};
    req.posUV = uv;
    req.velocity = velocity;
    req.radius = radius;
    req.type = 0.0f; // Force
    std::lock_guard<std::mutex> lock(queueMutex_);
    injectionQueue_.push_back(req);
}

void FluidSimulation2D::AddDensity(const Irufemi::Vector2& uv, const Irufemi::Vector4& color, float radius) {
    InjectionRequest req{};
    req.posUV = uv;
    req.color = color;
    req.radius = radius;
    req.type = 1.0f; // Density
    std::lock_guard<std::mutex> lock(queueMutex_);
    injectionQueue_.push_back(req);
}

void FluidSimulation2D::AddGravityVortex(const Irufemi::Vector2& uv, float pullStrength, float swirlStrength,
                                         float radius) {
    InjectionRequest req{};
    req.posUV = uv;
    req.pullStrength = pullStrength;
    req.vortexStrength = swirlStrength;
    req.radius = radius;
    req.type = 2.0f; // Singularity
    std::lock_guard<std::mutex> lock(queueMutex_);
    injectionQueue_.push_back(req);
}

void FluidSimulation2D::Reset() {
    std::lock_guard<std::mutex> lock(queueMutex_);
    injectionQueue_.clear();
    needsReset_ = true;
}

D3D12_GPU_DESCRIPTOR_HANDLE FluidSimulation2D::GetDensitySRV() const {
    if (dxCommon_) {
        if (auto* pool = dxCommon_->GetSrvPool()) {
            if (densitySrvIndices_[densityPingPong_] != DescriptorPool::kInvalid) {
                return pool->GetGPUHandle(densitySrvIndices_[densityPingPong_]);
            }
        }
    }
    return {0};
}

D3D12_GPU_DESCRIPTOR_HANDLE FluidSimulation2D::GetVelocitySRV() const {
    if (dxCommon_) {
        if (auto* pool = dxCommon_->GetSrvPool()) {
            if (velocitySrvIndices_[velocityPingPong_] != DescriptorPool::kInvalid) {
                return pool->GetGPUHandle(velocitySrvIndices_[velocityPingPong_]);
            }
        }
    }
    return {0};
}

ID3D12Resource* FluidSimulation2D::GetVelocityResource(int32_t index) const {
    if (index >= 0 && index < 2) {
        return velocityTex_[index].Get();
    }
    return velocityTex_[velocityPingPong_].Get();
}

ID3D12Resource* FluidSimulation2D::GetDensityResource(int32_t index) const {
    if (index >= 0 && index < 2) {
        return densityTex_[index].Get();
    }
    return densityTex_[densityPingPong_].Get();
}

void FluidSimulation2D::Setup(Irufemi::RenderGraphBuilder& builder) {
    // RenderGraph の自動バリア制御: ComputePass で書き込み・演算する全テクスチャを UAV ステートとして要求
    for (int32_t i = 0; i < 2; ++i) {
        if (velocityTex_[i]) {
            builder.RequireState(velocityTex_[i].Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        if (densityTex_[i]) {
            builder.RequireState(densityTex_[i].Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        if (pressureTex_[i]) {
            builder.RequireState(pressureTex_[i].Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
    }
    if (divergenceTex_) {
        builder.RequireState(divergenceTex_.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    }
}

void FluidSimulation2D::DispatchCompute() {
    auto commandList = dxCommon_->GetCommandList();
    if (!commandList || !psoAdvect_) {
        return;
    }

    auto* pool = dxCommon_->GetSrvPool();
    if (!pool) {
        return;
    }

    const uint32_t frameIndex = dxCommon_->GetFrameIndex();
    globalParamsCB_.Update(globalParams_, frameIndex);

    // スレッドセーフにリセット要求・注入キューを取り出す
    bool localNeedsReset = false;
    std::vector<InjectionRequest> localInjections;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        localNeedsReset = needsReset_;
        needsReset_ = false;
        if (localNeedsReset) {
            injectionQueue_.clear();
        } else {
            localInjections.swap(injectionQueue_);
        }
    }

    // ------------------------------------------------------------------------
    // RenderGraph とのステート契約:
    //   ComputePass::Setup() により全7テクスチャは UNORDERED_ACCESS 状態で突入する。
    //   各ディスパッチでは D3D12 仕様に従い SRV 読み取り面を NON_PIXEL_SHADER_RESOURCE、
    //   UAV 書き込み面を UNORDERED_ACCESS へ正確に遷移させ、終了時に全テクスチャを
    //   UNORDERED_ACCESS へ復帰させて RenderGraph の追跡ステートと 100% 一致させる。
    // ------------------------------------------------------------------------
    D3D12_RESOURCE_STATES velState[2] = {D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
    D3D12_RESOURCE_STATES denState[2] = {D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
    D3D12_RESOURCE_STATES pressState[2] = {D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
                                           D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
    D3D12_RESOURCE_STATES divState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;

    std::array<D3D12_RESOURCE_BARRIER, 8> pendingBarriers{};
    UINT pendingBarrierCount = 0;

    auto queueTransition = [&](ID3D12Resource* res, D3D12_RESOURCE_STATES& currentState,
                               D3D12_RESOURCE_STATES targetState) {
        if (!res || currentState == targetState) {
            return;
        }
        D3D12_RESOURCE_BARRIER& b = pendingBarriers[pendingBarrierCount++];
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        b.Transition.pResource = res;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = currentState;
        b.Transition.StateAfter = targetState;
        currentState = targetState;
    };

    auto flushBarriers = [&]() {
        if (pendingBarrierCount > 0) {
            commandList->ResourceBarrier(pendingBarrierCount, pendingBarriers.data());
            pendingBarrierCount = 0;
        }
    };

    // いかなる終了経路でも RenderGraph の宣言ステート (UNORDERED_ACCESS) へ確実に復帰させる RAII ガード
    struct RestoreStateGuard {
        std::function<void()> restore;
        ~RestoreStateGuard() {
            if (restore) {
                restore();
            }
        }
    } restoreGuard{[&]() {
        for (int32_t i = 0; i < 2; ++i) {
            queueTransition(velocityTex_[i].Get(), velState[i], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            queueTransition(densityTex_[i].Get(), denState[i], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            queueTransition(pressureTex_[i].Get(), pressState[i], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        queueTransition(divergenceTex_.Get(), divState, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        flushBarriers();
    }};

    const uint32_t dispatchX = (width_ + 15) / 16;
    const uint32_t dispatchY = (height_ + 15) / 16;

    // エンジン統一の ComputeRootSignature を設定 (SetDescriptorHeapsの切り替えは一切不要)
    commandList->SetComputeRootSignature(dxCommon_->GetComputeRootSignature());

    // 共通シミュレーション定数バッファ (CBV_b0: 解像度・デルタタイム等) はリセットパスを含め全パス共通で先行バインド
    commandList->SetComputeRootConstantBufferView((UINT)ComputeRootSlot::CBV_b0,
                                                  globalParamsCB_.GetGPUVirtualAddress(frameIndex));

    auto* injectCB = injectParamsCB_[frameIndex].Get();
    auto* mappedInject = mappedInjectParams_[frameIndex];

    // ゼロクリア（Reset）リクエスト処理: GPU上で両面（Ping-Pong）の速度・濃度・圧力・発散を完全にゼロ化
    if (localNeedsReset) {
        velocityPingPong_ = 0;
        densityPingPong_ = 0;
        pressurePingPong_ = 0;

        if (psoInject_ && injectCB && mappedInject) {
            commandList->SetPipelineState(psoInject_.Get());
            mappedInject[0].injectType = 3.0f; // Clear mode
            commandList->SetComputeRootConstantBufferView((UINT)ComputeRootSlot::CBV_b1,
                                                          injectCB->GetGPUVirtualAddress());

            for (int32_t i = 0; i < 2; ++i) {
                const int32_t srvIdx = 1 - i;
                // SRV側を NON_PIXEL_SHADER_RESOURCE、UAV側を UNORDERED_ACCESS へ正確に遷移
                queueTransition(velocityTex_[srvIdx].Get(), velState[srvIdx],
                                D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                queueTransition(densityTex_[srvIdx].Get(), denState[srvIdx],
                                D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                queueTransition(velocityTex_[i].Get(), velState[i], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                queueTransition(densityTex_[i].Get(), denState[i], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                flushBarriers();

                commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                                           pool->GetGPUHandle(velocitySrvIndices_[srvIdx]));
                commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t1,
                                                           pool->GetGPUHandle(densitySrvIndices_[srvIdx]));
                commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                           pool->GetGPUHandle(velocityUavIndices_[i]));
                commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u1,
                                                           pool->GetGPUHandle(densityUavIndices_[i]));
                commandList->Dispatch(dispatchX, dispatchY, 1);
            }
        }

        // ゼロ化された velocityTex_[0] を入力として R16_FLOAT の発散場・圧力場両面も確実に 0.0f へ初期化
        if (psoDivergence_) {
            queueTransition(velocityTex_[0].Get(), velState[0], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            queueTransition(divergenceTex_.Get(), divState, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            queueTransition(pressureTex_[0].Get(), pressState[0], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            queueTransition(pressureTex_[1].Get(), pressState[1], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            flushBarriers();

            commandList->SetPipelineState(psoDivergence_.Get());
            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                                       pool->GetGPUHandle(velocitySrvIndices_[0]));

            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                       pool->GetGPUHandle(divergenceUavIndex_));
            commandList->Dispatch(dispatchX, dispatchY, 1);

            for (int32_t i = 0; i < 2; ++i) {
                commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                           pool->GetGPUHandle(pressureUavIndices_[i]));
                commandList->Dispatch(dispatchX, dispatchY, 1);
            }
        }

        return; // リセットフレームは移流・解法処理をスキップ（restoreGuard により全テクスチャ UAV 復帰）
    }

    // ------------------------------------------------------------------------
    // 1. 半ラグランジュ移流 (Advection)
    // ------------------------------------------------------------------------
    commandList->SetPipelineState(psoAdvect_.Get());
    uint32_t readVel = velocityPingPong_;
    uint32_t writeVel = 1 - velocityPingPong_;
    uint32_t readDen = densityPingPong_;
    uint32_t writeDen = 1 - densityPingPong_;

    queueTransition(velocityTex_[readVel].Get(), velState[readVel], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    queueTransition(densityTex_[readDen].Get(), denState[readDen], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    queueTransition(velocityTex_[writeVel].Get(), velState[writeVel], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    queueTransition(densityTex_[writeDen].Get(), denState[writeDen], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    flushBarriers();

    commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                               pool->GetGPUHandle(velocitySrvIndices_[readVel]));
    commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t1,
                                               pool->GetGPUHandle(densitySrvIndices_[readDen]));
    commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                               pool->GetGPUHandle(velocityUavIndices_[writeVel]));
    commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u1,
                                               pool->GetGPUHandle(densityUavIndices_[writeDen]));
    commandList->Dispatch(dispatchX, dispatchY, 1);

    velocityPingPong_ = writeVel;
    densityPingPong_ = writeDen;

    // ------------------------------------------------------------------------
    // 2. 外力・染料の注入 (Injection Queue)
    // ------------------------------------------------------------------------
    if (psoInject_ && injectCB && mappedInject && !localInjections.empty()) {
        commandList->SetPipelineState(psoInject_.Get());

        uint32_t injectIndex = 0;
        for (const auto& req : localInjections) {
            if (injectIndex >= kMaxInjectionsPerFrame) {
                IRUFEMI_ASSERT_MSG(false, "FluidSimulation2D: Max injections per frame exceeded (limit: 64).");
                break;
            }

            mappedInject[injectIndex].injectPosUV = req.posUV;
            mappedInject[injectIndex].injectVelocity = req.velocity;
            mappedInject[injectIndex].injectColor = req.color;
            mappedInject[injectIndex].injectRadius = req.radius;
            mappedInject[injectIndex].vortexStrength = req.vortexStrength;
            mappedInject[injectIndex].pullStrength = req.pullStrength;
            mappedInject[injectIndex].injectType = req.type;

            D3D12_GPU_VIRTUAL_ADDRESS cbvAddress =
                injectCB->GetGPUVirtualAddress() + injectIndex * sizeof(InjectionParamsCB);
            commandList->SetComputeRootConstantBufferView((UINT)ComputeRootSlot::CBV_b1, cbvAddress);

            readVel = velocityPingPong_;
            writeVel = 1 - velocityPingPong_;
            readDen = densityPingPong_;
            writeDen = 1 - densityPingPong_;

            queueTransition(velocityTex_[readVel].Get(), velState[readVel],
                            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            queueTransition(densityTex_[readDen].Get(), denState[readDen],
                            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            queueTransition(velocityTex_[writeVel].Get(), velState[writeVel], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            queueTransition(densityTex_[writeDen].Get(), denState[writeDen], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            flushBarriers();

            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                                       pool->GetGPUHandle(velocitySrvIndices_[readVel]));
            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t1,
                                                       pool->GetGPUHandle(densitySrvIndices_[readDen]));
            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                       pool->GetGPUHandle(velocityUavIndices_[writeVel]));
            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u1,
                                                       pool->GetGPUHandle(densityUavIndices_[writeDen]));
            commandList->Dispatch(dispatchX, dispatchY, 1);

            velocityPingPong_ = writeVel;
            densityPingPong_ = writeDen;

            ++injectIndex;
        }
    }

    // ------------------------------------------------------------------------
    // 3. 渦度閉じ込め (Vorticity Confinement)
    // ------------------------------------------------------------------------
    if (psoVorticity_) {
        commandList->SetPipelineState(psoVorticity_.Get());
        readVel = velocityPingPong_;
        writeVel = 1 - velocityPingPong_;

        queueTransition(velocityTex_[readVel].Get(), velState[readVel], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        queueTransition(velocityTex_[writeVel].Get(), velState[writeVel], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        flushBarriers();

        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                                   pool->GetGPUHandle(velocitySrvIndices_[readVel]));
        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                   pool->GetGPUHandle(velocityUavIndices_[writeVel]));
        commandList->Dispatch(dispatchX, dispatchY, 1);

        velocityPingPong_ = writeVel;
    }

    // ------------------------------------------------------------------------
    // 4. 発散計算 (Divergence: ∇・u)
    // ------------------------------------------------------------------------
    if (psoDivergence_) {
        commandList->SetPipelineState(psoDivergence_.Get());
        queueTransition(velocityTex_[velocityPingPong_].Get(), velState[velocityPingPong_],
                        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        queueTransition(divergenceTex_.Get(), divState, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        flushBarriers();

        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                                   pool->GetGPUHandle(velocitySrvIndices_[velocityPingPong_]));
        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                   pool->GetGPUHandle(divergenceUavIndex_));
        commandList->Dispatch(dispatchX, dispatchY, 1);
    }

    // ------------------------------------------------------------------------
    // 5. 圧力ポアソン反復 (Jacobi: ∇²p = ∇・u)
    // ------------------------------------------------------------------------
    if (psoJacobi_) {
        commandList->SetPipelineState(psoJacobi_.Get());
        // gInDivergence は反復中不変 (register t1)
        queueTransition(divergenceTex_.Get(), divState, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        flushBarriers();

        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t1,
                                                   pool->GetGPUHandle(divergenceSrvIndex_));

        for (uint32_t iter = 0; iter < jacobiIterations_; ++iter) {
            uint32_t readPress = pressurePingPong_;
            uint32_t writePress = 1 - pressurePingPong_;

            queueTransition(pressureTex_[readPress].Get(), pressState[readPress],
                            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            queueTransition(pressureTex_[writePress].Get(), pressState[writePress],
                            D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            flushBarriers();

            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                                       pool->GetGPUHandle(pressureSrvIndices_[readPress]));
            commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                       pool->GetGPUHandle(pressureUavIndices_[writePress]));
            commandList->Dispatch(dispatchX, dispatchY, 1);

            pressurePingPong_ = writePress;
        }
    }

    // ------------------------------------------------------------------------
    // 6. 圧力勾配減算・非圧縮化投影 (Projection)
    // ------------------------------------------------------------------------
    if (psoProject_) {
        commandList->SetPipelineState(psoProject_.Get());
        readVel = velocityPingPong_;
        writeVel = 1 - velocityPingPong_;

        queueTransition(velocityTex_[readVel].Get(), velState[readVel], D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        queueTransition(pressureTex_[pressurePingPong_].Get(), pressState[pressurePingPong_],
                        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        queueTransition(velocityTex_[writeVel].Get(), velState[writeVel], D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        flushBarriers();

        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t0,
                                                   pool->GetGPUHandle(velocitySrvIndices_[readVel]));
        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::SRV_t1,
                                                   pool->GetGPUHandle(pressureSrvIndices_[pressurePingPong_]));
        commandList->SetComputeRootDescriptorTable((UINT)ComputeRootSlot::UAV_u0,
                                                   pool->GetGPUHandle(velocityUavIndices_[writeVel]));
        commandList->Dispatch(dispatchX, dispatchY, 1);

        velocityPingPong_ = writeVel;
    }
}

} // namespace Irufemi
