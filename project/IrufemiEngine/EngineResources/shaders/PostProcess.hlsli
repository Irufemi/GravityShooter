#pragma once
#include "Bindless.hlsli"
#include "PostProcessBindlessParams.hlsli"

// --- ポストプロセス モード定義 (PostProcessDefinitions.h より CodeGen で自動生成) ---
#include "PostProcessModes.generated.hlsli"

// --- ヘルパー関数 ---
#include "Noise.hlsli"
#include "SpaceTransforms.hlsli"
#include "GravityWarp.hlsli"

// 輝度(Luminance)の取得
float32_t GetLuminance(float32_t3 color) {
    return dot(color, float32_t3(0.299f, 0.587f, 0.114f));
}

// RGB -> HSV
float32_t3 RGBToHSV(float32_t3 rgb) {
    float32_t maxVal = max(rgb.r, max(rgb.g, rgb.b));
    float32_t minVal = min(rgb.r, min(rgb.g, rgb.b));
    float32_t delta = maxVal - minVal;
    float32_t3 hsv = float32_t3(0, 0, maxVal);
    if (delta > 0) {
        if (maxVal == rgb.r) hsv.x = (rgb.g - rgb.b) / delta;
        else if (maxVal == rgb.g) hsv.x = 2 + (rgb.b - rgb.r) / delta;
        else hsv.x = 4 + (rgb.r - rgb.g) / delta;
        hsv.x /= 6.0;
        if (hsv.x < 0) hsv.x += 1.0;
        hsv.y = delta / maxVal;
    }
    return hsv;
}

// HSV -> RGB
float32_t3 HSVToRGB(float32_t3 hsv) {
    float32_t h = hsv.x * 6.0;
    float32_t s = hsv.y;
    float32_t v = hsv.z;
    float32_t C = v * s;
    float32_t X = C * (1.0 - abs(fmod(h, 2.0) - 1.0));
    float32_t m = v - C;
    float32_t3 rgb = float32_t3(0, 0, 0);
    if (h < 1.0) rgb = float32_t3(C, X, 0);
    else if (h < 2.0) rgb = float32_t3(X, C, 0);
    else if (h < 3.0) rgb = float32_t3(0, C, X);
    else if (h < 4.0) rgb = float32_t3(0, X, C);
    else if (h < 5.0) rgb = float32_t3(X, 0, C);
    else rgb = float32_t3(C, 0, X);
    return rgb + m;
}

float32_t WrapValue(float32_t value, float32_t minRange, float32_t maxRange) {
    float32_t range = maxRange - minRange;
    float32_t modValue = fmod(value - minRange, range);
    if (modValue < 0) modValue += range;
    return minRange + modValue;
}

float32_t rand2dTo1d(float2 value) {
    float2 dot_res = dot(value, float2(12.9898, 78.233));
    return frac(sin(dot_res.x) * 43758.5453);
}

// ACES ToneMapping
float32_t3 ACESFilm(float32_t3 x) {
    float32_t a = 2.51f;
    float32_t b = 0.03f;
    float32_t c = 2.43f;
    float32_t d = 0.59f;
    float32_t e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

// 2次元ガウス関数
float32_t gauss(float32_t x, float32_t y, float32_t sigma) {
    static const float32_t PI = 3.1415926535f;
    float32_t exponent = -(x * x + y * y) * rcp(2.0f * sigma * sigma);
    float32_t denominator = 2.0f * PI * sigma * sigma;
    return exp(exponent) * rcp(denominator);
}

// --- エフェクト関数群 ---

// 1. Grayscale
float32_t3 ApplyGrayscale(float32_t3 color) {
    float32_t value = dot(color, float32_t3(0.2125f, 0.7154f, 0.0721f));
    return float32_t3(value, value, value);
}

// 2. Sepia
float32_t3 ApplySepia(float32_t3 color) {
    float32_t value = dot(color, float32_t3(0.2125f, 0.7154f, 0.0721f));
    return value * float32_t3(1.0f, 74.0f / 107.0f, 43.0f / 107.0f);
}

// 3. Vignette
float32_t3 ApplyVignette(float32_t3 color, float32_t2 uv, float32_t radius, float32_t softness, float32_t3 vignetteColor) {
    float dist = distance(uv, float2(0.5f, 0.5f));
    float vignette = smoothstep(radius, radius - softness, dist);
    return lerp(vignetteColor, color, vignette);
}

// 4. Noise
float32_t3 ApplyNoise(float32_t3 color, float32_t2 uv, float32_t intensity, float32_t time) {
    float32_t random = rand2dTo1d(uv * (time + 1.0f));
    float32_t noise = lerp(1.0f, random, intensity);
    return color * noise;
}

// 5. HSV
float32_t3 ApplyHSV(float32_t3 color, float32_t hue, float32_t saturation, float32_t value) {
    float32_t3 hsv = RGBToHSV(color);
    hsv.x = WrapValue(hsv.x + hue, 0.0, 1.0);
    hsv.y = saturate(hsv.y + saturation);
    hsv.z = saturate(hsv.z + value);
    return HSVToRGB(hsv);
}

// 6. ToneMapping
float32_t3 ApplyToneMapping(float32_t3 color, float32_t exposure) {
    return ACESFilm(color * exposure);
}

// 7. Fade
float32_t3 ApplyFade(float32_t3 color, float32_t3 fadeColor, float32_t intensity) {
    return lerp(color, fadeColor, intensity);
}

// 8. Slide
float32_t3 ApplySlide(float32_t3 color, float32_t2 uv, float32_t3 slideColor, float32_t threshold) {
    float32_t factor = smoothstep(threshold - 0.02f, threshold, uv.x);
    return lerp(slideColor, color, factor);
}

// 9. Dissolve (注: mask はサンプリング済みを渡す)
float32_t3 ApplyDissolve(float32_t3 color, float32_t mask, float32_t threshold, float32_t edgeRange, float32_t3 edgeColor) {
    if (mask <= threshold) return float32_t3(-1, -1, -1); // 棄却フラグとして負の値を返す
    float32_t edge = 1.0f - smoothstep(threshold, threshold + edgeRange, mask);
    return color + edge * edgeColor;
}

// 10. Glitch
/**
 * @brief グリッチエフェクトを適用する
 * @param color 現在のピクセルカラー
 * @param uv テクスチャ座標
 * @param time 時間
 * @param intensity グリッチの強度
 * @param tex サンプリングする元のテクスチャ
 * @param smp サンプラステート
 * @return グリッチ適用後のカラー
 */
float32_t3 ApplyGlitch(float32_t3 color, float32_t2 uv, GlitchParams params, Texture2D<float32_t4> tex, SamplerState smp, Texture2D<float32_t4> maskTex, int targetMaskId = 0) {
    // 画面端のマスク計算
    float2 centerOffset = uv - float2(0.5, 0.5);
    float dist = length(centerOffset);
    // edgeMaskStrengthが1.0の時、中心を広く保護し、端に向かって滑らかに上がるようにする
    float baseMask = smoothstep(0.25, 0.75, dist);
    // よりビネットのような「端だけ急激に強くなる」カーブにするために2乗する
    baseMask = baseMask * baseMask;
    
    float edgeFactor = lerp(1.0, baseMask, params.edgeMaskStrength);
    float effectiveIntensity = params.intensity * edgeFactor;

    // ブロックノイズ判定とUVの水平ズレ
    float2 block = floor(uv * float2(params.blockSizeX, params.blockSizeY));
    float noise = rand2dTo1d(block + params.time);
    
    // 確率で大きくズレるようにし、ベースのズレも加える
    float isGlitch = step(1.0 - params.probability, noise);
    float offsetX = ((noise - 0.5) * params.offsetMax * isGlitch + (noise - 0.5) * params.offsetBase) * effectiveIntensity;
    float2 displacedUv = saturate(uv + float2(offsetX, 0.0));

    // 個別エフェクトの場合、ズレ先が自分自身のオブジェクトでなければズレをキャンセルする
    if (targetMaskId != 0) {
        int maskId = round(maskTex.SampleLevel(smp, displacedUv, 0).r * 255.0f);
        if (maskId != targetMaskId) {
            displacedUv = uv;
        }
    }

    // RGBシフト（色ズレサンプリング）
    float shift = (params.rgbShiftBase + params.rgbShiftMax * isGlitch) * effectiveIntensity;
    
    float2 uvR = displacedUv + float2(shift, 0.0);
    float2 uvG = displacedUv;
    float2 uvB = displacedUv - float2(shift, 0.0);

    // RGBシフト先もオブジェクト外に出ないようチェックする
    if (targetMaskId != 0) {
        int maskIdR = round(maskTex.SampleLevel(smp, uvR, 0).r * 255.0f);
        if (maskIdR != targetMaskId) uvR = displacedUv;
        
        int maskIdB = round(maskTex.SampleLevel(smp, uvB, 0).r * 255.0f);
        if (maskIdB != targetMaskId) uvB = displacedUv;
    }

    float r = tex.SampleLevel(smp, uvR, 0).r;
    float g = tex.SampleLevel(smp, uvG, 0).g;
    float b = tex.SampleLevel(smp, uvB, 0).b;
    
    // カラーブレンド（isGlitch が発生している箇所のみ、指定色を乗せる）
    float3 glitchedColor = float3(r, g, b);
    float3 blendedColor = lerp(glitchedColor, glitchedColor * params.color.rgb, params.color.a * isGlitch * effectiveIntensity);
    
    // スキャンラインを加味して返す（乗算ブレンドっぽく適用）
    float scanline = sin(uv.y * params.scanlineFreq + params.time * 15.0) * params.scanlineIntensity * effectiveIntensity;
    return saturate(blendedColor * (1.0 + scanline));
}

// 11. Outline
float32_t3 ApplyDepthBasedOutline(float32_t3 color, float32_t2 uv, float32_t2 uvStepSize, float32_t4x4 projectionInverse, float32_t intensity, Texture2D<float32_t4> depthTex, SamplerState smp) {
    float32_t2 difference = 0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float32_t depth = depthTex.Sample(smp, uv + float32_t2(x, y) * uvStepSize).r;
            float32_t vz = ReconstructViewZ(depth, projectionInverse);
            
            float32_t wx = (x == 0) ? 0 : (x < 0 ? -1.0/6.0 : 1.0/6.0);
            float32_t wy = (y == 0) ? 0 : (y < 0 ? -1.0/6.0 : 1.0/6.0);
            difference.x += vz * wx;
            difference.y += vz * wy;
        }
    }
    float32_t depthWeight = length(difference) * 2.0f;
    float edgeThreshold = 0.5f / max(0.001f, intensity);
    float inkLine = smoothstep(edgeThreshold - 0.05f, edgeThreshold + 0.05f, depthWeight);

    float32_t3 inkColor = float32_t3(0.02f, 0.02f, 0.03f);
    return lerp(color, inkColor, inkLine);
}

