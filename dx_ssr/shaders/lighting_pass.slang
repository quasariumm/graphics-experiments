import shader_resources;
import pbr;
import tonemap;
import atmosphere;
import normal_encode;

struct VsOut
{
    float4 m_position : SV_Position;
    float2 m_uv : TEXCOORD0;
};

[shader("vertex")]
VsOut vs_main(uint vertexId : SV_VertexID)
{
    VsOut output;
    output.m_uv  = float2((vertexId << 1) & 2, vertexId & 2);
    output.m_position = float4(output.m_uv.x * 2.0 - 1.0, 1.0 - output.m_uv.y * 2.0, 0.0, 1.0);
    return output;
}






// Position (RGB) + MetalRough (A: 16-bit rough, 16-bit metal)
Texture2D<float4> GBuffer1 : register(t0);
// Albedo (RGB Srgb) + AO (A)
Texture2D<float4> GBuffer2 : register(t1);
// Normals
Texture2D<float2> GBuffer3 : register(t2);
// Emissive
Texture2D<float3> GBuffer4 : register(t3);

// Scene depth buffer
Texture2D<float> Depth : register(t4);

SamplerState SSLinearWrap : register(s0);
SamplerState SSPointClamp : register(s1);

ConstantBuffer<CameraConstBuffer> CameraCB : register(b0);

float3 CalculateDirectionalLight(in ShaderLight light, in float3 wo, in float3 normal, in float3 albedo, in float roughness,
								 in float metallic)
{
	const float3 lightColor = light.m_color * light.m_intensity;

	const float3 lightDir = -normalize(light.m_direction);

	float NdotL = dot(normal, lightDir);
	if (NdotL > 0.0)
	{
		float3 brdf = ComputeBRDF(normal, -wo, lightDir, albedo.rgb, roughness, metallic);

		return brdf * NdotL * lightColor;
	}
	return 0.0;
}

float3 ViewDirFromUV(float2 uv)
{
    // z=0.5 is fine for either depth convention, only the direction matters
    float4 clip = float4(uv * float2(2, -2) + float2(-1, 1), 0.5, 1);
    float4 w = mul(CameraCB.m_shaderCamera.m_invViewProjectionMatrix, clip);
    return normalize(w.xyz / w.w - CameraCB.m_shaderCamera.m_cameraPosition);
}

static const float3 UP_VECTOR = float3(0.0, 1.0, 0.0);

[shader("pixel")]
float4 ps_main(VsOut input) : SV_Target {

    // G-buffer samples
    float4 gBufferData1 = GBuffer1.Sample(SSLinearWrap, input.m_uv);
    float4 gBufferData2 = GBuffer2.Sample(SSLinearWrap, input.m_uv);
    float2 gBufferNormal = GBuffer3.Sample(SSLinearWrap, input.m_uv);
    float3 emissive = GBuffer4.Sample(SSLinearWrap, input.m_uv);

	// Get sun sampling parameters
	float3 sunDir = SunDir();
    float3 transmittance;

	// Sky colour
	if (all(gBufferNormal == 0.f))
	{
		float3 viewDir = ViewDirFromUV(input.m_uv);
        float3 sky = IntegrateScattering(
			CameraCB.m_shaderCamera.m_cameraPosition,
			viewDir,
			INFINITY,
			sunDir,
			SUN_RADIANCE,
			transmittance
		);
        return float4(TonemappingAgX(sky), 1.0);
	}

    // Data extraction
    float3 position = gBufferData1.xyz;

    float3 normal = DecodeNormal(gBufferNormal);

    float2 roughMetal = unpackHalf2x16ToFloat(asuint(gBufferData1.w));

    float3 albedo = gBufferData2.rgb;
    float occlusion = gBufferData2.w;

    // Lighting
	float3 wo = normalize(position - CameraCB.m_shaderCamera.m_cameraPosition);

	float3 sunTransmittance = Absorb(IntegrateOpticalDepth(position, sunDir));
    float3 ambient = IntegrateScattering(position, UP_VECTOR, INFINITY, sunDir, SUN_RADIANCE, transmittance);

	float3 radiance = emissive;

	// Sun light
	ShaderLight sunLight;
	sunLight.m_position	   = float3(0.0, 0.0, 0.0);
	sunLight.m_type		   = 1;
	sunLight.m_direction   = -sunDir;
	sunLight.m_range	   = 0.0;
	sunLight.m_color	   = SUN_RADIANCE * sunTransmittance;
	sunLight.m_intensity   = 1.0;
	sunLight.m_innerAngle  = 0.0;
	sunLight.m_outerAngle  = 0.0;
	sunLight.m_castShadows = 0;
	sunLight.m_padding	   = 0.0;

	radiance += CalculateDirectionalLight(sunLight, wo, normal, albedo.rgb, roughMetal.x, roughMetal.y);

	// Combine
	radiance += albedo * (1.0 - roughMetal.y) * ambient * occlusion;

	float3 inscatter = IntegrateScattering(
		CameraCB.m_shaderCamera.m_cameraPosition,
		wo,
		distance(position, CameraCB.m_shaderCamera.m_cameraPosition),
        sunDir,
		SUN_RADIANCE,
		transmittance
	);
    radiance = radiance * transmittance + inscatter;

	return float4(max(radiance, 0.0), 1.0);
}