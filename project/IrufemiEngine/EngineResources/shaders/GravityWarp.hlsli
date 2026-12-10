/**
 * @file GravityWarp.hlsli
 * @brief 重力レンズ・空間歪曲・重力渦（Vortex Swirl）プロシージャル計算ライブラリ
 * @details タイトル星雲（CosmicNebula）、画面遷移（RadialBlur / Transition）、
 *          およびインゲーム重力アクションで共通利用される空間幾何学歪曲関数群。
 */

#pragma once
#ifndef GRAVITY_WARP_HLSLI
#define GRAVITY_WARP_HLSLI

#include "Noise.hlsli"

static const float GRAVITY_PI  = 3.14159265f;
static const float GRAVITY_TAU = 6.28318530718f;

// ============================================================================
// 共通プリミティブ関数群（重力表現ファミリーの基礎演算コア）
// ============================================================================

/**
 * @brief 衝撃波・重力波面リングのガウシアン風減衰窓と正弦波勾配を計算する
 * @param dist 中心からの距離
 * @param radius 波面リングの半径
 * @param waveWidth 波面リングの幅
 * @param outWindow 算出された減衰窓 (1 - normD^2)^2
 * @param outSignedWave 算出された正弦波勾配 sin((dist - radius) / waveWidth * PI) * outWindow
 * @return リング帯域内であれば true
 */
bool EvaluateGravityRingProfile(float dist, float radius, float waveWidth, out float outWindow, out float outSignedWave) {
    outWindow = 0.0f;
    outSignedWave = 0.0f;
    if (waveWidth <= 0.0001f) {
        return false;
    }

    float d = abs(dist - radius);
    if (d >= waveWidth) {
        return false;
    }

    float normD = d / waveWidth;
    float w = 1.0f - normD * normD;
    outWindow = w * w;
    outSignedWave = sin((dist - radius) / waveWidth * GRAVITY_PI) * outWindow;
    return true;
}

/**
 * @brief 特異点への内向き重力ピンチ減衰カーブを計算する
 * @param dist 中心からの距離
 * @param maxRadius 影響最大半径
 * @return 二乗スムースステップ減衰係数 [0..1]
 */
float EvaluateGravityPinchProfile(float dist, float maxRadius) {
    float p = 1.0f - smoothstep(0.0f, maxRadius, dist);
    return p * p;
}

/**
 * @brief 波面勾配の極性からスペクトルフリンジ（赤/オレンジ ↔ シアン/青）分光発光を計算する
 * @param slope 波面勾配または変位量（正＝赤側、負＝青/シアン側）
 * @param sensitivity RGB各チャンネルの勾配感度 (x: 赤, y: 緑, z: 青)
 * @param rgbWeight RGB各チャンネルの発光倍率
 * @param maskWeight 空間マスク係数（波面リングや重力井戸の重み）
 * @return プリズム分光発光RGB
 */
float3 EvaluateGravitySpectrumFringe(float slope, float3 sensitivity, float3 rgbWeight, float maskWeight) {
    // 暗い背景では単なるUV屈折だけだと歪みが視認しづらいため、
    // 波面勾配の符号に応じて外側（正）に赤・内側（負）にシアンのプリズム分光光彩を加算する
    float3 glow = float3(
        saturate(slope * sensitivity.x),
        saturate(abs(slope) * sensitivity.y),
        saturate(-slope * sensitivity.z)
    );
    return (glow * rgbWeight) * maskWeight;
}

/**
 * @brief 2系統の対向流動Simplexノイズによる有機的な時空のうねりと擬似法線勾配を計算する
 * @param localP 正規化局所座標
 * @param flowT 流動時間オフセット
 * @param seed 個体位相シード
 * @param outGrad 擬似法線勾配ベクトル
 * @return 合成乱流値
 */
float EvaluateDualFlowGravityNoise(float2 localP, float flowT, float seed, out float2 outGrad) {
    float n1 = snoise(localP * 3.1f + float2(flowT, -flowT * 0.65f));
    float n2 = snoise(localP * 6.2f + float2(-flowT * 0.85f + seed * 5.3f, flowT * 1.15f));
    outGrad = float2(n1 - n2 * 0.5f, n2 + n1 * 0.5f);
    return n1 * 0.65f + n2 * 0.35f;
}