// 3. G-Buffer Mask (enableMask = maskTex.b) のシルエット対象取得ヘルパー
//    透明な重力歪曲Plane (kPostProcessMode_GravityDistortion) の四角い外周へ黒インク線が乗らないよう除外
float SampleBandeDessineeSilhouetteMask(Texture2D<float32_t4> maskTex, SamplerState smp, float32_t2 sampleUV) {
    float32_t4 m = maskTex.Sample(smp, sampleUV);
    int effectMode = round(m.r * 255.0f);
    if (effectMode == kPostProcessMode_GravityDistortion) {
        return 0.0f;
    }
    return m.b;
}

// バンド・デシネ調 スタイライズド・アウトライン (Bande Dessinee Stylized Outline)
float32_t3 ApplyBandeDessineeOutline(
    float32_t3 color, float32_t2 uv, float32_t2 uvStepSize,
    float32_t4x4 projectionInverse, float32_t intensity,
    float32_t depthWeightScale, float32_t normalWeightScale,
    float32_t fadeStart, float32_t fadeEnd, float32_t3 inkColor,
    Texture2D<float32_t4> depthTex, Texture2D<float32_t4> normalTex,
    Texture2D<float32_t4> maskTex, SamplerState smp)
{
    float32_t2 depthDiff = 0;
    float32_t3 normalDiffX = 0;
    float32_t3 normalDiffY = 0;

    // 3x3 Prewitt カーネルによるサンプリング
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float32_t2 offsetUV = uv + float32_t2(x, y) * uvStepSize;
            float32_t depth = depthTex.Sample(smp, offsetUV).r;
            float32_t vz = ReconstructViewZ(depth, projectionInverse);
            float32_t3 normal = normalTex.Sample(smp, offsetUV).xyz;

            float32_t wx = (x == 0) ? 0.0f : (x < 0 ? -1.0f / 6.0f : 1.0f / 6.0f);
            float32_t wy = (y == 0) ? 0.0f : (y < 0 ? -1.0f / 6.0f : 1.0f / 6.0f);

            depthDiff.x += vz * wx;
            depthDiff.y += vz * wy;

            normalDiffX += normal * wx;
            normalDiffY += normal * wy;
        }
    }

    // 2. 距離減衰 (Distance Fade) および近距離深度正規化用の中心深度取得
    float centerDepth = depthTex.Sample(smp, uv).r;
    float centerViewZ = ReconstructViewZ(centerDepth, projectionInverse);
    float distanceFade = 1.0f - saturate((centerViewZ - fadeStart) / max(0.001f, fadeEnd - fadeStart));

    // 近距離（自機等）での過剰な太さを防ぐ距離適応スケール
    float depthScale = depthWeightScale / max(1.0f, centerViewZ * 0.12f);

    // 1. 深度主線 & 法線内部ペン画エッジの計算
    float32_t depthEdge = length(depthDiff) * depthScale;
    float32_t normalEdge = (length(normalDiffX) + length(normalDiffY)) * normalWeightScale;
    float32_t totalGeomEdge = depthEdge + normalEdge;

    // シャープな万年筆のような1pxエッジ閾値
    float edgeThreshold = 0.45f / max(0.1f, intensity);
    float inkLine = smoothstep(edgeThreshold - 0.02f, edgeThreshold + 0.03f, totalGeomEdge);

    // 3. G-Buffer Mask (enableMask = maskTex.b) による外郭シルエット主線の検出 (急峻な1pxエッジ)
    float centerMask = SampleBandeDessineeSilhouetteMask(maskTex, smp, uv);
    float upMask     = SampleBandeDessineeSilhouetteMask(maskTex, smp, uv + float32_t2(0, -uvStepSize.y));
    float downMask   = SampleBandeDessineeSilhouetteMask(maskTex, smp, uv + float32_t2(0,  uvStepSize.y));
    float leftMask   = SampleBandeDessineeSilhouetteMask(maskTex, smp, uv + float32_t2(-uvStepSize.x, 0));
    float rightMask  = SampleBandeDessineeSilhouetteMask(maskTex, smp, uv + float32_t2( uvStepSize.x, 0));

    float maskDiff = abs(upMask - centerMask) + abs(downMask - centerMask) +
                     abs(leftMask - centerMask) + abs(rightMask - centerMask);
    float maskSilhouette = smoothstep(0.35f, 0.55f, maskDiff);

    // 4. 多層インク線の乗算（Multiply）合成（ガレキ等の外郭シルエット主線を0.90でクッキリ際立たせる）
    float totalInk = saturate(inkLine * distanceFade * 0.75f + maskSilhouette * 0.90f);
    float32_t3 inkBlended = color * lerp(float32_t3(1.0f, 1.0f, 1.0f), inkColor, totalInk);
    return lerp(color, inkBlended, totalInk);
}

