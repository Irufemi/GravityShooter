#include "PostProcessParameters.hlsli"
#include "Fullscreen.hlsli"
#include "PostProcess.hlsli"

// --- 定数バッファ定義 ---




cbuffer CustomEffectParamsBuffer : register(b3) {
    CustomEffectParams gCustomParams[256];
};

ConstantBuffer<PostProcessParams> gParams : register(b0);
SamplerState gSampler : register(s0);
SamplerState gSamplerPoint : register(s1);



/**
 * @brief 自機等の保護対象オブジェクトに対してスキップすべき視認性阻害エフェクトかどうかを判定する
 * @param mode ポストプロセスモード
 * @return true の場合、isProtected なピクセルではスキップされる
 */
bool IsDistortionOrBlurEffect(int32_t mode) {
    switch (mode) {
        case kPostProcessMode_Vignette:
        case kPostProcessMode_Noise:
        case kPostProcessMode_Slide:
        case kPostProcessMode_Dissolve:
        case kPostProcessMode_DepthBasedOutline:
        case kPostProcessMode_RadialBlur:
        case kPostProcessMode_Glitch:
        case kPostProcessMode_LuminanceBasedOutline:
        case kPostProcessMode_Pixelation:
        case kPostProcessMode_Pointillism:
        case kPostProcessMode_Posterization:
        case kPostProcessMode_NightVision:
        case kPostProcessMode_Kaleidoscope:
        case kPostProcessMode_ChromaticAberration:
        case kPostProcessMode_DisplacementMap:
        case kPostProcessMode_DirectionalBlur:
        case kPostProcessMode_Halftone:
        case kPostProcessMode_DepthOfField:
            return true;
        default:
            return false;
    }
}

/**
 * @brief 3D局所重力歪曲Plane（個別パラメータ有効なGravityDistortionマスク）かどうかを判定する
 * @details 既存の他カスタムエフェクト（DisplacementMapやアウトライン等）の挙動を一切変更しないようピンポイントに判定する
 */
bool IsLocalGravityDistortionPlane(int effectMode, CustomEffectParams cParams) {
    return (effectMode == kPostProcessMode_GravityDistortion) && (cParams.param3 > 0.0f);
}

/**
 * @brief マスク（ID）ベースのカスタムアウトラインを適用する
 * 
 * 自身のピクセルだけでなく周囲のマスクIDをサンプリングし、エッジを検出します。
 * 境界と判定された場合、最も支配的なマスクIDに対応する CustomEffectParams を取得し、色と太さを適用します。
 */
