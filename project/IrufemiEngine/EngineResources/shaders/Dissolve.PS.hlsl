#include "PostProcessParameters.hlsli"
#include "Fullscreen.hlsli"
#include "Bindless.hlsli"
#include "PostProcessBindlessParams.hlsli"

SamplerState gSampler : register(s0);



ConstantBuffer<DissolveParams> gParams : register(b0);



PixelShaderOutput main(VertexShaderOutput input) {
    PixelShaderOutput output;

    // マスク（ノイズ）をサンプリング
    float32_t mask = gExtraTexture.Sample(gSampler, input.texcoord).r;

    // 閾値以下ならピクセルを棄却
    if (mask <= gParams.threshold) {
        discard;
    }

    // メインテクスチャをサンプリング
    output.color = gTexture.Sample(gSampler, input.texcoord);

    // エッジ部分のハイライト
    // threshold ~ threshold + edgeRange の範囲を 1.0 ~ 0.0 に変換
    float32_t edge = 1.0f - smoothstep(gParams.threshold, gParams.threshold + gParams.edgeRange, mask);
    
    // エッジ領域に近いほど指定色を加算し、発光表現を行う
    output.color.rgb += edge * gParams.edgeColor.rgb;

    return output;
}
