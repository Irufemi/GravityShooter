#include "./Object2D.hlsli"

// 2D Rounded Box SDF マルチスポットライトマスク固有パラメータ (RootSlot::Special = b6)
// 最大8スポットを1ドローコールで同時評価し、Primary（操作対象）とSecondary（文脈対象）を階層強調する
cbuffer SpotlightParamsCB : register(b6) {
    float4 gOverlayColor;        // rgb: 周囲暗幕色, a: 暗幕不透明度 (0.0〜1.0)
    float4 gPrimaryRingColor;    // rgb: Primary発光枠線色, a: 枠線強度
    float4 gSecondaryRingColor;  // rgb: Secondary控えめ枠線色, a: 枠線強度
    float2 gResolution;          // 画面解像度（GetGameResolution() から動的取得）
    float  gFeatherPx;           // 穴境界のソフトぼかし幅 (px)
    float  gRingThicknessPx;     // 枠線コアの太さ (px)
    float  gRingGlowPx;          // 枠線グローの広がり幅 (px)
    float  gIntensity;           // 全体フェード強度 (0.0〜1.0)
    float  gTime;                // パルス演出用経過時間 (sec)
    int    gSpotCount;           // 有効スポット数 (1〜8)
    float4 gSpotRects[8];        // xy: 中心座標(px), zw: 半幅・半高(px)
    float4 gSpotStyles[8];       // x: 角丸半径(px), y: リング個別強度(0〜1), z: isSecondary(0=Primary, 1=Secondary), w: unused
};

// 2D Rounded Box SDF: 負値が穴の内側、0が境界、正値が外側の暗転領域
float SdRoundedBox(float2 p, float2 halfSize, float cornerRadius) {
    float r = min(cornerRadius, min(halfSize.x, halfSize.y));
    float2 q = abs(p) - (halfSize - r);
    return length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - r;
}

PixelShaderOutput main(VertexShaderOutput input) {
    PixelShaderOutput output;

    int count = clamp(gSpotCount, 0, 8);
    if (gIntensity <= 0.0001f || count <= 0) {
        output.color = float4(0.0f, 0.0f, 0.0f, 0.0f);
        return output;
    }

    float2 pixelPos = input.texcoord * gResolution;
    float halfThick = max(gRingThicknessPx * 0.5f, 0.5f);
    float glowWidth = max(gRingGlowPx, 1.0f);
    float primaryPulse = 0.86f + 0.14f * sin(gTime * 5.2f);

    float dUnion = 1e6f;
    float bestRingAlpha = 0.0f;
    float3 bestRingColor = gPrimaryRingColor.rgb;

    [unroll]
    for (int i = 0; i < 8; ++i) {
        if (i >= count) {
            break;
        }
        float2 centerPx = gSpotRects[i].xy;
        float2 halfSizePx = max(gSpotRects[i].zw, float2(1.0f, 1.0f));
        float cornerRadius = gSpotStyles[i].x;
        float spotRingMult = gSpotStyles[i].y;
        float isSecondary = gSpotStyles[i].z;

        float d = SdRoundedBox(pixelPos - centerPx, halfSizePx, cornerRadius);
        dUnion = min(dUnion, d);

        // 個別スポットのリング評価（Primaryは脈動強調、Secondaryは控えめ静止枠）
        float ringCore = 1.0f - smoothstep(halfThick * 0.4f, halfThick + 1.0f, abs(d));
        float ringGlow = exp(-abs(d) / glowWidth) * lerp(0.45f, 0.20f, isSecondary);
        float4 baseRingCol = lerp(gPrimaryRingColor, gSecondaryRingColor, isSecondary);
        float pulse = lerp(primaryPulse, 1.0f, isSecondary);
        float ringFactor = saturate((ringCore + ringGlow) * baseRingCol.a * spotRingMult * pulse);

        // Primary のリングが Secondary に負けないよう、最も強いリング寄与を採用
        if (ringFactor > bestRingAlpha) {
            bestRingAlpha = ringFactor;
            bestRingColor = baseRingCol.rgb;
        }
    }

    // 1. 周囲暗転マスク（全スポットの和集合の内側は完全透過、外側はソフトに暗転）
    float featherHalf = max(gFeatherPx * 0.5f, 0.5f);
    float holeMask = smoothstep(-featherHalf, featherHalf, dUnion);
    float darkAlpha = saturate(gOverlayColor.a * holeMask);

    // 2. 暗幕と発光リング枠を合成
    float outAlpha = saturate(darkAlpha + bestRingAlpha * (1.0f - darkAlpha));
    float3 outRgb = float3(0.0f, 0.0f, 0.0f);
    if (outAlpha > 0.0001f) {
        outRgb = (gOverlayColor.rgb * darkAlpha * (1.0f - bestRingAlpha) + bestRingColor * bestRingAlpha) / outAlpha;
    }

    output.color = float4(outRgb, outAlpha * saturate(gIntensity));
    return output;
}