// 12. RadialBlur
float32_t3 ApplyRadialBlur(float32_t3 color, float32_t2 uv, float32_t2 center, float32_t blurWidth, int32_t samples, Texture2D<float32_t4> tex, SamplerState smp) {
    float32_t2 dir = uv - center;
    float32_t dist = length(dir);
    
    // 中心点からの距離に応じてサンプリング数を最適化 (距離0なら1回、距離0.5以上なら最大回数)
    int32_t actualSamples = max(1, int32_t(float32_t(samples) * saturate(dist * 2.0f)));
    
    float32_t3 sum = 0;
    for (int32_t j = 0; j < actualSamples; ++j) {
        sum += tex.SampleLevel(smp, uv + dir * blurWidth * float32_t(j), 0).rgb;
    }
    return sum / float32_t(actualSamples);
}

// 13. Separable Gaussian Blur (1D)
float32_t3 ApplyGaussian1D(Texture2D<float32_t4> tex, SamplerState smp, float32_t2 uv, float32_t2 direction, float32_t sigma, int32_t halfSize) {
    uint32_t width, height;
    tex.GetDimensions(width, height);
    float32_t2 texelSize = rcp(float32_t2(width, height));
    
    float32_t3 sum = 0.0f;
    float32_t weightTotal = 0.0f;
    
    for (int32_t i = -halfSize; i <= halfSize; ++i) {
        float32_t w = gauss(float32_t(i), 0.0f, sigma); // gauss関数のシグネチャ(2D)に合わせるためy=0.0fを渡すか、1D用関数を使う。※この下に1D版も定義します
        float32_t2 offset = direction * float32_t(i) * texelSize;
        sum += tex.SampleLevel(smp, uv + offset, 0).rgb * w;
        weightTotal += w;
    }
    
    if (weightTotal > 0.0f) {
        return sum * rcp(weightTotal);
    }
    return tex.SampleLevel(smp, uv, 0).rgb;
}

// 1次元ガウス関数（オーバーロード）
float32_t gauss1D(float32_t x, float32_t sigma) {
    if (sigma <= 0.0f) return 1.0f;
    static const float32_t PI = 3.1415926535f;
    float32_t exponent = -(x * x) * rcp(2.0f * sigma * sigma);
    float32_t denominator = sqrt(2.0f * PI) * sigma;
    return exp(exponent) * rcp(denominator);
}

// 13. Separable Gaussian Blur (1D) 改良版
float32_t3 ApplyGaussian1D_Optimized(Texture2D<float32_t4> tex, SamplerState smp, float32_t2 uv, float32_t2 direction, float32_t sigma, int32_t halfSize) {
    uint32_t width, height;
    tex.GetDimensions(width, height);
    float32_t2 texelSize = rcp(float32_t2(width, height));
    
    float32_t3 sum = 0.0f;
    float32_t weightTotal = 0.0f;
    
    for (int32_t i = -halfSize; i <= halfSize; ++i) {
        float32_t w = gauss1D(float32_t(i), sigma);
        float32_t2 offset = direction * float32_t(i) * texelSize;
        sum += tex.SampleLevel(smp, uv + offset, 0).rgb * w;
        weightTotal += w;
    }
    
    if (weightTotal > 0.0f) {
        return sum * rcp(weightTotal);
    }
    return tex.SampleLevel(smp, uv, 0).rgb;
}

// 14. Separable Box Blur (1D)
float32_t3 ApplyBoxBlur1D(Texture2D<float32_t4> tex, SamplerState smp, float32_t2 uv, float32_t2 direction, int32_t halfSize) {
    uint32_t width, height;
    tex.GetDimensions(width, height);
    float32_t2 texelSize = rcp(float32_t2(width, height));
    
    float32_t3 sum = 0.0f;
    for (int32_t i = -halfSize; i <= halfSize; ++i) {
        float32_t2 offset = direction * float32_t(i) * texelSize;
        sum += tex.SampleLevel(smp, uv + offset, 0).rgb;
    }
    
    int32_t sampleCount = (halfSize * 2) + 1;
    return sum / float32_t(sampleCount);
}

// 15. LuminanceBasedOutline
float32_t3 ApplyLuminanceBasedOutline(float32_t3 color, float32_t2 uv, float32_t2 uvStepSize, float32_t threshold, float32_t4 outlineColor, Texture2D<float32_t4> tex, SamplerState smp) {
    const float Gx[3][3] = { {-1, 0, 1}, {-2, 0, 2}, {-1, 0, 1} };
    const float Gy[3][3] = { {-1, -2, -1}, {0, 0, 0}, {1, 2, 1} };
    
    float valueX = 0.0f;
    float valueY = 0.0f;
    
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            float2 offset = float2(x, y) * uvStepSize;
            float3 sampleColor = tex.SampleLevel(smp, uv + offset, 0).rgb;
            float luminance = dot(sampleColor, float3(0.299f, 0.587f, 0.114f));
            
            valueX += luminance * Gx[y + 1][x + 1];
            valueY += luminance * Gy[y + 1][x + 1];
        }
    }
    
    float edgeWeight = sqrt(valueX * valueX + valueY * valueY);
    float factor = smoothstep(threshold - 0.05f, threshold + 0.05f, edgeWeight);
    return lerp(color, outlineColor.rgb, factor * outlineColor.a);
}

// 16. Pixelation
float32_t3 ApplyPixelation(float32_t2 uv, float32_t pixelSize, float32_t2 resolution, Texture2D<float32_t4> tex, SamplerState smp) {
    float2 blocks = resolution / max(1.0f, pixelSize);
    float2 pixelatedUV = floor(uv * blocks) / blocks;
    return tex.SampleLevel(smp, pixelatedUV, 0).rgb;
}

// 17. Pointillism
float32_t3 ApplyPointillism(float32_t2 uv, float32_t strokeSize, float32_t colorSteps, Texture2D<float32_t4> tex, SamplerState smp) {
    // 筆のサイズに合わせてグリッドを作る（strokeSize が大きいほど分割が粗くなる）
    // 参考: 1000.0f を基準にして、strokeSize (1.0 ~ 50.0) で割る
    float gridSize = max(20.0f, 2000.0f / max(1.0f, strokeSize));
    
    // ボロノイ分割を計算（戻り値の seedPos はグリッド空間の座標）
    VoronoiResult vRes = Voronoi(uv * gridSize);
    
    // テクスチャサンプリング用の UV に変換（0.0 ~ 1.0 空間に戻す）
    float2 sampleUV = vRes.seedPos / gridSize;
    
    // 各ドット（セル）の代表色をサンプリング
    float3 sampleColor = tex.SampleLevel(smp, saturate(sampleUV), 0).rgb;
    
    // 境界にほんの少しだけ陰影（立体感）をつける
    // セル中心からエッジに向かって少し暗くする
    float edgeDarken = smoothstep(0.85f, 0.0f, vRes.minDist);
    sampleColor *= (0.85f + 0.15f * edgeDarken);
    
    // 1. Linear -> sRGB変換（ガンマ補正）
    float3 srgbColor = pow(abs(sampleColor), 1.0f / 2.2f);
    
    // 2. RGB -> HSV変換
    float3 hsv = RGBToHSV(srgbColor);
    
    // 3. V（明度）だけを正しいロジック（round）でポスタライズ
    float steps = max(1.0f, colorSteps - 1.0f);
    hsv.z = round(hsv.z * steps) / steps;
    
    // 印象派らしく、彩度（S）を少しだけ強調する
    hsv.y = saturate(hsv.y * 1.2f);
    
    // 4. HSV -> RGBに戻し、再び Linear空間に戻す
    float3 finalSrgb = HSVToRGB(hsv);
    return pow(abs(finalSrgb), 2.2f);
}

