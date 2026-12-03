#include "./Object2D.hlsli"

// 2D Rounded Box SDF スポットライトマスク固有パラメータ (RootSlot::Special = b6)
cbuffer SpotlightParamsCB : register(b6) {
    float4 gOverlayColor;    // rgb: 周囲暗幕色, a: 暗幕不透明度 (0.0〜1.0)
    float4 gRingColor;       // rgb: 発光枠線色, a: 枠線強度
    float2 gCenterPx;        // 注目中心（論理UIピクセル座標、左上原点）
    float2 gHalfSizePx;      // 穴の半径（真円なら x == y、角丸四角なら width/2, height/2）
    float2 gResolution;      // 画面解像度（GetGameResolution() から動的取得）
    float  gCornerRadiusPx;  // 角丸半径（真円なら gHalfSizePx.x と同値）
    float  gFeatherPx;       // 穴境界のソフトぼかし幅 (px)
    float  gRingThicknessPx; // 枠線コアの太さ (px)
    float  gRingGlowPx;      // 枠線グローの広がり幅 (px)
    float  gIntensity;       // 全体フェード強度 (0.0〜1.0)
    float  gTime;            // パルス演出用経過時間 (sec)
};

// 2D Rounded Box SDF: 負値が穴の内側、0が境界、正値が外側の暗転領域
float SdRoundedBox(float2 p, float2 halfSize, float cornerRadius) {
    float r = min(cornerRadius, min(halfSize.x, halfSize.y));
    float2 q = abs(p) - (halfSize - r);
    return length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - r;
}

PixelShaderOutput main(VertexShaderOutput input) {
    PixelShaderOutput output;

    if (gIntensity <= 0.0001f) {
        output.color = float4(0.0f, 0.0f, 0.0f, 0.0f);
        return output;
    }

    float2 pixelPos = input.texcoord * gResolution;
    float2 localPos = pixelPos - gCenterPx;

    float d = SdRoundedBox(localPos, max(gHalfSizePx, float2(1.0f, 1.0f)), gCornerRadiusPx);

    // 1. 周囲暗転マスク（穴の内側は完全透過、外側はソフトに暗転）
    float featherHalf = max(gFeatherPx * 0.5f, 0.5f);
    float holeMask = smoothstep(-featherHalf, featherHalf, d);
    float darkAlpha = saturate(gOverlayColor.a * holeMask);

    // 2. 注目境界のFCS発光リング枠＋柔らかいにじみグロー
    float pulse = 0.88f + 0.12f * sin(gTime * 5.0f);
    float halfThick = max(gRingThicknessPx * 0.5f, 0.5f);
    float ringCore = 1.0f - smoothstep(halfThick * 0.4f, halfThick + 1.0f, abs(d));
    float ringGlow = exp(-abs(d) / max(gRingGlowPx, 1.0f)) * 0.42f;
    float ringFactor = saturate((ringCore + ringGlow) * gRingColor.a * pulse);

    // 3. 暗幕と発光枠をアルファ合成して出力
    float outAlpha = saturate(darkAlpha + ringFactor * (1.0f - darkAlpha));
    float3 outRgb = float3(0.0f, 0.0f, 0.0f);
    if (outAlpha > 0.0001f) {
        outRgb = (gOverlayColor.rgb * darkAlpha * (1.0f - ringFactor) + gRingColor.rgb * ringFactor) / outAlpha;
    }

    output.color = float4(outRgb, outAlpha * saturate(gIntensity));
    return output;
}