float32_t3 ApplyMaskBasedOutline(float32_t3 color, float32_t2 uv, float32_t2 uvStepSize, Texture2D<float32_t4> maskTex, SamplerState smp) {
    // アウトラインが無効化されている場合は、探索を行わず即座にバイパス
    if (gParams.maskOutlineMaxRadius <= 0) {
        return color;
    }

    float32_t4 centerMask = maskTex.SampleLevel(smp, uv, 0);
    int centerEffect = round(centerMask.r * 255.0f);
    int centerInstance = round(centerMask.g * 255.0f);

    // Outer Silhouette 方式（自機・特定オブジェクトの外周シルエット保護）
    // 自身のピクセルがオブジェクト表面（centerInstance > 0）である場合は、
    // モデル自体のテクスチャやライティング・ディテールを保護するため、
    // 内側への侵食アウトラインは描画せずそのままリターンする
    // （3D局所重力歪曲Planeのみ透明空間マスクのため除外。先にcenterEffectで判定し動的CBVロードを回避）
    if (centerInstance > 0) {
        bool isLocalRippleCenter = (centerEffect == kPostProcessMode_GravityDistortion) &&
                                   (centerInstance < 256) &&
                                   (gCustomParams[centerInstance].param3 > 0.0f);
        if (!isLocalRippleCenter) {
            return color;
        }
    }

    float maxWeight = 0.0f;
    float32_t3 outlineColor = color;
    
    int kRadius = clamp(gParams.maskOutlineMaxRadius, 1, 15); // パラメータで探索範囲を動的化

    for (int y = -kRadius; y <= kRadius; y++) {
        for (int x = -kRadius; x <= kRadius; x++) {
            if (x == 0 && y == 0) continue;
            
            float dist = sqrt(float(x * x + y * y));
            if (dist > float(kRadius)) continue;

            float32_t2 offset = float32_t2(x, y) * uvStepSize;
            float32_t4 neighborMask = maskTex.SampleLevel(smp, uv + offset, 0);
            int neighborInstance = round(neighborMask.g * 255.0f);

            // 近傍にアウトライン対象オブジェクトが存在する場合（背景ピクセルに外周アウトラインを描画）
            if (neighborInstance > 0 && neighborInstance < 256) {
                int neighborEffect = round(neighborMask.r * 255.0f);
                // 動的CBVロードの前に重力歪曲マスクを即スキップ（複数Plane重複時のGPUストール防止）
                if (neighborEffect == kPostProcessMode_GravityDistortion) {
                    continue;
                }
                CustomEffectParams cParams = gCustomParams[neighborInstance];
                
                // 設定された太さ(param1)が 0 より大きい場合のみ、アウトラインを描画する
                if (cParams.param1 > 0.0f) {
                    float thickness = max(0.5f, cParams.param1); // 繊細な細線(1px以下)から太線まで許容
                    if (dist <= thickness) {
                        float effectAlpha = cParams.color1.a > 0.0f ? cParams.color1.a : 1.0f; // Alpha0の時は強制的に1.0にする
                        float alpha = (1.0f - smoothstep(thickness - 0.5f, thickness + 0.5f, dist)) * effectAlpha;
                        
                        // バンド・デシネ調 (neighborEffect == kPostProcessMode_BandeDessineeOutline) の場合、
                        // 蛍光ネオン感を抑え、印刷インクに調和するトーンにする
                        float3 finalOutlineCol = cParams.color1.rgb;
                        if (neighborEffect == kPostProcessMode_BandeDessineeOutline) {
                            finalOutlineCol = lerp(finalOutlineCol, float3(0.02f, 0.02f, 0.03f), 0.25f);
                        }

                        if (alpha > maxWeight) {
                            maxWeight = alpha;
                            outlineColor = finalOutlineCol;
                        }
                    }
                }
            }
        }
    }

    if (maxWeight > 0.0f) {
        return lerp(color, outlineColor, maxWeight);
    }
    return color;
}

