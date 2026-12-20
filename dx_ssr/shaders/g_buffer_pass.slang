import shader_resources;
import normal_encode;

struct Vertex
{
    float3 m_position : POSITION;
    float _padding1 : PADDING;
    float2 m_uv0 : UV_PRIM;
    float2 m_uv1 : UV_SEC;
    float3 m_normal : NORMAL;
    float _padding2 : PADDING_TWO;
    float4 m_tangent : TANGENT;
};

struct VsOut
{
    float2 m_uv0 : TEXCOORD0;
    float2 m_uv1 : TEXCOORD1;
    float3 m_worldPos : WORLDPOS;
    float3 m_normal : NORMAL;
    float4 m_tangent : TANGENT;
    float4 m_position : SV_Position;
};

ConstantBuffer<CameraConstBuffer> CameraCB : register(b0);
ConstantBuffer<ShaderTransform> Transform32C : register(b2);

[shader("vertex")]
VsOut vs_main(Vertex v)
{
    VsOut output;

    float4 worldPos = mul(Transform32C.m_worldMatrix, float4(v.m_position, 1.0f));
    output.m_position = mul(CameraCB.m_shaderCamera.m_viewProjectionMatrix, worldPos);
    output.m_worldPos = worldPos.xyz;

    output.m_uv0 = v.m_uv0;
    output.m_uv1 = v.m_uv1;

    output.m_normal = mul(Transform32C.m_normalMatrix, float4(v.m_normal, 0.0f)).xyz;

    output.m_tangent.xyz = mul(Transform32C.m_normalMatrix, float4(v.m_tangent.xyz, 0.0f)).xyz;
    output.m_tangent.w = v.m_tangent.w;

    return output;
}


struct PsOut
{
    float4 m_gBuffer1 : SV_Target0;
    float4 m_gBuffer2 : SV_Target1;
    float2 m_gBuffer3 : SV_Target2;
    float3 m_gBuffer4 : SV_Target3;
};

ConstantBuffer<ShaderMaterial> Material32C : register(b1);
SamplerState SSLinearWrap : register(s0);

[shader("pixel")]
PsOut ps_main(VsOut input)
{
    PsOut output;

    /*
        G-buffer 1 (R32G32B32A32_FLOAT): Position (RGB) + MetalRough (A: 16-bit rough, 16-bit metal)
    */
    output.m_gBuffer1.xyz = input.m_worldPos;
    
    float2 roughMetal = float2(Material32C.m_roughnessFactor, Material32C.m_metallicFactor);
    if (Material32C.m_texIndices2[TEX_ROUGH_METAL] != -1)
    {
        let tex = GetDescriptor<Texture2D<float4>>(Material32C.m_texIndices2[TEX_ROUGH_METAL]);
        roughMetal *= tex.Sample(SSLinearWrap, input.m_uv0).gb;
    }
    output.m_gBuffer1.w = asfloat(packHalf2x16(roughMetal));

    /*
        G-buffer 2 (R8G8B8A8_UNORM): Albedo (RGB sRGB) + AO (A)
    */
    float4 albedo = Material32C.m_baseColorFactor;
    if (Material32C.m_texIndices1[TEX_ALBEDO] != -1)
	{
        let tex = GetDescriptor<Texture2D<float4>>(Material32C.m_texIndices1[TEX_ALBEDO]);
		albedo *= tex.Sample(SSLinearWrap, input.m_uv0);
	}

    if ((Material32C.m_flags & 0x3) == 0x1 && albedo.a < Material32C.m_alphaCutoff)
		discard;

    float occlusion = Material32C.m_occlusionStrength;
    if (Material32C.m_texIndices1[TEX_OCCLUSION] != -1)
	{
		let tex = GetDescriptor<Texture2D<float>>(Material32C.m_texIndices1[TEX_OCCLUSION]);
		occlusion *= tex.Sample(SSLinearWrap, input.m_uv0);
	}

    output.m_gBuffer2.rgb = albedo.rgb;
    output.m_gBuffer2.w = occlusion;

    /*
        G-buffer 3 (R16B16_FLOAT): Normals
    */
    float3 normal = input.m_normal;

    if (Material32C.m_texIndices1[TEX_NORMAL] != -1)
	{
        let tex = GetDescriptor<Texture2D<float3>>(Material32C.m_texIndices1[TEX_NORMAL]);

		float3 vNormal	  = normalize(input.m_normal);
		float3 vTangent	  = normalize(input.m_tangent.xyz);
		float3 vBitangent = cross(vNormal, vTangent) * input.m_tangent.w;

		float3x3 TBN = transpose(float3x3(vTangent, vBitangent, vNormal));

		normal = tex.Sample(SSLinearWrap, input.m_uv0).rgb;
		normal = normal * 2.0f - 1.0f;
		normal *= float3(Material32C.m_normalScale, Material32C.m_normalScale, 1.0f);
		normal = normalize(mul(TBN, normal));
	}

    output.m_gBuffer3 = EncodeNormal(normal);

    /*
        G-buffer 4 (R111G11B10_FLOAT): Emissive
    */
    if (Material32C.m_texIndices1[TEX_EMISSIVE] != -1)
    {
        let tex = GetDescriptor<Texture2D<float3>>(Material32C.m_texIndices1[TEX_EMISSIVE]);
        output.m_gBuffer4 = Material32C.m_emissiveFactor * tex.Sample(SSLinearWrap, input.m_uv0);
    }
    else
    {
        output.m_gBuffer4 = 0.0;
    }


    return output;
}