// 18. Posterization (Toon/Cel-Shader)
float32_t3 ApplyPosterization(float32_t3 color, float32_t colorSteps) {
    // 【重要】なぜ単純なRGBの丸め（floor(color * steps) / steps）を使わないのか？
    // 1. リニア(Linear)空間のまま計算すると、人間の目の暗部の感覚と合わず全体的に暗く沈んでしまうため。
    // 2. RGBそれぞれの値を個別に丸めると、カラーバランスが崩れて「色が濁る」「意図しない色に化ける」バグが発生するため。
    // 
    // 【解決策】一度sRGB（ガンマ補正）空間に変換して人間の目に合わせ、
    // 色相(H)と彩度(S)はそのままに、明度(V)のみを四捨五入(round)で階調化することで高品質なアニメ塗りを実現する。

    // 1. Linear -> sRGB変換（暗部の解像度を人間の目に合わせる）
    float3 srgbColor = pow(abs(color), 1.0f / 2.2f);
    
    // 2. RGB -> HSV変換（色味を保持するため）
    float3 hsv = RGBToHSV(srgbColor);
    
    // 3. V（明度）だけを正しいロジック（round）でポスタライズ
    // ※ floorではなくroundを使うことで、意図しない暗転を防ぐ
    float steps = max(1.0f, colorSteps - 1.0f);
    hsv.z = round(hsv.z * steps) / steps;
    
    // アニメ塗りの鮮やかさを出すため、彩度（S）を少しだけ強調する
    hsv.y = saturate(hsv.y * 1.1f);
    
    // 4. HSV -> RGBに戻し、再び Linear空間に戻す
    float3 finalSrgb = HSVToRGB(hsv);
    return pow(abs(finalSrgb), 2.2f);
}

// 19. Night Vision (暗視ゴーグル風)
float32_t3 ApplyNightVision(float32_t3 color, float32_t2 uv, float32_t time, float32_t intensity) {
    float luminance = GetLuminance(color);
    float32_t3 nvColor = luminance * float32_t3(0.1f, 0.95f, 0.2f); // 暗視特有の緑色
    
    // 露出の強調
    nvColor = saturate(nvColor * 2.0f);
    
    // ノイズの付加
    float noise = rand2dTo1d(uv * (time + 1.0f));
    nvColor += (noise - 0.5f) * intensity;
    
    // スキャンライン
    float scanline = sin(uv.y * 800.0f - time * 10.0f) * 0.05f * intensity;
    return saturate(nvColor - scanline);
}

// 汎用UV変換: 万華鏡・放射状対称UVの取得
float32_t2 GetRadialSymmetryUV(float32_t2 uv, float32_t2 center, float32_t segments) {
    float32_t2 delta = uv - center;
    float radius = length(delta);
    float angle = atan2(delta.y, delta.x);
    
    // 角度をセグメントで分割し、モジュロで折り返す
    float pi = 3.1415926535f;
    float segmentAngle = pi * 2.0f / segments;
    
    // angle を 0 ~ 2PI に正規化
    angle = (angle < 0.0f) ? (angle + pi * 2.0f) : angle;
    
    // セグメント内で折り返し (ping-pong)
    float localAngle = fmod(angle, segmentAngle);
    if (fmod(floor(angle / segmentAngle), 2.0f) == 1.0f) {
        localAngle = segmentAngle - localAngle;
    }
    
    return center + float32_t2(cos(localAngle), sin(localAngle)) * radius;
}

// 22. Kaleidoscope (万華鏡 / 複眼)
float32_t3 ApplyKaleidoscope(float32_t2 uv, float32_t segments, Texture2D<float32_t4> tex, SamplerState smp) {
    float32_t2 center = float32_t2(0.5f, 0.5f);
    float32_t2 symUV = GetRadialSymmetryUV(uv, center, max(1.0f, segments));
    return tex.Sample(smp, symUV).rgb;
}

// 汎用サンプリング: RGBズレ（色収差）
float32_t3 SampleWithRGBShift(Texture2D<float32_t4> tex, SamplerState smp, float32_t2 uv, float32_t2 offset) {
    float32_t2 uvR = clamp(uv + offset, 0.0005f, 0.9995f);
    float32_t2 uvG = clamp(uv, 0.0005f, 0.9995f);
    float32_t2 uvB = clamp(uv - offset, 0.0005f, 0.9995f);
    float32_t r = tex.Sample(smp, uvR).r;
    float32_t g = tex.Sample(smp, uvG).g;
    float32_t b = tex.Sample(smp, uvB).b;
    return float32_t3(r, g, b);
}

// 汎用UV歪み: 高品質なSimplexノイズ(sFBm)を利用したオフセット取得
float32_t2 GetNoiseOffsetUV(float32_t2 uv, float32_t time) {
    // Noise.hlsli の Simplex Noise (sFBm) を使用。最初から -1.0 ~ 1.0 の範囲。
    // グリッド状のアーティファクト（縦線・横線）が全く出ないため回転ハックが不要。
    float n1 = sFBm(uv * 10.0f + float32_t2(time, time * 0.5f));
    float n2 = sFBm(uv * 10.0f - float32_t2(time * 0.8f, time));
    return float32_t2(n1, n2);
}

// 23. Chromatic Aberration (色収差)
float32_t3 ApplyChromaticAberration(float32_t2 uv, float32_t intensity, Texture2D<float32_t4> tex, SamplerState smp) {
    // 画面端に行くほどズレが大きくなるように調整
    float32_t2 center = float32_t2(0.5f, 0.5f);
    float32_t2 dir = uv - center;
    float32_t2 offset = dir * intensity;
    return SampleWithRGBShift(tex, smp, uv, offset);
}

// 24. Displacement Map (歪み・陽炎)
float32_t3 ApplyDisplacementMap(float32_t2 uv, float32_t time, float32_t intensity, float32_t rgbShiftRatio, Texture2D<float32_t4> tex, SamplerState smp) {
    float32_t2 offset = GetNoiseOffsetUV(uv, time) * intensity;
    // 歪ませつつ、指定された比率で色収差（RGBズレ）をブレンド
    return SampleWithRGBShift(tex, smp, uv + offset, offset * rgbShiftRatio);
}

// 25. Directional Blur (方向ブラー)
float32_t3 ApplyDirectionalBlur(float32_t2 uv, float32_t2 direction, float32_t strength, int samples, Texture2D<float32_t4> tex, SamplerState smp) {
    if (samples <= 1) return tex.Sample(smp, uv).rgb;
    
    float len = length(direction);
    if (len < 0.0001f) return tex.Sample(smp, uv).rgb;
    
    float32_t3 result = float32_t3(0.0f, 0.0f, 0.0f);
    float32_t2 dir = (direction / len) * strength;
    float totalWeight = 0.0f;
    
    for (int i = 0; i < samples; i++) {
        float weight = 1.0f; // ここをガウス分布などにするとより自然になるが単純平均でも十分
        float32_t2 offset = dir * (float(i) / max(1.0f, float(samples - 1)) - 0.5f);
        result += tex.Sample(smp, uv + offset).rgb * weight;
        totalWeight += weight;
    }
    
    return result / totalWeight;
}

// 26. Halftone (網点 / コミック調)
float32_t3 ApplyHalftone(float32_t3 color, float32_t2 uv, float32_t2 screenRes, float32_t scale, float32_t angle, float32_t blend) {
    float luminance = GetLuminance(color);
    
    // アスペクト比を補正
    float32_t2 aspectUV = uv;
    aspectUV.x *= screenRes.x / screenRes.y;
    
    // 指定した角度で回転
    float s = sin(angle);
    float c = cos(angle);
    float32_t2 p = float32_t2(c * aspectUV.x - s * aspectUV.y, s * aspectUV.x + c * aspectUV.y);
    p *= scale;
    
    // 各マスのローカル座標 (-0.5 ~ 0.5)
    float2 localPos = frac(p) - 0.5f;
    
    // 中心からの距離 (0.0 ~ 約0.707)
    float dist = length(localPos);
    
    // 輝度に応じてドットの半径を決定 (暗いほど大きな黒ドット)
    float maxRadius = 0.707f; // マスを完全に埋めるサイズ
    float radius = (1.0f - luminance) * maxRadius;
    
    // ドットの内側(黒)と外側(白)を分ける (アンチエイリアス用に少しぼかす)
    // dist が radius より大きければ 1.0(紙/色)、小さければ 0.0(黒インク)
    float dot = smoothstep(radius - 0.05f, radius + 0.05f, dist);
    
    // カラーコミック調にするため、元の色から「明るさ(影)」を取り除いた鮮やかなベースカラー(紙の色)を作る
    // ※これをしないと、元々暗い影の部分に黒ドットが乗って完全に真っ黒(何も見えない状態)になります。
    float32_t3 paperColor = color / max(luminance, 0.01f); 
    paperColor = min(paperColor, 1.0f); // 白飛び防止
    
    // 網点適用: 暗い部分は黒インク、明るい部分は鮮やかなインク色(紙の色)
    float32_t3 result = lerp(float32_t3(0.0f, 0.0f, 0.0f), paperColor, dot);
    
    return lerp(color, result, blend);
}

