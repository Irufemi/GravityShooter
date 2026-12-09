#include "Renderer/Pipeline/RenderGraph/PostUIPass.h"
#include "Core/Math/Math.h"
#include "Renderer/DrawManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Renderer/PostProcess/PostProcessManager.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "Renderer/Data/RenderContext.h"

namespace Irufemi {

void PostUIPass::Setup(RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
    if (rc.isEditorMode) {
        if (rc.engine && rc.engine->GetMainRenderTexture()) {
            builder.RequireState(rc.engine->GetMainRenderTexture()->GetResource(), D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
    } else {
        if (rc.outputResource) {
            builder.RequireState(rc.outputResource, D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
    }
}

void PostUIPass::Execute(const Irufemi::RenderContext& rc) {
    auto* drawManager = rc.drawManager;
    auto* engine = rc.engine;
    if (!drawManager || !engine) {
        return;
    }

    auto ppMgr = engine->GetPostProcessManager();
    if (!ppMgr) {
        return;
    }

    const auto& activeModes = ppMgr->GetActiveModes(PostProcessManager::Layer::PostUI);
    if (activeModes.empty()) {
        return;
    }

    auto* dxCommon = drawManager->GetDxCommon();
    if (!dxCommon) {
        return;
    }
    auto* cmdList = dxCommon->GetCommandList();

    // 画面遷移フェード（暗転）の描画
    for (auto mode : activeModes) {
        if (mode == PostProcessManager::Mode::Fade) {
            const auto& fade = ppMgr->GetFadeParams();
            if (fade.intensity <= 0.0001f) {
                continue;
            }

            // DrawManagerの中央フレームリソースからフェード用定数バッファアドレスを更新・取得
            D3D12_GPU_VIRTUAL_ADDRESS cbAddress =
                drawManager->UpdateAndGetFadeConstantBuffer(fade.color, fade.intensity);
            if (cbAddress == 0) {
                continue;
            }

            // ターゲットおよびビューポートの設定
            cmdList->OMSetRenderTargets(1, &rc.outputRTV, false, nullptr);
            cmdList->RSSetViewports(1, &rc.viewport);
            cmdList->RSSetScissorRects(1, &rc.scissorRect);

            // アルファブレンドでオーバーレイ描画
            engine->SetBlend(Irufemi::BlendMode::kBlendModeNormal);
            engine->SetDepthWrite(PSOManager::DepthWrite::Disable);
            engine->SetCull(PSOManager::CullMode::None);
            engine->ApplyPSO("FadeOverlay");

            cmdList->SetGraphicsRootSignature(dxCommon->GetRootSignature());
            cmdList->SetGraphicsRootConstantBufferView(static_cast<UINT>(RootSlot::Material), cbAddress);

            cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            cmdList->IASetVertexBuffers(0, 0, nullptr);
            cmdList->DrawInstanced(3, 1, 0, 0);
        }
    }
}

} // namespace Irufemi
