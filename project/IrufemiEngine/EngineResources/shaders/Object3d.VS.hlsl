#include "Transform.hlsli"
#include "BasePassVertexOutput.hlsli"
#include "Lighting.hlsli"
#include "VertexData.hlsli"

ConstantBuffer<TransformationMatrix> gTransformationMatrix : register(b0);
ConstantBuffer<LightCommonData> gLightCommonData : register(b1);

// struct VertexShaderInput は VertexData.hlsli にて定義

#include "PerFrame.hlsli"

ConstantBuffer<PerFrameData> gPerFrame : register(b2);

VertexShaderOutput main(VertexInput input)
{
	VertexShaderOutput output;
	
	float4 worldPos = mul(input.position, gTransformationMatrix.World);
	float4 viewPos = mul(worldPos, gPerFrame.view);
	output.position = mul(viewPos, gPerFrame.projection);
	output.texcoord = input.texcoord;
	
	
	// 非均一スケールに対応した法線変換（逆転置行列を使用）
	output.normal = normalize(mul(input.normal, (float32_t3x3) gTransformationMatrix.WorldInverseTranspose));
	
	/* PhongReflectionModel */
	output.worldPosition = worldPos.xyz;

	/* Shadow Mapping */
	// ワールド空間の座標をライトの視点・射影行列で変換
	output.shadowPos = mul(worldPos, gLightCommonData.viewProjection);

	output.color = input.color; // 頂点カラーを渡す
	output.customEffect = float32_t4(0, 0, 0, 0);

	return output;
}