PixelShaderOutput main(VertexShaderOutput input) {
    float32_t4 color = gTexture.Sample(gSampler, input.texcoord);
    
    float32_t2 uv = input.texcoord;
    uint32_t width, height;
    gTexture.GetDimensions(width, height);
    float32_t2 uvStepSize = rcp(float32_t2(width, height));

    // マスク情報の復元（IDバッファは補間による値破損を防ぐため必ず Point サンプリングを使用）
    float32_t4 maskPoint = gMaskTexture.Sample(gSamplerPoint, input.texcoord);
    int customEffect = (gParams.useMask != 0) ? round(maskPoint.r * 255.0f) : 0;
    float customParam = maskPoint.g;
    int pointInstanceID = round(maskPoint.g * 255.0f);
    bool isLocalGravityRipple = (pointInstanceID > 0 && pointInstanceID < 256) &&
                                IsLocalGravityDistortionPlane(customEffect, gCustomParams[pointInstanceID]);
    bool isProtected = (gParams.useMask != 0) && (maskPoint.b > 0.5f) && !isLocalGravityRipple;
    
    PixelShaderOutput output;
    
    // 1. 個別カスタムエフェクトの適用（空間歪曲・局所エフェクトを先に確定）
    // ※ ApplyLocalGravityDistortion 等は gTexture を再サンプリングするため、
    //    外周アウトライン（ApplyMaskBasedOutline）より先に実行してアウトラインの上書き消失を防ぐ。
    if (customEffect != 0) {
        int instanceID = round(customParam * 255.0f);
        CustomEffectParams cParams;
        if (instanceID > 0 && instanceID < 256) {
            cParams = gCustomParams[instanceID];
        } else {
            cParams.color1 = float32_t4(1,1,1,1); cParams.color2 = float32_t4(0,0,0,1);
            cParams.param1 = 0; cParams.param2 = 0; cParams.param3 = 0; cParams.param4 = 0;
        }

        switch (customEffect) {
            case kPostProcessMode_Grayscale:
                color.rgb = ApplyGrayscale(color.rgb);
                break;
            case kPostProcessMode_Sepia:
                color.rgb = ApplySepia(color.rgb);
                break;
            case kPostProcessMode_Vignette:
                color.rgb = ApplyVignette(color.rgb, uv, instanceID > 0 ? cParams.param1 : gParams.vignetteRadius, instanceID > 0 ? cParams.param2 : gParams.vignetteSoftness, instanceID > 0 ? cParams.color1.rgb : gParams.vignetteColor.rgb);
                break;

            case kPostProcessMode_RadialBlur:
                color.rgb = ApplyRadialBlur(color.rgb, uv, gParams.radialBlurCenter, instanceID > 0 ? cParams.param1 : gParams.radialBlurWidth, gParams.radialBlurSamples, gTexture, gSampler);
                break;
            case kPostProcessMode_Dissolve:
                {
                    float32_t dmask = gExtraTexture.Sample(gSampler, uv).r;
                    float32_t3 res = ApplyDissolve(color.rgb, dmask, instanceID > 0 ? cParams.param1 : gParams.dissolveThreshold, instanceID > 0 ? cParams.param2 : gParams.dissolveEdgeRange, instanceID > 0 ? cParams.color1.rgb : gParams.dissolveEdgeColor.rgb);
                    if (res.r < 0) {
                        PixelShaderOutput outColor;
                        outColor.color = float32_t4(instanceID > 0 ? cParams.color2.rgb : gParams.dissolveBackgroundColor.rgb, 1.0f);
                        return outColor;
                    }
                    color.rgb = res;
                }
                break;
            case kPostProcessMode_Noise:
                color.rgb = ApplyNoise(color.rgb, uv, instanceID > 0 ? cParams.param1 : gParams.noiseIntensity, gParams.noiseTime);
                break;
            case kPostProcessMode_HSV:
                color.rgb = ApplyHSV(color.rgb, gParams.hsvHue, gParams.hsvSaturation, gParams.hsvValue);
                break;
            case kPostProcessMode_ToneMapping:
                color.rgb = ApplyToneMapping(color.rgb, instanceID > 0 ? cParams.param1 : gParams.toneMappingExposure);
                break;
            case kPostProcessMode_Fade:
                color.rgb = ApplyFade(color.rgb, instanceID > 0 ? cParams.color1.rgb : gParams.fadeColor.rgb, instanceID > 0 ? cParams.param1 : gParams.fadeIntensity);
                break;
            case kPostProcessMode_Slide:
                color.rgb = ApplySlide(color.rgb, uv, instanceID > 0 ? cParams.color1.rgb : gParams.slideColor.rgb, instanceID > 0 ? cParams.param1 : gParams.slideThreshold);
                break;
            case kPostProcessMode_Glitch: {
                GlitchParams gp;
                gp.intensity = instanceID > 0 ? cParams.param1 : gParams.glitchIntensity;
                gp.time = gParams.glitchTime;
                gp.edgeMaskStrength = gParams.glitchEdgeMaskStrength;
                gp.probability = gParams.glitchProbability;
                gp.blockSizeX = gParams.glitchBlockSizeX;
                gp.blockSizeY = gParams.glitchBlockSizeY;
                gp.offsetBase = gParams.glitchOffsetBase;
                gp.offsetMax = gParams.glitchOffsetMax;
                gp.rgbShiftBase = gParams.glitchRgbShiftBase;
                gp.rgbShiftMax = gParams.glitchRgbShiftMax;
                gp.scanlineFreq = gParams.glitchScanlineFreq;
                gp.scanlineIntensity = gParams.glitchScanlineIntensity;
                gp.color = gParams.glitchColor;
                color.rgb = ApplyGlitch(color.rgb, uv, gp, gTexture, gSampler, gMaskTexture, instanceID);
                break;
            }
            case kPostProcessMode_Pixelation:
                color.rgb = ApplyPixelation(uv, instanceID > 0 ? cParams.param1 : gParams.pixelationSize, float32_t2(width, height), gTexture, gSampler);
                break;
            case kPostProcessMode_Pointillism:
                color.rgb = ApplyPointillism(uv, instanceID > 0 ? cParams.param1 : gParams.pointillismStrokeSize, gParams.pointillismColorSteps, gTexture, gSampler);
                break;
            case kPostProcessMode_Posterization:
                color.rgb = ApplyPosterization(color.rgb, instanceID > 0 ? cParams.param1 : gParams.posterizationSteps);
                break;
            case kPostProcessMode_NightVision:
                color.rgb = ApplyNightVision(color.rgb, uv, gParams.nightVisionTime, instanceID > 0 ? cParams.param1 : gParams.nightVisionIntensity);
                break;
            case kPostProcessMode_Kaleidoscope:
                color.rgb = ApplyKaleidoscope(uv, instanceID > 0 ? cParams.param1 : gParams.kaleidoscopeSegments, gTexture, gSampler);
                break;
            case kPostProcessMode_ChromaticAberration:
                color.rgb = ApplyChromaticAberration(uv, instanceID > 0 ? cParams.param1 : gParams.chromaticAberrationIntensity, gTexture, gSampler);
                break;
            case kPostProcessMode_DisplacementMap:
                color.rgb = ApplyDisplacementMap(uv, gParams.displacementMapTime, instanceID > 0 ? cParams.param1 : gParams.displacementMapIntensity, instanceID > 0 ? cParams.param2 : 0.05f, gTexture, gSampler);
                break;
            case kPostProcessMode_DirectionalBlur:
                color.rgb = ApplyDirectionalBlur(uv, gParams.directionalBlurDirection, instanceID > 0 ? cParams.param1 : gParams.directionalBlurStrength, gParams.directionalBlurSamples, gTexture, gSampler);
                break;
            case kPostProcessMode_Halftone:
                color.rgb = ApplyHalftone(color.rgb, uv, float32_t2(width, height), instanceID > 0 ? cParams.param1 : gParams.halftoneScale, gParams.halftoneAngle, gParams.halftoneBlend);
                break;
            case kPostProcessMode_DepthOfField:
                color.rgb = ApplyDepthOfField(color.rgb, uv, gExtraTexture, gSamplerPoint, gSampler, gParams.projectionInverse, instanceID > 0 ? cParams.param1 : gParams.dofFocusDistance, gParams.dofFocusRange, gParams.dofBlurSize, gParams.dofSamples, float32_t2(width, height), gTexture);
                break;
            case kPostProcessMode_GravityDistortion:
                if (instanceID > 0 && cParams.param3 > 0.0f) {
                    color.rgb = ApplyLocalGravityDistortion(color.rgb, uv, cParams.color1.xy, cParams.param2, cParams.param1, cParams.color1.z, cParams.color1.w, cParams.param4, cParams.param3, gTexture, gSampler);
                } else {
                    color.rgb = ApplyGravityDistortion(uv, gParams.gravityDistortionCenter, gParams.gravityDistortionRadius, instanceID > 0 ? cParams.param1 : gParams.gravityDistortionIntensity, gParams.gravityDistortionWaveWidth, gParams.gravityDistortionChromaticRatio, gParams.gravityDistortionTime, gTexture, gSampler);
                }
                break;
        }
    }

    // 1.5. 全画面でのマスクベースのアウトラインエッジ検出
    // 局所重力歪曲等の個別エフェクト適用後に合成することで、背景歪曲と自機/ターゲットの外周アウトラインを両立する。
    if (gParams.useMask != 0) {
        color.rgb = ApplyMaskBasedOutline(color.rgb, uv, uvStepSize, gMaskTexture, gSamplerPoint);
    }
    
    // 2. グローバルポストプロセスループ
    for (int32_t i = 0; i < gParams.effectCount; ++i) {
        int32_t mode = gParams.effects[i / 4][i % 4];

        // 一線級エンジン基準: 自機保護フラグ(isProtected)がある場合、
        // 視認性を損なう画面破壊系・ボケ系・歪み系エフェクトのみを選択的にスキップし、
        // トーンマッピングやカラーグレーディングなどの色調・露出調整は自機にも適用して白浮きを防ぐ
        if (isProtected && IsDistortionOrBlurEffect(mode)) {
            continue;
        }

        switch (mode) {
            case kPostProcessMode_Grayscale:
                color.rgb = ApplyGrayscale(color.rgb);
                break;
            
            case kPostProcessMode_Sepia:
                color.rgb = ApplySepia(color.rgb);
                break;
            
            case kPostProcessMode_Vignette:
                color.rgb = ApplyVignette(color.rgb, uv, gParams.vignetteRadius, gParams.vignetteSoftness, gParams.vignetteColor.rgb);
                break;

            case kPostProcessMode_Noise:
                color.rgb = ApplyNoise(color.rgb, uv, gParams.noiseIntensity, gParams.noiseTime);
                break;

            case kPostProcessMode_HSV:
                color.rgb = ApplyHSV(color.rgb, gParams.hsvHue, gParams.hsvSaturation, gParams.hsvValue);
                break;

            case kPostProcessMode_ToneMapping:
                color.rgb = ApplyToneMapping(color.rgb, gParams.toneMappingExposure);
                break;

            case kPostProcessMode_Fade:
                color.rgb = ApplyFade(color.rgb, gParams.fadeColor.rgb, gParams.fadeIntensity);
                break;

            case kPostProcessMode_Slide:
                color.rgb = ApplySlide(color.rgb, uv, gParams.slideColor.rgb, gParams.slideThreshold);
                break;

            case kPostProcessMode_Dissolve:
                {
                    float32_t mask = gExtraTexture.Sample(gSampler, uv).r;
                    float32_t3 res = ApplyDissolve(color.rgb, mask, gParams.dissolveThreshold, gParams.dissolveEdgeRange, gParams.dissolveEdgeColor.rgb);
                    if (res.r < 0) return (PixelShaderOutput)gParams.dissolveBackgroundColor;
                    color.rgb = res;
                }
                break;

            case kPostProcessMode_DepthBasedOutline:
                color.rgb = ApplyDepthBasedOutline(color.rgb, uv, uvStepSize, gParams.projectionInverse, gParams.outlineIntensity, gExtraTexture, gSamplerPoint);
                break;

            case kPostProcessMode_RadialBlur:
                color.rgb = ApplyRadialBlur(color.rgb, uv, gParams.radialBlurCenter, gParams.radialBlurWidth, gParams.radialBlurSamples, gTexture, gSampler);
                break;

            case kPostProcessMode_Glitch: {
                GlitchParams gp;
                gp.intensity = gParams.glitchIntensity;
                gp.time = gParams.glitchTime;
                gp.edgeMaskStrength = gParams.glitchEdgeMaskStrength;
                gp.probability = gParams.glitchProbability;
                gp.blockSizeX = gParams.glitchBlockSizeX;
                gp.blockSizeY = gParams.glitchBlockSizeY;
                gp.offsetBase = gParams.glitchOffsetBase;
                gp.offsetMax = gParams.glitchOffsetMax;
                gp.rgbShiftBase = gParams.glitchRgbShiftBase;
                gp.rgbShiftMax = gParams.glitchRgbShiftMax;
                gp.scanlineFreq = gParams.glitchScanlineFreq;
                gp.scanlineIntensity = gParams.glitchScanlineIntensity;
                gp.color = gParams.glitchColor;
                color.rgb = ApplyGlitch(color.rgb, uv, gp, gTexture, gSampler, gMaskTexture, 0);
                break;
            }
                
            case kPostProcessMode_LuminanceBasedOutline:
                color.rgb = ApplyLuminanceBasedOutline(color.rgb, uv, uvStepSize, gParams.luminanceOutlineThreshold, gParams.luminanceOutlineColor, gTexture, gSampler);
                break;
                
            case kPostProcessMode_Pixelation:
                color.rgb = ApplyPixelation(uv, gParams.pixelationSize, float32_t2(width, height), gTexture, gSampler);
                break;
                
            case kPostProcessMode_Pointillism:
                color.rgb = ApplyPointillism(uv, gParams.pointillismStrokeSize, gParams.pointillismColorSteps, gTexture, gSampler);
                break;
                
            case kPostProcessMode_Posterization:
                color.rgb = ApplyPosterization(color.rgb, gParams.posterizationSteps);
                break;
                
            case kPostProcessMode_NightVision:
                color.rgb = ApplyNightVision(color.rgb, uv, gParams.nightVisionTime, gParams.nightVisionIntensity);
                break;
                
            case kPostProcessMode_Kaleidoscope:
                color.rgb = ApplyKaleidoscope(uv, gParams.kaleidoscopeSegments, gTexture, gSampler);
                break;
                
            case kPostProcessMode_ChromaticAberration:
                color.rgb = ApplyChromaticAberration(uv, gParams.chromaticAberrationIntensity, gTexture, gSampler);
                break;
                
            case kPostProcessMode_DisplacementMap:
                color.rgb = ApplyDisplacementMap(uv, gParams.displacementMapTime, gParams.displacementMapIntensity, 0.05f, gTexture, gSampler);
                break;

            case kPostProcessMode_DirectionalBlur:
                color.rgb = ApplyDirectionalBlur(uv, gParams.directionalBlurDirection, gParams.directionalBlurStrength, gParams.directionalBlurSamples, gTexture, gSampler);
                break;
                
            case kPostProcessMode_Halftone:
                color.rgb = ApplyHalftone(color.rgb, uv, float32_t2(width, height), gParams.halftoneScale, gParams.halftoneAngle, gParams.halftoneBlend);
                break;
                
            case kPostProcessMode_DepthOfField:
                color.rgb = ApplyDepthOfField(color.rgb, uv, gExtraTexture, gSamplerPoint, gSampler, gParams.projectionInverse, gParams.dofFocusDistance, gParams.dofFocusRange, gParams.dofBlurSize, gParams.dofSamples, float32_t2(width, height), gTexture);
                break;
                
            case kPostProcessMode_GravityDistortion:
                color.rgb = ApplyGravityDistortion(uv, gParams.gravityDistortionCenter, gParams.gravityDistortionRadius, gParams.gravityDistortionIntensity, gParams.gravityDistortionWaveWidth, gParams.gravityDistortionChromaticRatio, gParams.gravityDistortionTime, gTexture, gSampler);
                break;

            case kPostProcessMode_BlackHoleSupernova:
                color.rgb = ApplyBlackHoleSupernova(
                    uv, 
                    gParams.blackHoleSupernovaCenter, 
                    gParams.blackHoleRadius, 
                    gParams.blackHolePullIntensity,
                    gParams.supernovaRadius, 
                    gParams.supernovaIntensity, 
                    gParams.supernovaChromaticRatio, 
                    gParams.supernovaFlashIntensity, 
                    gTexture, 
                    gSampler
                );
                break;

            case kPostProcessMode_BandeDessineeOutline:
                color.rgb = ApplyBandeDessineeOutline(
                    color.rgb, uv, uvStepSize,
                    gParams.projectionInverse, gParams.bdIntensity,
                    gParams.bdDepthWeight, gParams.bdNormalWeight,
                    gParams.bdFadeStart, gParams.bdFadeEnd, gParams.bdInkColor.rgb,
                    gExtraTexture, gNormalTexture, gMaskTexture, gSamplerPoint
                );
                break;

            case kPostProcessMode_LightningCataclysm:
                color.rgb = ApplyLightningCataclysm(
                    uv,
                    gParams.lightningCataclysmCenter,
                    gParams.lightningEmpWaveRadius,
                    gParams.lightningEmpWaveIntensity,
                    gParams.lightningArcIntensity,
                    gParams.lightningPlasmaFlashIntensity,
                    gParams.lightningElectricChromatic,
                    gParams.lightningTime,
                    gParams.lightningFlameColor.rgb,
                    gParams.lightningColor.rgb,
                    gTexture,
                    gSampler
                );
                break;
        }
    }

    output.color = color;
    return output;
}
