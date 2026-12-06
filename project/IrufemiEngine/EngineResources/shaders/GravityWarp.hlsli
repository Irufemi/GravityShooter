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
    // 内周ほど急峻に吸い込まれる回転速度
    float swirlSpeed = 0.38f + 0.18f / (dist + 0.20f);
    float swirlAmount = strength * 3.6f * log(dist + 0.15f) - time * swirlSpeed;
    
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
    
    // 中心に近いほど急峻に強くなる減衰カーブ
    float factor = 1.0f - smoothstep(0.0f, radius, dist);
    float angle = strength * factor * factor * 2.5f + time * 0.5f * factor;
    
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

    // 波面（リング帯）の距離
    float d = abs(dist - radius);
    if (d > waveWidth) {
        return result;
    }

    // ガウシアン風の滑らかな減衰窓
    float normD = d / waveWidth;
    float wave = (1.0f - normD * normD);
    wave = wave * wave;

    // 波紋の正弦波変位（中心に向かって引き込まれる、または外側に押し出される波）
    float disp = sin((dist - radius) / waveWidth * 3.14159265f) * wave * intensity;

    result.uvOffset = uvDir * disp;
    result.chromaticOffset = uvDir * (wave * chromaticRatio);

    // スペクトルフリンジ（暗い背景下でも視認可能なプリズム分光発光）
    float redGlow   = saturate(disp * 15.0f);
    float blueGlow  = saturate(-disp * 15.0f);
    float greenGlow = saturate(abs(disp) * 3.0f);
    result.prismGlow = float3(redGlow, greenGlow * 0.5f, blueGlow) * (wave * 0.5f);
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

    // Plane内接円の外側は完全に無加工でバイパス（四角いエッジ見切れを1pxも出さない）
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
    float n1 = snoise(localP * 3.1f + float2(flowT, -flowT * 0.65f));
    float n2 = snoise(localP * 6.2f + float2(-flowT * 0.85f + seed * 5.3f, flowT * 1.15f));
    float turb = n1 * 0.65f + n2 * 0.35f;
    float2 noiseGrad = float2(n1 - n2 * 0.5f, n2 + n1 * 0.5f);

    // 2. 2拍の重力捕縛エンベロープ（前半0..0.35: 内向き収束 / 後半0.35..1.0: 臨界脈動・空間復元）
    float p = saturate(progress);
    float implosionPhase = saturate(p / 0.35f);
    float releasePhase = saturate((p - 0.35f) / 0.65f);
    float wellEnvelope = (p < 0.35f) ? sin(implosionPhase * 1.5707963f) : pow(1.0f - releasePhase, 1.45f);

    // [A] 特異点への重力移流（内向きピンチ屈折）＋ 極座標重力渦（空間のねじれ）
    float wellProfile = 1.0f - smoothstep(0.0f, 0.86f, rNorm);
    wellProfile = wellProfile * wellProfile;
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

    float signedSlope = sin(clamp((distortedR - ringCenterNorm) / ringWidthNorm, -1.0f, 1.0f) * 3.14159265f) * ringMask;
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
    float redGlow   = saturate(fringeSlope * 1.55f);
    float blueGlow  = saturate(-fringeSlope * 1.65f);
    float greenGlow = saturate(abs(fringeSlope) * 0.55f);
    float3 spectrumFringe = float3(redGlow * 1.20f, greenGlow * 0.65f, blueGlow * 1.30f)
                          * (ringMask * 0.78f + wellProfile * 0.18f);

    // 特異点コア外周への繊細な重力オーラ（GravityWarp共通パレット）
    float coreEdge = wellProfile * (1.0f - wellProfile) * 4.0f;
    float3 gravityEdgeGlow = GetGravityAuraColor(wellEnvelope * 0.85f).rgb * (coreEdge * 0.28f * wellEnvelope);

    result.prismGlow = (spectrumFringe + gravityEdgeGlow) * boundaryMask;
    result.isActive = true;
    return result;
}

#endif // GRAVITY_WARP_HLSLI