// 27. Depth of Field (被写界深度)
float32_t3 ApplyDepthOfField(float32_t3 color, float32_t2 uv, Texture2D<float32_t4> depthTex, SamplerState smpPoint, SamplerState smpLinear, float32_t4x4 projInv, float focusDist, float focusRange, float blurSize, int32_t samples, float32_t2 screenRes, Texture2D<float32_t4> tex) {
    // 1. 深度取得 & NDC -> View Z に変換
    float ndcDepth = depthTex.SampleLevel(smpPoint, uv, 0).r;
    float viewZ = ReconstructViewZ(ndcDepth, projInv);
    
    // 2. ボケみ (CoC: Circle of Confusion) の計算 (0.0 ~ 1.0)
    float coc = abs(viewZ - focusDist) / max(focusRange, 0.001f);
    coc = saturate(coc); // 0.0 (ピント合う) ~ 1.0 (最大ボケ)
    
    if (coc < 0.05f) return color; // ボケがない場合はスキップして高速化
    
    // 3. Bokeh(円形)ブラーのサンプリング
    float radius = coc * blurSize;
    float32_t3 resultColor = color;
    float totalWeight = 1.0f;
    
    int loopCount = clamp(samples, 1, 128); // GPU負荷爆発防止
    const float kGoldenAngle = 2.39996323f; // 137.5度 (Vogel's model)
    float32_t2 uvStep = 1.0f / screenRes;
    
    for (int i = 1; i <= loopCount; i++) {
        // らせん状にサンプリングポイントを配置
        float r = radius * sqrt(float(i) / float(loopCount));
        float theta = float(i) * kGoldenAngle;
        
        float2 offset = float2(cos(theta), sin(theta)) * r * uvStep;
        float2 sampleUV = uv + offset;
        
        // 周辺のピクセルをサンプリング
        float3 sampleColor = tex.SampleLevel(smpLinear, sampleUV, 0).rgb;
        resultColor += sampleColor;
        totalWeight += 1.0f;
    }
    
    return resultColor / totalWeight;
}

// 29. Gravity Distortion (重力空間歪曲 ＋ 色収差)
// 既存グローバル経路・従来互換（GravityWarp.hlsli の EvaluateScreenGravityRipple へ委譲し表現を完全維持）
float32_t3 ApplyGravityDistortion(float32_t2 uv, float32_t2 center, float32_t radius, float32_t intensity, float32_t waveWidth, float32_t chromaticRatio, float32_t time, Texture2D<float32_t4> tex, SamplerState smp) {
    GravityRippleResult ripple = EvaluateScreenGravityRipple(uv, center, radius, intensity, waveWidth, chromaticRatio);
    if (!ripple.isActive) {
        return tex.Sample(smp, uv).rgb;
    }

    float32_t3 shiftedColor = SampleWithRGBShift(tex, smp, uv + ripple.uvOffset, ripple.chromaticOffset);
    return shiftedColor + ripple.prismGlow;
}

// 29-b. Local 3D Mask Gravity Distortion (3D局所ビルボードPlane用・重力異常ディストーション)
// 既存の全画面 ApplyGravityDistortion とは完全分離し、GravityWarp.hlsli の EvaluateLocalGravityRipple を使用
float32_t3 ApplyLocalGravityDistortion(float32_t2 uv, float32_t2 center, float32_t maxRadiusUV, float32_t intensity, float32_t progress, float32_t seed, float32_t chromaticRatio, Texture2D<float32_t4> tex, SamplerState smp) {
    uint32_t texWidth, texHeight;
    tex.GetDimensions(texWidth, texHeight);
    float32_t aspect = float32_t(texWidth) / max(float32_t(texHeight), 1.0f);

    GravityRippleResult ripple = EvaluateLocalGravityRipple(uv, center, aspect, maxRadiusUV, intensity, progress, seed, chromaticRatio);
    if (!ripple.isActive) {
        return tex.Sample(smp, uv).rgb;
    }

    float32_t3 shiftedColor = SampleWithRGBShift(tex, smp, uv + ripple.uvOffset, ripple.chromaticOffset);
    return shiftedColor + ripple.prismGlow;
}

