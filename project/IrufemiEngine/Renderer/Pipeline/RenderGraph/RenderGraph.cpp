#include "Renderer/Pipeline/RenderGraph/RenderGraph.h"
#include "Renderer/DrawManager.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/RenderTexture.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Profiler/GpuProfiler.h"
#include "Core/Math/MathFunction.h"
#include "Renderer/Data/RenderContext.h"
#include <algorithm>
#include <string>
#include "Core/Utility/StringUtility.h"

#ifdef USE_IMGUI
#include <imgui.h>
#endif

namespace Irufemi {

namespace {

constexpr D3D12_RESOURCE_STATES kWriteResourceStateMask =
    D3D12_RESOURCE_STATE_RENDER_TARGET | D3D12_RESOURCE_STATE_UNORDERED_ACCESS | D3D12_RESOURCE_STATE_DEPTH_WRITE |
    D3D12_RESOURCE_STATE_STREAM_OUT | D3D12_RESOURCE_STATE_COPY_DEST | D3D12_RESOURCE_STATE_RESOLVE_DEST;

bool IsWriteResourceState(D3D12_RESOURCE_STATES state) {
    return (state & kWriteResourceStateMask) != 0;
}

bool IsReadResourceState(D3D12_RESOURCE_STATES state) {
    // UNORDERED_ACCESS は Read-Modify-Write の両面を持つため安全側として Read にも含める
    return ((state & ~kWriteResourceStateMask) != 0) || ((state & D3D12_RESOURCE_STATE_UNORDERED_ACCESS) != 0);
}

} // namespace

void RenderGraph::AddPass(std::unique_ptr<IRenderPass> pass) {
    if (pass) {
        passes_.push_back(std::move(pass));
    }
}

void RenderGraph::InitializeTransientResourceManager(DirectXCommon* dxCommon) {
    // 一時レンダーターゲットをフレームごとに CreateCommittedResource するとヒッチと VRAM 断片化が起きるため、
    // 起動時に 512MB の専用 DEFAULT ヒープを一括確保し、PlacedResource のエイリアシング配置で使い回す。
    transientResourceManager_ = std::make_unique<TransientResourceManager>();
    transientResourceManager_->Initialize(dxCommon, 512 * 1024 * 1024); // 512MBへ拡大してOOMを防止
}

void RenderGraph::Execute(Irufemi::DrawManager* drawManager, IrufemiEngine* engine) {
    if (!engine || !drawManager) {
        return;
    }
    auto* dxCommon = drawManager->GetDxCommon();
    auto* cmdList = dxCommon ? dxCommon->GetCommandList() : nullptr;
    auto* device = dxCommon ? dxCommon->GetDevice() : nullptr;
    if (!dxCommon || !cmdList || !device) {
        return;
    }

    if (transientResourceManager_) {
        transientResourceManager_->ResetForFrame();
    }

    // RenderContext の構築
    Irufemi::RenderContext rc{};
    rc.engine = engine;
    rc.drawManager = drawManager;
    rc.dxCommon = dxCommon;
    rc.textureManager = engine ? engine->GetTextureManager() : nullptr;
    rc.fontManager = engine ? engine->GetFontManager() : nullptr;
    rc.psoManager = engine ? engine->GetPSOManager() : nullptr;
    rc.commandList = cmdList;

#ifdef EditorMode
    rc.isEditorMode = true;
    if (engine->GetMainRenderTexture()) {
        rc.outputResource = engine->GetMainRenderTexture()->GetResource();
        rc.outputRTV = engine->GetMainRenderTexture()->GetRtvHandle();
    }
    rc.viewport.Width = static_cast<float>(engine->GetGameResolutionWidth());
    rc.viewport.Height = static_cast<float>(engine->GetGameResolutionHeight());
    rc.viewport.TopLeftX = 0.0f;
    rc.viewport.TopLeftY = 0.0f;
    rc.viewport.MinDepth = 0.0f;
    rc.viewport.MaxDepth = 1.0f;

    rc.scissorRect.left = 0;
    rc.scissorRect.right = engine->GetGameResolutionWidth();
    rc.scissorRect.top = 0;
    rc.scissorRect.bottom = engine->GetGameResolutionHeight();
#else
    rc.isEditorMode = false;
    rc.outputResource = nullptr;
    if (dxCommon) {
        rc.outputRTV = dxCommon->GetRtvHandles(dxCommon->GetCurrentBackBufferIndex());
    }
    if (engine) {
        float clientW = static_cast<float>(engine->GetClientWidth());
        float clientH = static_cast<float>(engine->GetClientHeight());
        float gameW = static_cast<float>(engine->GetGameResolutionWidth());
        float gameH = static_cast<float>(engine->GetGameResolutionHeight());
        Irufemi::Math::LetterboxInfo view = Irufemi::Math::CalculateLetterbox(clientW, clientH, gameW, gameH);

        rc.viewport.Width = view.viewW;
        rc.viewport.Height = view.viewH;
        rc.viewport.TopLeftX = view.viewX;
        rc.viewport.TopLeftY = view.viewY;
        rc.viewport.MinDepth = 0.0f;
        rc.viewport.MaxDepth = 1.0f;

        rc.scissorRect.left = static_cast<LONG>(view.viewX);
        rc.scissorRect.right = static_cast<LONG>(view.viewX + view.viewW);
        rc.scissorRect.top = static_cast<LONG>(view.viewY);
        rc.scissorRect.bottom = static_cast<LONG>(view.viewY + view.viewH);
    }
#endif

    // 1. Compile Phase (全パスの Setup を実行し、入出力リソース要求を宣言的に収集)
    //    パスの実行順は登録順の線形実行とし、毎フレームの DAG トポロジカルソート負荷を抑えている。
    for (size_t i = 0; i < passes_.size(); ++i) {
        builder_.SetCurrentPassIndex(i);
        passes_[i]->Setup(builder_, rc);
    }

    const auto& transientDescs = builder_.GetTransientDescs();
    const auto& transientUsages = builder_.GetTransientUsages();

    // 1.5 Pass Culling Phase (Dead Pass Elimination)
    //     最終出力・外部リソースへ寄与しない純粋な中間 TransientResource 生成パスを後方到達可能性解析で特定し、
    //     不要な実行・バリア発行・物理VRAM確保を連鎖的にスキップする。
    std::vector<bool> passAlive(passes_.size(), true);
    if (enablePassCulling_ && !passes_.empty()) {
        std::vector<bool> writesExternal(passes_.size(), false);
        std::vector<bool> writesTransient(passes_.size(), false);
        std::vector<std::vector<size_t>> passTransientUsageIndices(passes_.size());

        for (const auto& usage : builder_.GetUsages()) {
            if (usage.passIndex < passes_.size() && usage.resource && IsWriteResourceState(usage.state)) {
                writesExternal[usage.passIndex] = true;
            }
        }

        for (size_t idx = 0; idx < transientUsages.size(); ++idx) {
            const auto& usage = transientUsages[idx];
            if (usage.passIndex < passes_.size()) {
                passTransientUsageIndices[usage.passIndex].push_back(idx);
                if (IsWriteResourceState(usage.state)) {
                    writesTransient[usage.passIndex] = true;
                }
            }
        }

        // 保守的 Root 判定:
        // 1) 明示的に MarkSideEffect() されたパス
        // 2) 外部・永続リソースへ書き込むパス
        // 3) TransientResource への書き込みを行わないパス（直接バックバッファへ描くUIパス等の暗黙副作用を保護）
        std::fill(passAlive.begin(), passAlive.end(), false);
        for (size_t i = 0; i < passes_.size(); ++i) {
            if (builder_.IsSideEffectPass(i) || writesExternal[i] || !writesTransient[i]) {
                passAlive[i] = true;
            }
        }

        // 後方到達可能性解析（線形実行順のため後ろから前への1パス走査で厳密に解決可能）
        std::vector<bool> transientNeeded(transientDescs.size(), false);
        for (size_t rev = passes_.size(); rev > 0; --rev) {
            const size_t passIdx = rev - 1;

            if (!passAlive[passIdx]) {
                for (size_t usageIdx : passTransientUsageIndices[passIdx]) {
                    const auto& usage = transientUsages[usageIdx];
                    if (usage.handle < transientNeeded.size() && IsWriteResourceState(usage.state) &&
                        transientNeeded[usage.handle]) {
                        passAlive[passIdx] = true;
                        break;
                    }
                }
            }

            if (passAlive[passIdx]) {
                for (size_t usageIdx : passTransientUsageIndices[passIdx]) {
                    const auto& usage = transientUsages[usageIdx];
                    if (usage.handle < transientNeeded.size() && IsReadResourceState(usage.state)) {
                        transientNeeded[usage.handle] = true;
                    }
                }
            }
        }
    }

    // 2. Resource Allocation Phase (Transient Resource の寿命計算とメモリエイリアシング)
    //    各一時リソースが「最初の使用パス〜最後の使用パス」までしか生存しないことを利用し、
    //    寿命が重ならないリソース同士を同一ヒープオフセットへ重ねて配置することで VRAM ピークを削減する。
    struct TransientResourceLifetime {
        size_t firstPass = static_cast<size_t>(-1);
        size_t lastPass = 0;
        uint64_t size = 0;
        uint64_t alignment = 0;
        uint64_t offset = 0;
        ID3D12Resource* physicalResource = nullptr;
    };

    std::vector<TransientResourceLifetime> lifetimes(transientDescs.size());

    for (size_t i = 0; i < transientDescs.size(); ++i) {
        auto info = device->GetResourceAllocationInfo(0, 1, &transientDescs[i].desc);
        lifetimes[i].size = info.SizeInBytes;
        lifetimes[i].alignment = info.Alignment;
    }

    for (const auto& usage : transientUsages) {
        IRUFEMI_ASSERT_MSG(usage.handle < lifetimes.size(), "RenderGraph: TransientResource handle is out of range.");
        if (usage.passIndex >= passAlive.size() || !passAlive[usage.passIndex]) {
            continue; // カリングされたパスの使用履歴は寿命計算から除外し、専用VRAM確保もスキップする
        }
        auto& lf = lifetimes[usage.handle];
        if (lf.firstPass == static_cast<size_t>(-1)) {
            lf.firstPass = usage.passIndex;
        }
        lf.lastPass = (std::max)(lf.lastPass, usage.passIndex);
    }

    transientPhysicalResources_.resize(transientDescs.size(), nullptr);

    // RenderTexture をサイズに合わせて拡張（既存のものは再利用）
    while (transientRenderTextures_.size() < transientDescs.size()) {
        transientRenderTextures_.push_back(std::make_unique<RenderTexture>());
    }

    // エイリアシングによるヒープオフセットの決定 (貪欲法):
    // 先行配置済みリソースと「生存期間（overlapTime）」かつ「メモリ範囲」の両方が重なる場合のみ、
    // その直後のアライメント境界へずらして配置する。寿命が重ならなければ同じオフセットを再利用する。
    for (size_t i = 0; i < lifetimes.size(); ++i) {
        if (lifetimes[i].firstPass == static_cast<size_t>(-1)) {
            continue; // どのパスからも参照されない未使用リソースは物理確保をスキップ（動的リソース縮退）
        }

        uint64_t requiredSize = lifetimes[i].size;
        uint64_t alignment = lifetimes[i].alignment;
        uint64_t bestOffset = 0;

        bool placed = false;
        while (!placed) {
            placed = true;
            for (size_t j = 0; j < i; ++j) {
                if (lifetimes[j].firstPass == static_cast<size_t>(-1)) {
                    continue;
                }

                // 寿命が重なるか？
                bool overlapTime = (lifetimes[i].firstPass <= lifetimes[j].lastPass) &&
                                   (lifetimes[i].lastPass >= lifetimes[j].firstPass);
                if (overlapTime) {
                    uint64_t startI = bestOffset;
                    uint64_t endI = startI + requiredSize;
                    uint64_t startJ = lifetimes[j].offset;
                    uint64_t endJ = startJ + lifetimes[j].size;

                    // メモリ領域も重なるなら、J の後ろの alignment 境界（ビットマスク切り上げ）へ配置を試みる
                    if (startI < endJ && endI > startJ) {
                        bestOffset = (endJ + alignment - 1) & ~(alignment - 1);
                        placed = false;
                        break;
                    }
                }
            }
        }
        lifetimes[i].offset = bestOffset;

        // PlacedResource の生成
        if (transientResourceManager_) {
            IRUFEMI_ASSERT_MSG(bestOffset + requiredSize <= transientResourceManager_->GetHeapSize(),
                               "RenderGraph: TransientResource heap size exceeded!");
            const auto& tDesc = transientDescs[i];
            D3D12_RESOURCE_STATES actualState = D3D12_RESOURCE_STATE_COMMON;
            lifetimes[i].physicalResource = transientResourceManager_->AcquirePlacedResource(
                tDesc.desc, bestOffset, D3D12_RESOURCE_STATE_COMMON, tDesc.hasClearValue ? &tDesc.clearValue : nullptr,
                &actualState);
            IRUFEMI_ASSERT_MSG(lifetimes[i].physicalResource != nullptr,
                               "RenderGraph: Failed to acquire placed resource from TransientResourceManager.");
            if (lifetimes[i].physicalResource) {
                // キャッシュ再利用時の実ステートを正確に登録（不正なCOMMON仮定バリアを防止）
                bool isBuffer = (tDesc.desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER);
                resourceStates_[lifetimes[i].physicalResource] = {actualState, isBuffer};

#if defined(_DEBUG)
                std::wstring wname = ConvertString(tDesc.name);
                lifetimes[i].physicalResource->SetName(wname.c_str());
#endif

                // RenderTextureラッパーも初期化
                transientRenderTextures_[i]->InitializeFromResource(drawManager->GetDxCommon(),
                                                                    lifetimes[i].physicalResource, tDesc.desc.Format);
            }
        }
        transientPhysicalResources_[i] = lifetimes[i].physicalResource;
    }

    // 3. Execution Phase (自動バリア発行と各パスの描画コマンド積み込み)
    //    直前ステート（resourceStates_）とパス要求ステートの差分から最小限のバリアのみを1回へまとめて発行する。
    uint32_t frameExecutedPasses = 0;
    uint32_t frameTransitionBarriers = 0;
    uint32_t frameAliasingBarriers = 0;
    std::vector<D3D12_RESOURCE_BARRIER> barriers;
    barriers.reserve(16);
    for (size_t passIdx = 0; passIdx < passes_.size(); ++passIdx) {
        if (!passAlive[passIdx]) {
            continue; // Dead Pass Elimination により不要と判定されたパスをスキップ
        }
        ++frameExecutedPasses;

        auto& pass = passes_[passIdx];
        barriers.clear();

        // このパスで最初に使われる Transient Resource に対するエイリアシングバリア
        // DirectX 12 公式仕様（Simple Model）:
        // pResourceBefore を nullptr に指定することで、該当ヒープ領域の先行リソースとのエイリアシング競合を解消し、
        // pResourceAfter をアクティブ化する。
        for (size_t i = 0; i < lifetimes.size(); ++i) {
            if (lifetimes[i].firstPass == passIdx && lifetimes[i].physicalResource) {
                D3D12_RESOURCE_BARRIER b{};
                b.Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
                b.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
                b.Aliasing.pResourceBefore = nullptr;
                b.Aliasing.pResourceAfter = lifetimes[i].physicalResource;
                barriers.push_back(b);
                ++frameAliasingBarriers;
            }
        }

        // 通常リソースの Transition バリア
        for (const auto& usage : builder_.GetUsages()) {
            if (usage.passIndex != passIdx || !usage.resource) {
                continue;
            }

            auto it = resourceStates_.find(usage.resource);
            D3D12_RESOURCE_STATES currentState =
                (it != resourceStates_.end()) ? it->second.state : D3D12_RESOURCE_STATE_COMMON;

            if (currentState != usage.state) {
                D3D12_RESOURCE_BARRIER b{};
                b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                b.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
                b.Transition.pResource = usage.resource;
                b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                b.Transition.StateBefore = currentState;
                b.Transition.StateAfter = usage.state;
                barriers.push_back(b);
                ++frameTransitionBarriers;

                bool isBuffer = (it != resourceStates_.end())
                                    ? it->second.isBuffer
                                    : (usage.resource->GetDesc().Dimension == D3D12_RESOURCE_DIMENSION_BUFFER);
                resourceStates_[usage.resource] = {usage.state, isBuffer};
            }
        }

        // Transient リソースの Transition バリア
        for (const auto& usage : transientUsages) {
            if (usage.passIndex != passIdx) {
                continue;
            }
            auto* res = lifetimes[usage.handle].physicalResource;
            if (!res) {
                continue;
            }

            auto it = resourceStates_.find(res);
            D3D12_RESOURCE_STATES currentState =
                (it != resourceStates_.end()) ? it->second.state : D3D12_RESOURCE_STATE_COMMON;

            if (currentState != usage.state) {
                D3D12_RESOURCE_BARRIER b{};
                b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                b.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
                b.Transition.pResource = res;
                b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                b.Transition.StateBefore = currentState;
                b.Transition.StateAfter = usage.state;
                barriers.push_back(b);
                ++frameTransitionBarriers;

                bool isBuffer = (it != resourceStates_.end()) ? it->second.isBuffer : false;
                resourceStates_[res] = {usage.state, isBuffer};
            }
        }

        if (!barriers.empty()) {
            cmdList->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
        }

        // パスの実行（GpuProfiler セッション中はパス名で自動スコープ計測）
        {
            IRUFEMI_GPU_PROFILE_SCOPE(dxCommon ? dxCommon->GetGpuProfiler() : nullptr, cmdList, pass->GetPassName());
            pass->Execute(rc);
        }
    }

    // 全パス実行後、要求された最終ステートへの TransitionBarrier を発行
    std::vector<D3D12_RESOURCE_BARRIER> finalBarriers;
    for (const auto& [resource, finalState] : finalResourceStates_) {
        if (!resource) {
            continue;
        }
        auto it = resourceStates_.find(resource);
        D3D12_RESOURCE_STATES currentState =
            (it != resourceStates_.end()) ? it->second.state : D3D12_RESOURCE_STATE_COMMON;

        if (currentState != finalState) {
            D3D12_RESOURCE_BARRIER b{};
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
            b.Transition.pResource = resource;
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore = currentState;
            b.Transition.StateAfter = finalState;
            finalBarriers.push_back(b);

            bool isBuffer = (it != resourceStates_.end())
                                ? it->second.isBuffer
                                : (resource->GetDesc().Dimension == D3D12_RESOURCE_DIMENSION_BUFFER);
            resourceStates_[resource] = {finalState, isBuffer};
        }
    }

    if (!finalBarriers.empty()) {
        cmdList->ResourceBarrier(static_cast<UINT>(finalBarriers.size()), finalBarriers.data());
        frameTransitionBarriers += static_cast<uint32_t>(finalBarriers.size());
    }

    // 読み取り専用フレーム統計スナップショットを更新
    lastFrameStats_.executedPassCount = frameExecutedPasses;
    lastFrameStats_.culledPassCount = static_cast<uint32_t>(passes_.size()) - frameExecutedPasses;
    lastFrameStats_.transitionBarrierCount = frameTransitionBarriers;
    lastFrameStats_.aliasingBarrierCount = frameAliasingBarriers;
    lastFrameStats_.memoryStats =
        transientResourceManager_ ? transientResourceManager_->GetCurrentFrameStats() : TransientMemoryStats{};

    // 一時リソースの最終ステートを TransientResourceManager に同期
    if (transientResourceManager_) {
        for (auto* res : transientPhysicalResources_) {
            if (res) {
                auto it = resourceStates_.find(res);
                if (it != resourceStates_.end()) {
                    transientResourceManager_->UpdateResourceState(res, it->second.state);
                }
            }
        }
    }

    // DirectX 12 公式仕様 (Resource State Transitions):
    // バッファリソース（isBuffer == true）は ExecuteCommandLists 境界を跨ぐと
    // 自動的に D3D12_RESOURCE_STATE_COMMON へディケイ（復帰）するため、フレーム終了時に消去する。
    // 一方、テクスチャ（ShadowMap, MainRenderTarget等）はステートを維持するため次フレームへ引き継ぐ。
    // ※生ポインタへの GetDesc() は一切行わず、登録時に安全に記録した isBuffer フラグのみを用いて消去する。
    for (auto it = resourceStates_.begin(); it != resourceStates_.end();) {
        if (it->second.isBuffer) {
            it = resourceStates_.erase(it);
        } else {
            ++it;
        }
    }
    finalResourceStates_.clear();
}

void RenderGraph::ClearPasses() {
    passes_.clear();
    builder_.Clear();
}

void RenderGraph::ResetStates() {
    resourceStates_.clear();
    finalResourceStates_.clear();
}

void RenderGraph::OnResize() {
    // 破棄される一時リソースのみステート追跡から除外（永続リソースのステートは維持してバリア不整合を防止）
    for (auto* res : transientPhysicalResources_) {
        if (res) {
            resourceStates_.erase(res);
        }
    }
    transientPhysicalResources_.clear();

    if (transientResourceManager_) {
        transientResourceManager_->ClearCache();
    }
}

void RenderGraph::SetInitialResourceState(ID3D12Resource* resource, D3D12_RESOURCE_STATES state) {
    if (resource) {
        bool isBuffer = (resource->GetDesc().Dimension == D3D12_RESOURCE_DIMENSION_BUFFER);
        resourceStates_[resource] = {state, isBuffer};
    }
}

void RenderGraph::SetFinalResourceState(ID3D12Resource* resource, D3D12_RESOURCE_STATES state) {
    if (resource) {
        finalResourceStates_[resource] = state;
    }
}

#ifdef USE_IMGUI
void RenderGraph::DebugUI() {
    if (ImGui::CollapsingHeader("RenderGraph Execution & Culling", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Enable Pass Culling (Dead Pass Elimination)", &enablePassCulling_);
        ImGui::Text("Passes: Executed %u | Culled %u (Total %u)", lastFrameStats_.executedPassCount,
                    lastFrameStats_.culledPassCount,
                    lastFrameStats_.executedPassCount + lastFrameStats_.culledPassCount);
        ImGui::Text("Barriers: Transition %u | Aliasing %u", lastFrameStats_.transitionBarrierCount,
                    lastFrameStats_.aliasingBarrierCount);
    }
    if (transientResourceManager_) {
        transientResourceManager_->DebugUI();
    }
}
#endif

} // namespace Irufemi