// ============================================================================
// 座標歪曲・カラーパレット関数群
// ============================================================================

/**
 * @brief 重力渦（極座標 Twist）による空間座標の回転変位を計算する
 * @param p アスペクト比補正後の中心相対座標
 * @param strength 渦の回転強度（係数）
 * @param time 時間経過による動的流動オフセット
 * @param ellipticalFactor 楕円歪み係数（Y軸のスケール、デフォルト 1.0）
 * @return 渦巻き回転後の相対座標
 */
float2 CalculateGravitySwirlCoords(float2 p, float strength, float time = 0.0f, float ellipticalFactor = 1.0f) {
    float dist = length(float2(p.x, p.y * ellipticalFactor));
    // 密度波パターン回転（角速度を半径から独立させ 2PI でラップすることで時間経過による無限巻き込みを防止）
    float patternPhase = fmod(time * 0.58f, GRAVITY_TAU);
    float swirlAmount = strength * 3.6f * log(dist + 0.15f) - patternPhase;
    
    float s, c;
    sincos(swirlAmount, s, c);
    
    return float2(
        p.x * c - p.y * s,
        p.x * s + p.y * c
    );
}

/**
 * @brief 画面遷移・ポストプロセス用のUV重力歪曲オフセットを計算する
 * @param uv 元の正規化テクスチャ座標 (0.0 - 1.0)
 * @param center 歪みの中心UV座標 (例: 0.5, 0.42)
 * @param strength 歪曲強度 [0.0 - 1.0]
 * @param radius 歪曲が影響する最大半径 (UV空間)
 * @param time アニメーション時間
 * @return 空間歪曲後のサンプリングUV座標
 */
float2 CalculateGravitySwirlUV(float2 uv, float2 center, float strength, float radius = 0.85f, float time = 0.0f) {
    float2 delta = uv - center;
    float dist = length(delta);
    
    // 中心に近いほど急峻に強くなる減衰カーブ（時間項は有界な周期揺らぎにし、無限巻き込みを防止）
    float factor = 1.0f - smoothstep(0.0f, radius, dist);
    float angle = strength * factor * factor * 2.5f + sin(fmod(time * 0.8f, GRAVITY_TAU)) * 0.25f * factor;
    
    float s, c;
    sincos(angle, s, c);
    
    float2 rotated = float2(
        delta.x * c - delta.y * s,
        delta.x * s + delta.y * c
    );
    
    return center + rotated;
}

/**
 * @brief 退廃世界・重力異常を象徴するシアン〜ディープインディゴの光彩カラーを取得する
 * @param intensity 光彩の強度 [0.0 - 1.0]
 * @return RGBAカラー (シアン〜バイオレット〜ディープブラック)
 */
float4 GetGravityAuraColor(float intensity) {
    float3 colDeep = float3(0.01f, 0.03f, 0.06f);   // 漆黒の重力深淵
    float3 colCyan = float3(0.12f, 0.85f, 0.95f);   // 鮮烈なエレクトリックシアン
    float3 colAmethyst = float3(0.35f, 0.12f, 0.55f); // 重力異常バイオレット
    
    float t = saturate(intensity);
    float3 rgb = lerp(colDeep, lerp(colCyan, colAmethyst, t * 0.4f), t);
    return float4(rgb, t);
}

/**
 * @struct GravityRippleResult
 * @brief 重力波紋・空間歪曲の評価結果（UV変位・色収差オフセット・プリズム分光発光）
 */
struct GravityRippleResult {
    float2 uvOffset;
    float2 chromaticOffset;
    float3 prismGlow;
    bool isActive;
};

/**
 * @brief 重力波紋（ガウシアン減衰窓＋正弦波変位＋スペクトルフリンジ分光）の共通コア計算
 * @param dist 中心からの距離（全画面UV空間またはアスペクト補正済み等方空間）
 * @param radius 現在の波紋半径
 * @param intensity 歪曲強度
 * @param waveWidth 波面のリング幅
 * @param chromaticRatio RGB色収差比率
 * @param uvDir UV空間における変位方向ベクトル
 * @return 算出された変位・色収差・分光発光
 */