// 30. Black Hole & Supernova (カイラルボイド特異点＋スマートプラズマ重力流体＋スペクトルフリンジ衝撃波)
float32_t3 ApplyBlackHoleSupernova(float32_t2 uv, float32_t2 center, float32_t bhRadius, float32_t pullIntensity,
                                   float32_t snRadius, float32_t snIntensity, float32_t snChromaticRatio,
                                   float32_t snFlash, Texture2D<float32_t4> tex, SamplerState smp) {
    uint32_t texWidth, texHeight;
    tex.GetDimensions(texWidth, texHeight);
    float aspect = float(texWidth) / max(float(texHeight), 1.0f);
    float32_t2 aspectCorrection = float32_t2(aspect, 1.0f);

    // アスペクト比補正により完全な真円距離を算出
    float32_t2 delta = (uv - center) * aspectCorrection;
    float32_t dist = length(delta);
    if (dist <= 0.0001f) {
        return tex.Sample(smp, uv).rgb;
    }
    float32_t2 dir = delta / dist;
    float32_t2 tangent = float32_t2(-dir.y, dir.x);
    float angle = atan2(dir.y, dir.x);

    float32_t2 finalUV = uv;
    float32_t2 chromaticOffset = float32_t2(0, 0);
    float32_t3 photonGlow = float32_t3(0, 0, 0);
    float32_t blackHoleAlpha = 0.0f;
    float32_t gravityAbsorption = 0.0f;

    // --- 1. カイラル・ボイド特異点（絶対吸光コア ＆ ルミナスシアン・フォトンリング ＆ 重力降着スワール） ---
    if (bhRadius > 0.001f) {
        // 事象の地平面: 中心核の完全吸光（DEATH STRANDING調の絶対ボイド）
        blackHoleAlpha = 1.0f - smoothstep(bhRadius * 0.45f, bhRadius * 0.98f, dist);

        // 求心スワールレンズ: 背景空間と光が中心へ螺旋状に吸い込まれる歪み
        if (dist >= bhRadius * 0.5f) {
            float pull = (bhRadius / dist) * pullIntensity;
            float32_t2 uvOffset = (dir * pull * 0.7f + tangent * pull * 0.3f) / aspectCorrection;
            finalUV -= uvOffset;
        }

        // フォトン球 (Photon Sphere): 事象の地平面の縁に走るシャープな白熱ルミナスシアン光子リング
        float dCore = abs(dist - bhRadius);
        float coreRing = exp(-pow(dCore / (bhRadius * 0.20f), 2.0f));
        photonGlow += float32_t3(coreRing * 0.4f, coreRing * 1.5f, coreRing * 3.0f) * 1.6f;
    }


    // --- 2. 幻想的重力昇華・スーパーノヴァ（大質量重力波面 ＆ 重力スワール時空屈折 ＆ ダークシェード） ---
    if (snIntensity > 0.0001f && snRadius > 0.001f) {
        // [A] 分厚く力強い多層重力界面シェル ＆ 濃密なプリズム分光
        // ① メイン重力界面 (Primary Shock Front) - 時空を強烈に圧縮・外側へ押し出す質量ある分厚い波面
        float waveWidth = 0.095f; // 薄膜から質量感ある分厚い重力界面へ
        float dShock = abs(dist - snRadius);
        if (dShock < waveWidth) {
            float normD = dShock / waveWidth;
            float shockWave = (1.0f - normD * normD);
            shockWave = shockWave * shockWave;

            // 時空そのものを外側に力強く圧縮・押し出す大質量重力波歪み
            finalUV += (dir * (shockWave * snIntensity * 1.25f)) / aspectCorrection;

            // 濃密なスペクトル色収差（RGBプリズム分光）
            chromaticOffset = (dir * (shockWave * snChromaticRatio * 1.35f)) / aspectCorrection;

            // 深みのある七色プリズム逆さ虹（Prismatic Rainbow Halo）
            float rainbowPhase = (dist - snRadius) / waveWidth;
            float32_t3 rainbow = 0.5f + 0.5f * cos(TAU * (float32_t3(0.0f, 0.33f, 0.67f) + rainbowPhase * 1.2f));
            photonGlow += rainbow * (shockWave * snIntensity * 1.8f);
        }

        // ② 二重副重力波紋 (Precursor & Trailing Ripples) - 先行・後続する繊細な波頭
        float dPre = abs(dist - snRadius * 1.08f);
        if (dPre < 0.024f) {
            float preWave = 1.0f - (dPre / 0.024f);
            photonGlow += float32_t3(preWave * 0.2f, preWave * 1.1f, preWave * 2.2f) * (snIntensity * 0.45f);
        }
        float dTrail = abs(dist - snRadius * 0.78f);
        if (dTrail < 0.032f) {
            float trailWave = 1.0f - (dTrail / 0.032f);
            photonGlow += float32_t3(trailWave * 1.0f, trailWave * 0.4f, trailWave * 2.2f) * (snIntensity * 0.40f);
        }

        // [B] 衝撃波内部の「重厚な多層重力グラデーション（Deep Gravitational Multilayer）」
        if (dist < snRadius && dist > bhRadius) {
            float normR = dist / snRadius; // 0(中心特異点) 〜 1(衝撃波面)
            float innerEnvelope = sin(normR * 3.14159265f); // 中空の流体殻構造

            // ① 背景空間を巻き込む滑らかな重力スワール屈折
            float swirlPower = pow(1.0f - normR, 1.4f) * snIntensity * 0.065f;
            float32_t2 gravityDistort = (dir * 0.3f + tangent * 0.7f) * (swirlPower * innerEnvelope);
            finalUV += gravityDistort / aspectCorrection;

            // ② 滑らかな重力螺旋流動（有機的な濃淡）
            float swirlAngle = angle + (1.0f - normR) * 2.0f;
            float radialFlow = normR * 3.2f - snRadius * 1.4f;
            float streamNoise = sFBm(float2(swirlAngle * 2.0f, radialFlow)); // -1.0 ~ 1.0
            float streamVal = streamNoise * 0.5f + 0.5f;

            // ③ 濃密な漆黒インディゴ重力シェード（白と黒の二値化を排し、深い藍色へと沈み込む重厚感）
            float darkDepth = pow(1.0f - streamVal, 2.0f) * innerEnvelope * snIntensity;
            gravityAbsorption = darkDepth * 0.85f;

            // ④ 息を呑むほど重厚な多層グラデーション（漆黒インディゴ ➔ マゼンタ ➔ アメジスト ➔ ルミナスシアン）
            // 色が白飛びせず、リッチな彩度と深みを極限まで保つカラーパレット
            float32_t3 colDeepIndigo = float32_t3(0.08f, 0.05f, 0.45f); // 宇宙の底のディープインディゴ
            float32_t3 colMagenta    = float32_t3(1.40f, 0.10f, 0.90f); // 濃密なコズミックマゼンタ
            float32_t3 colViolet     = float32_t3(0.70f, 0.15f, 1.80f); // 高貴なアメジストバイオレット
            float32_t3 colCyan       = float32_t3(0.20f, 1.60f, 2.80f); // 澄んだスマートシアン

            // 多層エネルギー準位のなめらかなブレンド
            float32_t3 flowColor;
            if (normR < 0.33f) {
                flowColor = lerp(colDeepIndigo, colMagenta, normR / 0.33f);
            } else if (normR < 0.66f) {
                flowColor = lerp(colMagenta, colViolet, (normR - 0.33f) / 0.33f);
            } else {
                flowColor = lerp(colViolet, colCyan, (normR - 0.66f) / 0.34f);
            }

            // ★すでに出ている紫の流体そのものに白を混ぜ、その割合を拡大していく
            // 爆発の拡大（中盤〜後半）に伴い、紫の渦そのものが白熱ホワイトへと変貌！
            float whiteRatio = smoothstep(1.0f, 3.2f, snRadius); // 0.0(紫) -> 1.0(純白)
            
            // 紫の流体色に白を直接ブレンド（余計な光条は出さず、紫の形そのものが白熱化）
            flowColor = lerp(flowColor, float32_t3(2.5f, 2.5f, 3.0f), whiteRatio);

            // 白の拡大に伴い、重力影も自然に白光へ溶け込む
            gravityAbsorption *= (1.0f - whiteRatio);

            // 流体のハイライト層（白の割合が増えるにつれて発光面積と密度が拡大）
            float streamGlow = pow(streamVal, lerp(1.8f, 0.8f, whiteRatio)) * innerEnvelope * snIntensity * lerp(1.4f, 2.2f, whiteRatio);
            photonGlow += flowColor * streamGlow;

            // ⑤ 澄んだ水面のような静かな重力波紋歪み
            float ripple = sin(dist * 34.0f - snRadius * 14.0f) * innerEnvelope;
            float2 rippleDisplacement = dir * (ripple * snIntensity * 0.008f);
            finalUV += rippleDisplacement / aspectCorrection;
        }
    }

    // --- 3. サンプリングと合成 ---
    float32_t3 sampleColor;
    if (length(chromaticOffset) > 0.0001f) {
        sampleColor = SampleWithRGBShift(tex, smp, finalUV, chromaticOffset);
    } else {
        sampleColor = tex.Sample(smp, finalUV).rgb;
    }

    // カイラル・ボイド事象の地平面による中心核の完全黒化（特異点コアは漆黒を堅持！）
    sampleColor = lerp(sampleColor, float32_t3(0, 0, 0), blackHoleAlpha);

    // ★重力シェード（ダークエネルギー）による時空の暗転・コントラスト圧縮（重厚感の付与）
    sampleColor *= (1.0f - gravityAbsorption);

    // ★白飛びを厳格に封殺するフィルム調トーン圧縮（色彩の階調と神秘性を100%保持！）
    photonGlow = photonGlow / (1.0f + photonGlow * 0.32f);

    // 光子リング・オーロラ・プリズム虹の加算
    sampleColor += photonGlow;

    // ガンマ線バースト（瞬間全画面HDRホワイトバースト）の加算
    sampleColor += float32_t3(1.0f, 1.0f, 1.0f) * snFlash;

    return sampleColor;
}

// 線分 ab と点 p の最短距離（Point-to-Segment Distance）
float DistToSegment2D(float2 p, float2 a, float2 b) {
    float2 pa = p - a;
    float2 ba = b - a;
    float dot_ba = dot(ba, ba);
    if (dot_ba < 1e-7f) {
        return length(pa);
    }
    float h = clamp(dot(pa, ba) / dot_ba, 0.0f, 1.0f);
    return length(pa - ba * h);
}

// 疑似乱数ハッシュ関数 (シードから 0.0〜1.0 の乱数生成)
float LightningHash12(float2 p) {
    return frac(sin(dot(p, float2(12.9898f, 78.233f))) * 43758.5453f);
}

