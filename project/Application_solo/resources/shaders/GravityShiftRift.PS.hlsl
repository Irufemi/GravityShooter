/**
 * @file GravityShiftRift.PS.hlsl
 * @brief アプリケーション固有：グラビティ・シフト回避時の不定形局所重力裂け目ポストプロセスシェーダー
 * @details エンジンの汎用カスタムポストプロセスフック (PostProcessManager::SubmitCustomPass) から実行される。
 *          オブジェクトIDマスク (gMaskTexture) を一切書き換えず読み取り専用で参照し、
 *          自機等の保護対象ピクセルをバイパスして背景のみに空間歪曲・プリズム色収差・シアン光彩を適用する。
 */

#include "PostProcessParameters.hlsli"
#include "Fullscreen.hlsli"
#include "PostProcess.hlsli"

struct GravityShiftRiftParams {
    float32_t4 centerProgressSeed; // xy: centerUV, z: progress, w: seed
    float32_t4 params;             // x: intensity, y: maxRadiusUV, z: angleRad, w: chromaticRatio
};

ConstantBuffer<GravityShiftRiftParams> gRift : register(b6);
SamplerState gSampler : register(s0);
SamplerState gSamplerPoint : register(s1);

PixelShaderOutput main(VertexShaderOutput input) {
    PixelShaderOutput output;
    float32_t2 uv = input.texcoord;
    float32_t4 color = gTexture.Sample(gSampler, uv);

    // 強度・半径がゼロなら即バイパス
    if (gRift.params.x <= 0.0001f || gRift.params.y <= 0.0001f) {
        output.color = color;
        return output;
    }

    // 自機等の保護対象ピクセルは歪曲から完全に除外（シルエット・アウトラインを1pxも欠損させない）
    float32_t4 maskPoint = gMaskTexture.Sample(gSamplerPoint, uv);
    int maskEffect = round(maskPoint.r * 255.0f);
    bool isProtected = (maskPoint.b > 0.5f) && (maskEffect != kPostProcessMode_GravityDistortion);
    if (isProtected) {
        output.color = color;
        return output;
    }

    uint32_t texWidth, texHeight;
    gTexture.GetDimensions(texWidth, texHeight);
    float32_t aspect = float32_t(texWidth) / max(float32_t(texHeight), 1.0f);

    GravityRippleResult ripple = EvaluateLocalGravityRift(
        uv,
        gRift.centerProgressSeed.xy,
        aspect,
        gRift.params.y,
        gRift.params.x,
        gRift.centerProgressSeed.z,
        gRift.centerProgressSeed.w,
        gRift.params.w,
        gRift.params.z);

    if (ripple.isActive) {
        float32_t3 shiftedColor = SampleWithRGBShift(gTexture, gSampler, uv + ripple.uvOffset, ripple.chromaticOffset);
        color.rgb = shiftedColor + ripple.prismGlow;
    }

    output.color = color;
    return output;
}