GravityRippleResult EvaluateGravityRippleWave(float dist, float radius, float intensity, float waveWidth, float chromaticRatio, float2 uvDir) {
    GravityRippleResult result;
    result.uvOffset = float2(0.0f, 0.0f);
    result.chromaticOffset = float2(0.0f, 0.0f);
    result.prismGlow = float3(0.0f, 0.0f, 0.0f);
    result.isActive = false;

    if (intensity <= 0.0001f || waveWidth <= 0.0001f || dist <= 0.0001f) {
        return result;
    }

    float wave = 0.0f;
    float signedWave = 0.0f;
    if (!EvaluateGravityRingProfile(dist, radius, waveWidth, wave, signedWave)) {
        return result;
    }

    // 波紋の正弦波変位（中心に向かって引き込まれる、または外側に押し出される波）
    float disp = signedWave * intensity;

    result.uvOffset = uvDir * disp;
    result.chromaticOffset = uvDir * (wave * chromaticRatio);

    // スペクトルフリンジ（暗い背景下でも視認可能なプリズム分光発光）
    result.prismGlow = EvaluateGravitySpectrumFringe(
        disp, float3(15.0f, 3.0f, 15.0f), float3(1.0f, 0.5f, 1.0f), wave * 0.5f);
    result.isActive = true;
    return result;
}

/**
 * @brief 全画面ポストプロセス用（既存互換・UV空間基準）の重力波紋を評価する
 * @param uv 正規化スクリーンUV [0..1]
 * @param center 波紋中心UV [0..1]
 * @param radius 波紋半径（UV空間）
 * @param intensity 歪曲強度
 * @param waveWidth 波面幅（UV空間）
 * @param chromaticRatio RGB色収差比率
 */
GravityRippleResult EvaluateScreenGravityRipple(float2 uv, float2 center, float radius, float intensity, float waveWidth, float chromaticRatio) {
    float2 delta = uv - center;
    float dist = length(delta);
    float2 dir = (dist > 0.0001f) ? (delta / dist) : float2(0.0f, 0.0f);
    return EvaluateGravityRippleWave(dist, radius, intensity, waveWidth, chromaticRatio, dir);
}

/**
 * @brief 3D局所マスク用（アスペクト比補正済み・重力異常ディストーション）を評価する
 * @details 単調な正円水波から脱却し、以下の3要素を統合して重力空間の捕縛・圧縮を表現する:
 *          1. 2系統流動Simplexノイズによる有機的な時空のうねり・擬似法線屈折
 *          2. 特異点への重力移流（内向きピンチ＋極座標重力渦スワール）と収束→反発の2拍モーション
 *          3. 波面勾配の極性（外側＝赤/オレンジ、内側＝シアン/青）に応じたスペクトルフリンジ分光発光＋RGB色収差
 * @param uv 正規化スクリーンUV [0..1]
 * @param center 捕縛中心UV [0..1]
 * @param aspect レンダーターゲットのアスペクト比 (width / height)
 * @param maxRadiusUV Plane内に収まる高さ基準の等方最大半径
 * @param intensity 歪曲強度
 * @param progress 再生進捗 [0..1]
 * @param seed スロット固有ノイズ位相シード
 * @param chromaticRatio RGB色収差比率
 */