/**
 * @brief 中点変位法（Midpoint Displacement）によるリアルな稲妻ボルトの最短距離算出
 * @details スギヤマ_ソウタ氏の雷エフェクト設計に準拠：
 *          始点と終点の中点を垂直方向に変位させ、揺らぎ幅を半分（x0.55）にしながら再帰分割（8セグメント）。
 *          主幹節点から確率で枝分かれ（サブボルト）を派生させて放電の広がりを再現。
 */
float EvaluateMidpointLightningBolt(float2 p, float2 a, float2 b, float seed, out float outBranchDist) {
    float2 d = b - a;
    float len = length(d);
    if (len < 1e-5f) {
        outBranchDist = 1000.0f;
        return 1000.0f;
    }
    float2 n = float2(-d.y, d.x) / len; // 進行方向に対する垂直法線

    // 中点変位法の変位幅（ステップごとに x0.55 減衰）
    float w1 = len * 0.22f;
    float w2 = w1 * 0.55f;
    float w3 = w2 * 0.55f;

    // 各節点の垂直オフセット（-1.0〜+1.0）
    float disp1  = (LightningHash12(float2(seed, 1.13f)) - 0.5f) * 2.0f * w1;
    float disp2a = (LightningHash12(float2(seed, 2.37f)) - 0.5f) * 2.0f * w2;
    float disp2b = (LightningHash12(float2(seed, 3.81f)) - 0.5f) * 2.0f * w2;
    float disp3a = (LightningHash12(float2(seed, 4.19f)) - 0.5f) * 2.0f * w3;
    float disp3b = (LightningHash12(float2(seed, 5.62f)) - 0.5f) * 2.0f * w3;
    float disp3c = (LightningHash12(float2(seed, 6.94f)) - 0.5f) * 2.0f * w3;
    float disp3d = (LightningHash12(float2(seed, 7.45f)) - 0.5f) * 2.0f * w3;

    // 8分割（9節点）
    float2 p0 = a;
    float2 p8 = b;
    float2 p4 = (p0 + p8) * 0.5f + n * disp1;
    float2 p2 = (p0 + p4) * 0.5f + n * disp2a;
    float2 p6 = (p4 + p8) * 0.5f + n * disp2b;
    float2 p1 = (p0 + p2) * 0.5f + n * disp3a;
    float2 p3 = (p2 + p4) * 0.5f + n * disp3b;
    float2 p5 = (p4 + p6) * 0.5f + n * disp3c;
    float2 p7 = (p6 + p8) * 0.5f + n * disp3d;

    // 主幹セグメント群との最短距離
    float dMain = DistToSegment2D(p, p0, p1);
    dMain = min(dMain, DistToSegment2D(p, p1, p2));
    dMain = min(dMain, DistToSegment2D(p, p2, p3));
    dMain = min(dMain, DistToSegment2D(p, p3, p4));
    dMain = min(dMain, DistToSegment2D(p, p4, p5));
    dMain = min(dMain, DistToSegment2D(p, p5, p6));
    dMain = min(dMain, DistToSegment2D(p, p6, p7));
    dMain = min(dMain, DistToSegment2D(p, p7, p8));

    // 途中の節点からの枝分かれ（サブボルト）
    float dBranch = 1000.0f;
    float hasBranch = LightningHash12(float2(seed, 8.21f));
    if (hasBranch > 0.25f) {
        float side = (LightningHash12(float2(seed, 9.47f)) > 0.5f) ? 1.0f : -1.0f;
        float angleBranch = atan2(d.y, d.x) + side * 0.65f;
        float branchLen = len * 0.38f;
        float2 branchDir = float2(cos(angleBranch), sin(angleBranch));
        float2 b0 = p4;
        float2 b2 = b0 + branchDir * branchLen;
        float2 bn = float2(-branchDir.y, branchDir.x);
        float bDisp = (LightningHash12(float2(seed, 10.73f)) - 0.5f) * 2.0f * (w2 * 0.75f);
        float2 b1 = (b0 + b2) * 0.5f + bn * bDisp;

        dBranch = min(DistToSegment2D(p, b0, b1), DistToSegment2D(p, b1, b2));
    }

    outBranchDist = dBranch;
    return dMain;
}

