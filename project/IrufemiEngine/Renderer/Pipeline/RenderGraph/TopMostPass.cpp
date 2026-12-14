#include "Renderer/Pipeline/RenderGraph/TopMostPass.h"
#include "Renderer/DrawManager.h"
#include "Core/System/IrufemiEngine.h"
#include "Core/Math/MathFunction.h"
#include "RHI/DirectX12/DirectXCommon.h"
#include "RHI/DirectX12/RenderTexture.h"
#include "Renderer/Pipeline/RenderGraph/RenderGraphBuilder.h"
#include "Renderer/Pipeline/RenderGraph/RenderPassUtils.h"
#include "Renderer/Data/RenderContext.h"

namespace Irufemi {

void TopMostPass::Setup(RenderGraphBuilder& builder, const Irufemi::RenderContext& rc) {
    if (rc.outputResource) {
        builder.RequireState(rc.outputResource, D3D12_RESOURCE_STATE_RENDER_TARGET);
    }
}

void TopMostPass::Execute(const Irufemi::RenderContext& rc) {
    auto* drawManager = rc.drawManager;
    auto* engine = rc.engine;
    if (!drawManager || !engine) {
        return;
    }
    auto* cmdList = drawManager->GetDxCommon()->GetCommandList();

    // 深度バッファは無効化(TopMostのため)、出力先RTVとビューポート・シザーを適用
    cmdList->OMSetRenderTargets(1, &rc.outputRTV, false, nullptr);
    cmdList->RSSetViewports(1, &rc.viewport);
    cmdList->RSSetScissorRects(1, &rc.scissorRect);

    // キューの描画関数を定義
    auto DrawWithPSO = [&](const auto& queue, auto drawFunc, const char* psoName) {
        DrawQueueWithPSO(
            engine, queue, [&]() { engine->ApplyPSO(psoName); },
            [&](ID3D12PipelineState* pso) { drawManager->BindPSO(pso); }, drawFunc);
    };

    // 出力先フォーマットに応じた PSO 名の決定
    // エディタモード時は MainRenderTexture (UNORM)、スタンドアロン時はバックバッファ (SRGB) 用 PSO を使用
    const char* spritePso = rc.isEditorMode ? "Sprite" : "SpriteForBackBuffer";
    const char* spriteBatchPso = rc.isEditorMode ? "SpriteBatch" : "SpriteBatchForBackBuffer";
    const char* textPso = rc.isEditorMode ? "Text" : "TextForBackBuffer";

    // 最前面スプライト
    DrawWithPSO(
        drawManager->GetTopMostSpriteQueue(), [&](const auto& p) { drawManager->DrawSprite(p); }, spritePso);

    // 最前面スプライトバッチ
    DrawWithPSO(
        drawManager->GetTopMostSpriteBatchQueue(), [&](const auto& p) { drawManager->DrawTopMostSpriteBatch(p); },
        spriteBatchPso);

    // 最前面テキスト
    DrawWithPSO(
        drawManager->GetTopMostTextQueue(), [&](const auto& p) { drawManager->DrawText(p); }, textPso);
}

} // namespace Irufemi