GravityRippleResult EvaluateLocalGravityRipple(float2 uv, float2 center, float aspect, float maxRadiusUV, float intensity, float progress, float seed, float chromaticRatio) {
    GravityRippleResult result;
    result.uvOffset = float2(0.0f, 0.0f);
    result.chromaticOffset = float2(0.0f, 0.0f);
    result.prismGlow = float3(0.0f, 0.0f, 0.0f);
    result.isActive = false;

    if (intensity <= 0.0001f || maxRadiusUV <= 0.0001f) {
        return result;
    }

    float safeAspect = max(aspect, 0.0001f);
    float2 invAspect = float2(rcp(safeAspect), 1.0f);
    float2 delta = (uv - center) * float2(safeAspect, 1.0f);
    float dist = length(delta);
    float rNorm = dist / maxRadiusUV;

    // Plane内接円の外側は即バイパス（四角いエッジ見切れ防止 ＋ 後段の色収差3回フェッチ負荷を削減）
    if (rNorm >= 1.0f || dist <= 0.0001f) {
        return result;
    }

    float boundaryMask = 1.0f - smoothstep(0.66f, 0.98f, rNorm);
    boundaryMask = boundaryMask * boundaryMask;
    if (boundaryMask <= 0.0001f) {
        return result;
    }

    float2 radDir = delta / dist;
    float2 tanDir = float2(-radDir.y, radDir.x);

    // 1. 2系統の対向流動Simplexノイズによる有機的な時空のうねり ＆ 擬似法線勾配
    float2 localP = delta / maxRadiusUV;
    float flowT = progress * 2.6f + seed * 13.7f;
    float2 noiseGrad = float2(0.0f, 0.0f);
    float turb = EvaluateDualFlowGravityNoise(localP, flowT, seed, noiseGrad);

    // 2. 2拍の重力捕縛エンベロープ（前半0..0.35: 内向き収束 / 後半0.35..1.0: 臨界脈動・空間復元）
    float p = saturate(progress);
    float implosionPhase = saturate(p / 0.35f);
    float releasePhase = saturate((p - 0.35f) / 0.65f);
    float wellEnvelope = (p < 0.35f) ? sin(implosionPhase * 1.5707963f) : pow(1.0f - releasePhase, 1.45f);

    // [A] 特異点への重力移流（内向きピンチ屈折）＋ 極座標重力渦（空間のねじれ）
    float wellProfile = EvaluateGravityPinchProfile(rNorm, 0.86f);
    float pinchDisp = wellProfile * wellEnvelope * intensity * (0.85f + turb * 0.35f);
    float swirlDisp = wellProfile * (1.0f - rNorm) * wellEnvelope * intensity * 0.55f;

    // [B] 乱流ノイズで有機的に歪んだ重力異常波面（外周0.80 -> コア0.24へ収束後、0.46へ脈動解放）
    float ringCenterNorm = (p < 0.35f)
        ? lerp(0.80f, 0.24f, implosionPhase * implosionPhase)
        : lerp(0.24f, 0.46f, 1.0f - pow(1.0f - releasePhase, 2.0f));
    float distortedR = rNorm + turb * 0.14f;
    float ringWidthNorm = 0.20f;
    float dRing = abs(distortedR - ringCenterNorm);
    float ringMask = saturate(1.0f - dRing / ringWidthNorm);
    ringMask = ringMask * ringMask;

    float signedSlope = sin(clamp((distortedR - ringCenterNorm) / ringWidthNorm, -1.0f, 1.0f) * GRAVITY_PI) * ringMask;
    float ringDisp = signedSlope * wellEnvelope * intensity * 1.20f;

    // 最終UV変位（動径ピンチ＋うねる波面＋極座標スワール＋擬似法線ゆらぎ）
    float2 rawDisp = radDir * (pinchDisp + ringDisp)
                   + tanDir * swirlDisp
                   + noiseGrad * (wellProfile * wellEnvelope * intensity * 0.22f);
    result.uvOffset = rawDisp * invAspect * boundaryMask;

    // 3. RGB色収差（動径＋接線方向への重力プリズム分散）
    float2 rawChromatic = radDir * (ringMask * 1.35f + wellProfile * 0.55f)
                        + tanDir * (wellProfile * 0.35f);
    result.chromaticOffset = rawChromatic * invAspect * (wellEnvelope * chromaticRatio * boundaryMask);

    // 4. スペクトルフリンジ（波面勾配の外側＝赤/オレンジ、内側＝シアン/青の分光発光）
    float fringeSlope = signedSlope * wellEnvelope + (wellProfile * wellEnvelope * turb * 0.30f);
    float3 spectrumFringe = EvaluateGravitySpectrumFringe(
        fringeSlope, float3(1.55f, 0.55f, 1.65f), float3(1.20f, 0.65f, 1.30f),
        ringMask * 0.78f + wellProfile * 0.18f);

    // 特異点コア外周への繊細な重力オーラ（GravityWarp共通パレット）
    float coreEdge = wellProfile * (1.0f - wellProfile) * 4.0f;
    float3 gravityEdgeGlow = GetGravityAuraColor(wellEnvelope * 0.85f).rgb * (coreEdge * 0.28f * wellEnvelope);

    result.prismGlow = (spectrumFringe + gravityEdgeGlow) * boundaryMask;
    result.isActive = true;
    return result;
}

