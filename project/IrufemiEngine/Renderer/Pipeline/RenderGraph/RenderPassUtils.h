#pragma once

#include "Core/System/IrufemiEngine.h"
#include "Renderer/DrawManager.h"
#include "Renderer/Pipeline/PSOManager.h"
#include <d3d12.h>

namespace Irufemi {

/**
 * @struct RenderStateTracker
 * @brief RenderPass 内の Blend / DepthWrite / Cull / PSO / CustomCBV の状態キャッシュを管理し、
 *        変化があった場合のみパイプライン状態を再適用するユーティリティ
 */
struct RenderStateTracker {
    BlendMode currentBlend = BlendMode::kBlendModeNormal;
    PSOManager::DepthWrite currentDepth = PSOManager::DepthWrite::Enable;
    PSOManager::CullMode currentCull = PSOManager::CullMode::Back;
    ID3D12PipelineState* currentCustomPSO = nullptr;
    D3D12_GPU_VIRTUAL_ADDRESS currentCustomCBV = 0;
    bool psoApplied = false;
    bool first = true;

    /**
     * @brief キャッシュされたパイプライン状態を初期状態へリセットする
     */
    void Reset() {
        currentBlend = BlendMode::kBlendModeNormal;
        currentDepth = PSOManager::DepthWrite::Enable;
        currentCull = PSOManager::CullMode::Back;
        currentCustomPSO = nullptr;
        currentCustomCBV = 0;
        psoApplied = false;
        first = true;
    }

    /**
     * @brief 単一パケットに対して必要に応じて PSO・状態・カスタムCBV を適用し描画関数を実行する
     * @tparam Packet パケット型（blendMode / depthWrite / cullMode / customPSO / customCBVAddress を持つ）
     * @tparam ApplyDefaultPSO デフォルト PSO 適用関数
     * @tparam BindCustomPSO カスタム PSO バインド関数
     * @tparam DrawFunc 描画コールバック
     */
    template <typename Packet, typename ApplyDefaultPSO, typename BindCustomPSO, typename DrawFunc>
    void ApplyAndDraw(IrufemiEngine* engine, const Packet& packet, ApplyDefaultPSO&& applyDefaultPSO,
                      BindCustomPSO&& bindCustomPSO, DrawFunc&& drawFunc) {
        const bool stateChanged = first || packet.blendMode != currentBlend || packet.depthWrite != currentDepth ||
                                  packet.cullMode != currentCull;
        const bool psoChanged = (packet.customPSO != currentCustomPSO);

        if (stateChanged || psoChanged || !psoApplied) {
            engine->SetBlend(packet.blendMode);
            engine->SetDepthWrite(packet.depthWrite);
            engine->SetCull(packet.cullMode);

            if (packet.customPSO) {
                bindCustomPSO(packet.customPSO);
            } else {
                applyDefaultPSO();
            }

            currentBlend = packet.blendMode;
            currentDepth = packet.depthWrite;
            currentCull = packet.cullMode;
            currentCustomPSO = packet.customPSO;
            currentCustomCBV = 0; // Force re-bind on state/PSO change
            psoApplied = true;
            first = false;
        }

        if (packet.customCBVAddress != 0 && packet.customCBVAddress != currentCustomCBV) {
            engine->BindCustomConstantBuffer(packet.customCBVAddress);
            currentCustomCBV = packet.customCBVAddress;
        }

        drawFunc(packet);
    }
};

/**
 * @brief パケットキュー全体を PSO 状態キャッシュ付きで描画する共通ヘルパー
 */
template <typename Queue, typename ApplyDefaultPSO, typename BindCustomPSO, typename DrawFunc>
void DrawQueueWithPSO(IrufemiEngine* engine, const Queue& queue, ApplyDefaultPSO&& applyDefaultPSO,
                      BindCustomPSO&& bindCustomPSO, DrawFunc&& drawFunc) {
    if (queue.empty()) {
        return;
    }
    RenderStateTracker tracker;
    for (const auto& packet : queue) {
        tracker.ApplyAndDraw(engine, packet, applyDefaultPSO, bindCustomPSO, drawFunc);
    }
}

} // namespace Irufemi