// 32. Lightning Cataclysm (高電圧アーク放電ボルト ＆ ストロボ稲妻 ＆ 単一EMP衝撃波)
float32_t3 ApplyLightningCataclysm(float32_t2 uv, float32_t2 center, float32_t empWaveRadius,
                                  float32_t empWaveIntensity, float32_t arcIntensity,
                                  float32_t plasmaFlashIntensity, float32_t electricChromatic,
                                  float32_t time, float32_t3 flameColor, float32_t3 lightningColor,
                                  Texture2D<float32_t4> tex, SamplerState smp) {
    uint32_t texWidth, texHeight;
    tex.GetDimensions(texWidth, texHeight);
    float aspect = float(texWidth) / max(float(texHeight), 1.0f);
    float32_t2 aspectScale = float32_t2(aspect, 1.0f);

    // アスペクト比補正した等方2D座標系（正方形空間）
    float32_t2 pIso = (uv - 0.5f) * aspectScale;
    float32_t2 centerIso = (center - 0.5f) * aspectScale;

    float32_t2 delta = pIso - centerIso;
    float32_t dist = length(delta);
    float32_t2 dir = (dist > 0.0001f) ? (delta / dist) : float32_t2(0.0f, 0.0f);
    float angle = atan2(dir.y, dir.x);

    float32_t2 finalUV = uv;
    float32_t2 chromaticOffset = float32_t2(0.0f, 0.0f);
    float32_t3 lightningEmission = float32_t3(0.0f, 0.0f, 0.0f);

    // --- 1. 多層3Dボリューム爆炎 ＆ ノイズドーナツ爆炎リング (Volumetric Blast & Donut Ring) ---
    // ゲーム・アニメのBoss撃破特有の、ノイズで激しく爆ぜる巨大なドーナツ状爆炎 ＆ 3Dボリューム火球！
    if (empWaveRadius > 0.001f && empWaveIntensity > 0.0001f) {
        // [A] ドーナツ爆炎の波面ノイズ変形（爆炎の突起・激しい火焔のうねり）
        float flameTurbulence = sFBm(float2(angle * 5.0f - time * 6.0f, dist * 10.0f - time * 4.0f)) * 0.55f
                              + sFBm(float2(angle * 10.0f + time * 8.0f, dist * 18.0f)) * 0.30f
                              + sFBm(float2(angle * 2.5f, time * 3.0f)) * 0.15f;

        // ノイズによって有機的に激しくうねるドーナツの中心線半径
        float ringRadius = empWaveRadius + (flameTurbulence - 0.5f) * 0.12f;

        // ドーナツの幅（質量感ある分厚い爆炎の帯: 初期0.32 -> 拡大時0.20）
        float ringWidth = lerp(0.32f, 0.20f, saturate(empWaveRadius * 0.6f));

        // 波面中心線からの距離
        float dRing = abs(dist - ringRadius);

        if (dRing < ringWidth) {
            float normD = dRing / ringWidth; // 0.0(リング中心) -> 1.0(リング境界)
            float ringEnvelope = 1.0f - normD * normD;
            ringEnvelope = ringEnvelope * ringEnvelope; // 滑らかな放物線エンベロープ

            // ① ドーナツ爆炎の内部乱流密度（炎の塊、火焔の濃淡）
            float flameDensity = smoothstep(0.2f, 0.7f, flameTurbulence);

            // ② 白熱コア層（ドーナツの中心線上を走る超高熱純白ライン）
            float coreLine = pow(ringEnvelope, 3.0f) * (0.8f + flameDensity * 1.2f) * 4.5f;

            // ③ 爆炎本体層（ドーナツの帯全体を満たす激しい火焔）
            float flameBody = ringEnvelope * (0.5f + flameDensity * 1.5f) * 3.2f;

            // 合計強度
            float blastGlow = (coreLine + flameBody) * empWaveIntensity;

            // 鮮烈なプラズマ爆炎カラー（純白超高熱コア ➔ 注入された炎色 ➔ 外周の深色）
            float3 colWhiteCore = float3(4.5f, 4.8f, 5.5f);
            float3 colFlame     = flameColor;
            float3 colDeepEdge  = flameColor * 0.35f;

            float3 blastColor;
            if (normD < 0.35f) {
                blastColor = lerp(colWhiteCore, colFlame, normD / 0.35f);
            } else {
                blastColor = lerp(colFlame, colDeepEdge, (normD - 0.35f) / 0.65f);
            }

            // ④ 空間を外側へ猛烈に押し広げる大質量時空屈折歪み
            float distortPower = (coreLine * 0.025f + ringEnvelope * 0.065f) * empWaveIntensity;
            finalUV += (dir * distortPower) / aspectScale;

            // ⑤ ドーナツ波面のエッジ色収差（プリズム分光）
            float chromaticPower = ringEnvelope * (empWaveIntensity * 0.035f + electricChromatic * 0.6f);
            chromaticOffset += (dir * chromaticPower) / aspectScale;
        }
    }

    // --- 2. 衝撃波リングに連動したアーク放電 ＆ 独立ライフサイクル ---
    if (arcIntensity > 0.001f) {
        // 8本の独立放電チャンネル（不規則な周期と位相で独立発火）
        static const float kPeriods[8] = { 0.22f, 0.17f, 0.25f, 0.19f, 0.23f, 0.16f, 0.27f, 0.20f };
        static const float kPhases[8]  = { 0.00f, 0.08f, 0.15f, 0.04f, 0.11f, 0.18f, 0.06f, 0.13f };
        static const float kLifetimes[8] = { 0.14f, 0.11f, 0.15f, 0.12f, 0.14f, 0.10f, 0.16f, 0.12f };

        [unroll]
        for (int i = 0; i < 8; ++i) {
            float period = kPeriods[i];
            float phase = kPhases[i];
            float life = kLifetimes[i];

            float cycleTime = time + phase;
            float cycleId = floor(cycleTime / period);
            float localTime = fmod(cycleTime, period);

            // 寿命を超えたら消灯（余韻が終わり、次のサイクルまで暗黒）
            if (localTime >= life) {
                continue;
            }

            float normT = localTime / life; // 0.0 -> 1.0

            // 白い軸 (Core): 発生の瞬間に一気に発光し、素早く消滅
            float coreIntensity = smoothstep(0.0f, 0.08f, normT) * (1.0f - smoothstep(0.08f, 0.35f, normT));
            // まとう水色の光 (Glow / 余韻): 発生から消灯まで滑らかに減衰して余韻を残す
            float glowIntensity = smoothstep(0.0f, 0.05f, normT) * pow(1.0f - normT, 1.6f);

            float seed = cycleId * 17.317f + float(i) * 5.191f;

            float2 startPt;
            float2 endPt;

            if (empWaveRadius > 0.06f) {
                // ★衝撃波リングと完全連動する放電
                if ((i % 2) == 0) {
                    // 中心から衝撃波リングの波面へ向かってズドンと突き刺さるストライク
                    float strikeAngle = LightningHash12(float2(seed, 0.33f)) * TAU;
                    float2 ringDir = float2(cos(strikeAngle), sin(strikeAngle));
                    startPt = centerIso + ringDir * 0.02f;
                    endPt   = centerIso + ringDir * (empWaveRadius + (LightningHash12(float2(seed, 0.44f)) - 0.5f) * 0.10f);
                } else {
                    // 衝撃波リングの波面そのものをバチバチ這い回る波面アークショート
                    float arcAngle1 = LightningHash12(float2(seed, 0.55f)) * TAU;
                    float arcAngle2 = arcAngle1 + ((LightningHash12(float2(seed, 0.66f)) > 0.5f) ? 1.0f : -1.0f) * (0.4f + LightningHash12(float2(seed, 0.77f)) * 0.6f);
                    float arcR1 = empWaveRadius + (LightningHash12(float2(seed, 0.88f)) - 0.5f) * 0.08f;
                    float arcR2 = empWaveRadius + (LightningHash12(float2(seed, 0.99f)) - 0.5f) * 0.08f;
                    startPt = centerIso + float2(cos(arcAngle1), sin(arcAngle1)) * arcR1;
                    endPt   = centerIso + float2(cos(arcAngle2), sin(arcAngle2)) * arcR2;
                }
            } else {
                // 収縮・タメ・接近時の通常アーク放電
                if ((i % 2) == 0) {
                    float startAngle = LightningHash12(float2(seed, 0.11f)) * TAU;
                    float startR = 0.02f + LightningHash12(float2(seed, 0.22f)) * 0.06f;
                    startPt = centerIso + float2(cos(startAngle), sin(startAngle)) * startR;

                    float endAngle = LightningHash12(float2(seed, 0.33f)) * TAU;
                    float endR = 0.32f + LightningHash12(float2(seed, 0.44f)) * 0.48f;
                    endPt = centerIso + float2(cos(endAngle), sin(endAngle)) * endR;
                } else {
                    float ringAngle1 = LightningHash12(float2(seed, 0.55f)) * TAU;
                    float ringAngle2 = ringAngle1 + ((LightningHash12(float2(seed, 0.66f)) > 0.5f) ? 1.0f : -1.0f) * (0.8f + LightningHash12(float2(seed, 0.77f)) * 1.4f);
                    float ringR1 = 0.04f + LightningHash12(float2(seed, 0.88f)) * 0.07f;
                    float ringR2 = 0.04f + LightningHash12(float2(seed, 0.99f)) * 0.07f;
                    startPt = centerIso + float2(cos(ringAngle1), sin(ringAngle1)) * ringR1;
                    endPt = centerIso + float2(cos(ringAngle2), sin(ringAngle2)) * ringR2;
                }
            }

            // 中点変位法でボルトの距離を評価
            float branchDist;
            float mainDist = EvaluateMidpointLightningBolt(pIso, startPt, endPt, seed, branchDist);

            // 主幹ボルトの発光
            // 白い軸 (Core): 極細の鋭角芯
            float mainCore = exp(-mainDist * 650.0f) * coreIntensity * 3.5f;
            // まとう水色の光 (Glow): 鮮烈なエレクトリックブルー光彩
            float mainGlow = exp(-mainDist * 75.0f) * glowIntensity * 1.2f;
            // 遠方の水色オーラ
            float mainAura = exp(-mainDist * 18.0f) * glowIntensity * 0.35f;

            // 小枝 (Branch) の発光
            float branchCore = exp(-branchDist * 800.0f) * coreIntensity * 2.0f;
            float branchGlow = exp(-branchDist * 95.0f) * glowIntensity * 0.8f;

            float totalCore = mainCore + branchCore;
            float totalGlow = mainGlow + branchGlow;
            float totalAura = mainAura;

            // 外部より供給された放電カラーに基づく合成
            float32_t3 boltColor = float32_t3(1.0f, 1.0f, 1.0f) * totalCore
                                 + lightningColor * totalGlow
                                 + lightningColor * 0.35f * totalAura;

            lightningEmission += boltColor * arcIntensity;
        }
    }

    // --- 3. 電磁波干渉ジッター（微小な水平色収差） ---
    if (electricChromatic > 0.0001f) {
        float jitter = sin(uv.y * 300.0f + time * 40.0f) * electricChromatic * 0.20f;
        chromaticOffset.x += jitter;
    }

    // --- 4. サンプリングと合成 ---
    float32_t3 sampleColor;
    if (length(chromaticOffset) > 0.0001f) {
        sampleColor = SampleWithRGBShift(tex, smp, finalUV, chromaticOffset);
    } else {
        sampleColor = tex.Sample(smp, finalUV).rgb;
    }

    // 白飛び塊を作らない、雷の純粋加算合成
    sampleColor += lightningEmission;

    // 高圧プラズマ白熱全画面フラッシュ（爆発の瞬間のみ）
    sampleColor += float32_t3(1.1f, 1.2f, 1.4f) * plasmaFlashIntensity;

    return sampleColor;
}