/**
 * @brief 3D局所マスク用・不定形重力裂け目（Gravity Shift / Slipstream Rift）を評価する
 * @details 正方形Planeの内接円内に完全に収めつつ、進行方向への非等方スリット座標と
 *          2系統流動Simplexノイズによる境界変調・中心線うねりを組み合わせ、
 *          四角い見切れも機械的な正円/楕円もない有機的・不定形な空間の裂け目を生成する。
 * @param uv 正規化スクリーンUV [0..1]
 * @param center 発動中心UV [0..1]
 * @param aspect レンダーターゲットのアスペクト比 (width / height)
 * @param maxRadiusUV 正方形Plane内に収まる高さ基準の等方最大半径
 * @param intensity 歪曲強度
 * @param progress 再生進捗 [0..1]
 * @param seed 個体位相シード
 * @param chromaticRatio RGB色収差比率
 * @param angleRad 進行方向角（ラジアン: 右=0, 上=+PI/2）
 */
GravityRippleResult EvaluateLocalGravityRift(float2 uv, float2 center, float aspect, float maxRadiusUV,
                                             float intensity, float progress, float seed, float chromaticRatio,
                                             float angleRad) {
    GravityRippleResult result;
    result.uvOffset = float2(0.0f, 0.0f);
    result.chromaticOffset = float2(0.0f, 0.0f);
    result.prismGlow = float3(0.0f, 0.0f, 0.0f);
    result.isActive = false;

    if (intensity <= 0.0001f || maxRadiusUV <= 0.0001f) {
        return result;
    }

    float safeAspect = max(aspect, 0.0001f);
    float2 invAspect = float2(rcp(safeAspect), 1.0f);
    float2 delta = (uv - center) * float2(safeAspect, 1.0f);
    float dist = length(delta);
    float rCircle = dist / maxRadiusUV;

    // 正方形Plane内接円の外側は完全に無加工バイパス（四角い見切れを1pxも出さない）
    if (rCircle >= 1.0f || dist <= 0.0001f) {
        return result;
    }

    // 進行方向軸（スクリーンUVは下向き+Yのため sin を反転）
    float s, c;
    sincos(angleRad, s, c);
    float2 uAxis = float2(c, -s);
    float2 vAxis = float2(s, c);

    float2 rotP = float2(dot(delta, uAxis), dot(delta, vAxis)) / maxRadiusUV;

    // 1. 流動Simplexノイズによる有機的な不定形歪み（境界・中心線ともにうねる）
    float p = saturate(progress);
    float flowT = p * 3.2f + seed * 11.3f;
    float2 noiseGrad = float2(0.0f, 0.0f);
    float turb = EvaluateDualFlowGravityNoise(rotP * 1.45f, flowT, seed, noiseGrad);
    float bendWave = snoise(float2(rotP.x * 2.4f - flowT * 0.9f, seed * 4.7f));
    float edgeRipple = snoise(float2(rotP.x * 4.5f + flowT * 1.2f, rotP.y * 4.5f - flowT * 0.8f));

    // スリット中心線をうねらせ、進行方向へ伸びる非等方空間へ写像（時間経過で伸びてから閉じる）
    float openEase = (p < 0.20f) ? sin((p / 0.20f) * 1.5707963f) : pow(1.0f - saturate((p - 0.20f) / 0.80f), 1.55f);
    float majorHalf = lerp(0.55f, 0.86f, smoothstep(0.0f, 0.35f, p));
    float minorHalf = lerp(0.28f, 0.14f, p) * (0.75f + 0.25f * openEase);
    float warpedY = rotP.y + bendWave * 0.11f;
    float2 slitP = float2(rotP.x / max(majorHalf, 0.05f), warpedY / max(minorHalf, 0.05f));

    // 不定形距離場（境界そのものがSimplexノイズで有機的に揺らぐ）
    float organicR = length(slitP) + turb * 0.34f + edgeRipple * 0.14f;
    float outerSafe = 1.0f - smoothstep(0.76f, 0.98f, rCircle);
    outerSafe = outerSafe * outerSafe;

    float shapeMask = (1.0f - smoothstep(0.32f, 1.02f, organicR)) * outerSafe;
    if (shapeMask <= 0.0001f) {
        return result;
    }

    // 2. 不定形エッジ帯（裂け目の縁がシアン〜プリズムに揺らぐ）
    float rimBand = saturate(1.0f - abs(organicR - 0.72f) / 0.32f);
    rimBand = rimBand * rimBand * outerSafe;

    // 3. 空間の引きずり（進行方向シアー）＋ 法線揺らぎによる重力レンズ屈折
    float2 radDir = delta / dist;
    float2 rawDisp = uAxis * (shapeMask * openEase * intensity * 0.95f)
                   + vAxis * (sign(warpedY) * rimBand * openEase * intensity * 0.55f)
                   + noiseGrad * (shapeMask * openEase * intensity * 0.45f)
                   + radDir * (rimBand * openEase * intensity * 0.25f);
    result.uvOffset = rawDisp * invAspect;

    // 4. RGB色収差（不定形エッジ沿いのみに繊細に分散）
    float2 rawChromatic = uAxis * (shapeMask * 0.65f + rimBand * 0.85f) + noiseGrad * (rimBand * 0.40f);
    result.chromaticOffset = rawChromatic * invAspect * (openEase * chromaticRatio * outerSafe);

    // 5. 重力シアン光彩 ＋ 繊細なスペクトルフリンジ
    float3 auraGlow = GetGravityAuraColor(openEase * 0.90f).rgb * (rimBand * 0.62f + shapeMask * 0.14f) * openEase;
    float3 fringe = EvaluateGravitySpectrumFringe(
        (turb + edgeRipple * 0.5f) * openEase, float3(1.20f, 0.65f, 1.75f), float3(0.45f, 0.85f, 1.35f),
        rimBand * 0.55f);

    result.prismGlow = (auraGlow + fringe) * outerSafe;
    result.isActive = true;
    return result;
}

/**
 * @struct BlackHoleSupernovaResult
 * @brief ブラックホール＆スーパーノヴァ（自機撃沈・大規模重力崩壊）の評価結果
 */
struct BlackHoleSupernovaResult {
    float2 finalUV;
    float2 chromaticOffset;
    float3 photonGlow;
    float blackHoleAlpha;
    float gravityAbsorption;
    bool isActive;
};

/**
 * @brief ブラックホール特異点＋スーパーノヴァ大質量重力波面を評価する
 * @details 重力表現ファミリーのフルスケール版。事象の地平面（絶対吸光コア）、
 *          求心スワールレンズ、フォトン球、共通リングプロファイルによる大質量重力界面、
 *          7色プリズム虹、および螺旋Simplex流動グラデーションを統合計算する。
 */
BlackHoleSupernovaResult EvaluateBlackHoleSupernova(float2 uv, float2 center, float aspect, float bhRadius,
                                                    float pullIntensity, float snRadius, float snIntensity,
                                                    float snChromaticRatio) {
    BlackHoleSupernovaResult result;
    result.finalUV = uv;
    result.chromaticOffset = float2(0.0f, 0.0f);
    result.photonGlow = float3(0.0f, 0.0f, 0.0f);
    result.blackHoleAlpha = 0.0f;
    result.gravityAbsorption = 0.0f;
    result.isActive = false;

    float safeAspect = max(aspect, 0.0001f);
    float2 aspectCorrection = float2(safeAspect, 1.0f);
    float2 delta = (uv - center) * aspectCorrection;
    float dist = length(delta);
    if (dist <= 0.0001f) {
        return result;
    }

    float2 dir = delta / dist;
    float2 tangent = float2(-dir.y, dir.x);
    float angle = atan2(dir.y, dir.x);

    // --- 1. カイラル・ボイド特異点（絶対吸光コア ＆ フォトンリング ＆ 求心スワール） ---
    if (bhRadius > 0.001f) {
        result.blackHoleAlpha = 1.0f - smoothstep(bhRadius * 0.45f, bhRadius * 0.98f, dist);

        if (dist >= bhRadius * 0.5f) {
            float pull = (bhRadius / dist) * pullIntensity;
            float2 uvOffset = (dir * pull * 0.7f + tangent * pull * 0.3f) / aspectCorrection;
            result.finalUV -= uvOffset;
        }

        float dCore = abs(dist - bhRadius);
        float coreRing = exp(-pow(dCore / (bhRadius * 0.20f), 2.0f));
        result.photonGlow += float3(coreRing * 0.4f, coreRing * 1.5f, coreRing * 3.0f) * 1.6f;
    }

    // --- 2. 幻想的重力昇華・スーパーノヴァ（大質量重力波面 ＆ 多層重力グラデーション） ---
    if (snIntensity > 0.0001f && snRadius > 0.001f) {
        // [A] ① メイン重力界面（共通リングプロファイルを使用）
        float waveWidth = 0.095f;
        float shockWave = 0.0f;
        float unusedSigned = 0.0f;
        if (EvaluateGravityRingProfile(dist, snRadius, waveWidth, shockWave, unusedSigned)) {
            result.finalUV += (dir * (shockWave * snIntensity * 1.25f)) / aspectCorrection;
            result.chromaticOffset = (dir * (shockWave * snChromaticRatio * 1.35f)) / aspectCorrection;

            float rainbowPhase = (dist - snRadius) / waveWidth;
            float3 rainbow = 0.5f + 0.5f * cos(GRAVITY_TAU * (float3(0.0f, 0.33f, 0.67f) + rainbowPhase * 1.2f));
            result.photonGlow += rainbow * (shockWave * snIntensity * 1.8f);
        }

        // ② 二重副重力波紋（先行・後続波頭）
        float dPre = abs(dist - snRadius * 1.08f);
        if (dPre < 0.024f) {
            float preWave = 1.0f - (dPre / 0.024f);
            result.photonGlow += float3(preWave * 0.2f, preWave * 1.1f, preWave * 2.2f) * (snIntensity * 0.45f);
        }
        float dTrail = abs(dist - snRadius * 0.78f);
        if (dTrail < 0.032f) {
            float trailWave = 1.0f - (dTrail / 0.032f);
            result.photonGlow += float3(trailWave * 1.0f, trailWave * 0.4f, trailWave * 2.2f) * (snIntensity * 0.40f);
        }

        // [B] 衝撃波内部の多層重力グラデーション
        if (dist < snRadius && dist > bhRadius) {
            float normR = dist / snRadius;
            float innerEnvelope = sin(normR * GRAVITY_PI);

            float swirlPower = pow(1.0f - normR, 1.4f) * snIntensity * 0.065f;
            float2 gravityDistort = (dir * 0.3f + tangent * 0.7f) * (swirlPower * innerEnvelope);
            result.finalUV += gravityDistort / aspectCorrection;

            float swirlAngle = angle + (1.0f - normR) * 2.0f;
            float radialFlow = normR * 3.2f - snRadius * 1.4f;
            float streamNoise = sFBm(float2(swirlAngle * 2.0f, radialFlow));
            float streamVal = streamNoise * 0.5f + 0.5f;

            float darkDepth = pow(1.0f - streamVal, 2.0f) * innerEnvelope * snIntensity;
            result.gravityAbsorption = darkDepth * 0.85f;

            float3 colDeepIndigo = float3(0.08f, 0.05f, 0.45f);
            float3 colMagenta    = float3(1.40f, 0.10f, 0.90f);
            float3 colViolet     = float3(0.70f, 0.15f, 1.80f);
            float3 colCyan       = float3(0.20f, 1.60f, 2.80f);

            float3 flowColor;
            if (normR < 0.33f) {
                flowColor = lerp(colDeepIndigo, colMagenta, normR / 0.33f);
            } else if (normR < 0.66f) {
                flowColor = lerp(colMagenta, colViolet, (normR - 0.33f) / 0.33f);
            } else {
                flowColor = lerp(colViolet, colCyan, (normR - 0.66f) / 0.34f);
            }

            float whiteRatio = smoothstep(1.0f, 3.2f, snRadius);
            flowColor = lerp(flowColor, float3(2.5f, 2.5f, 3.0f), whiteRatio);
            result.gravityAbsorption *= (1.0f - whiteRatio);

            float streamGlow = pow(streamVal, lerp(1.8f, 0.8f, whiteRatio)) * innerEnvelope * snIntensity * lerp(1.4f, 2.2f, whiteRatio);
            result.photonGlow += flowColor * streamGlow;

            float ripple = sin(dist * 34.0f - snRadius * 14.0f) * innerEnvelope;
            float2 rippleDisplacement = dir * (ripple * snIntensity * 0.008f);
            result.finalUV += rippleDisplacement / aspectCorrection;
        }
    }

    result.isActive = true;
    return result;
}

#endif // GRAVITY_WARP_HLSLI
