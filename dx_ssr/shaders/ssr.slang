// SSR computation
import shader_resources;
import pbr;
import normal_encode;
import tonemap;

enum SsrTracingMode
{
    Linear,
    HiZ
};

void CalculateReflectionVector(
    float2 uv,
    float3 worldPos,
    float3 worldNormal,
    float4x4 viewMat,
    float4x4 projMat,
    Texture2D<float> depthTexture,
    SamplerState ssPointClamp,

    out float3 outPos,
    out float3 outWr,
    out float  outMaxDistance
)
{
    float depth = depthTexture.SampleLevel(ssPointClamp, uv, 0.0);
    float3 posClipSpace = float3(
        2.0 * uv.x - 1.0,
        -1.0 * (2.0 * uv.y - 1.0),
        depth
    );

    float3 normalViewSpace = mul(viewMat, float4(worldNormal, 0.0)).xyz;
    float3 positionViewSpace = mul(viewMat, float4(worldPos, 1.0)).xyz;

    float3 woView = normalize(positionViewSpace);
    float3 wrView = reflect(woView, normalViewSpace);

    const float nearZ = 0.1;
    float rayLen = 1000.0;
    if (positionViewSpace.z + rayLen * wrView.z > -nearZ)
        rayLen = max((-nearZ - positionViewSpace.z) / wrView.z, 0.0);
    float3 reflectEndViewSpace = positionViewSpace + rayLen * wrView;

    float4 reflectEndClipSpace = mul(projMat, float4(reflectEndViewSpace, 1.0));
    reflectEndClipSpace /= reflectEndClipSpace.w;

    float3 wrClip = normalize(reflectEndClipSpace.xyz - posClipSpace);

    outPos = float3(
        float2(0.5, -0.5) * posClipSpace.xy + 0.5,
        posClipSpace.z
    );

    outWr = float3(
        float2(0.5, -0.5) * wrClip.xy,
        wrClip.z
    );

    outMaxDistance = outWr.x >= 0.0 ? (1.0 - outPos.x) / outWr.x  : -outPos.x / outWr.x;
    outMaxDistance = min(outMaxDistance, outWr.y < 0.0 ? (-outPos.y / outWr.y) : ((1.0 - outPos.y) / outWr.y));
    outMaxDistance = min(outMaxDistance, outWr.z < 0.0 ? (-outPos.z / outWr.z) : ((1.0 - outPos.z) / outWr.z));
}


static const int   MAX_ITERATION = 100000;
static const float THICKNESS     = 0.2;


float LinearDepth(float d, float4x4 proj)
{
    return proj[2][3] / (d + proj[2][2]);
}

Optional<float3> TraceLinear(
    float3 samplePos,
    float3 wr,
    float maxDistance,
    float4x4 projMat,
    Texture2D<float> depthTex,
    SamplerState ssPointClamp
)
{
    // Determine ray bounds
    float3 reflectEnd = samplePos + wr * maxDistance;
    float3 rayDir = reflectEnd - samplePos;

    // Get depth texture size
    float2 texSize;
    depthTex.GetDimensions(texSize.x, texSize.y);

    // Get screen positions
    int2 sampleScreenPos = (int2)(samplePos.xy * texSize);
    int2 reflectEndScreenPos = (int2)(reflectEnd.xy * texSize);

    float steps = max(abs(rayDir.x * texSize.x), abs(rayDir.y * texSize.y));
    if (steps < 1.0)
        return none;
    
    // Make ray
    rayDir /= steps;
    float3 rayPos = samplePos + rayDir;
    float3 rayStart = rayPos;

    float prevLinearDepth = LinearDepth(samplePos.z, projMat);

    // March through depth buffer
    int hitIndex = -1;
    for(int i = 1; i < (int)steps  && i < MAX_ITERATION; ++i)
    {
        rayPos += rayDir;

        float sceneLinearDepth = LinearDepth(depthTex.SampleLevel(ssPointClamp, rayPos.xy, 0), projMat);
        float rayLinearDepth   = LinearDepth(rayPos.z, projMat);
        
        float diff = rayLinearDepth - sceneLinearDepth;
        if (diff >= 0.0 && diff < THICKNESS + abs(rayLinearDepth - prevLinearDepth))
            return rayPos;

        prevLinearDepth = rayLinearDepth;
    }

    if (hitIndex >= 0)
    {
        // Intersected
        return rayStart + hitIndex * rayDir;
    }
    
    return none;
}


export float3 ComputeSSR(
    SsrTracingMode mode,
    float2 uv,
    float3 albedo,
    float3 worldPos,
    float3 worldNormal,
    float4x4 viewMat,
    float4x4 projMat,
    Texture2D<float> depthTexture,
    Texture2D<float3> radianceTexture,
    SamplerState ssPointClamp,
    SamplerState ssLinearWrap,
)
{
    float3 pos;
    float3 wr;
    float maxDistance;

    CalculateReflectionVector(
        uv,
        worldPos,
        worldNormal,
        viewMat,
        projMat,
        depthTexture,
        ssPointClamp,

        pos,
        wr,
        maxDistance
    );

    Optional<float3> result = none;
    if (mode == SsrTracingMode::Linear)
    {
        result = TraceLinear(
            pos,
            wr,
            maxDistance,
            projMat,
            depthTexture,
            ssPointClamp
        );
    }

    if (!result.hasValue)
        return 0.0;

    return radianceTexture.SampleLevel(ssPointClamp, result.value.xy, 0.0).rgb;
}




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

Texture2D<float3> Radiance : register(t3);
Texture2D<float> Depth : register(t4);

ConstantBuffer<CameraConstBuffer> CameraCB : register(b0);

SamplerState SSLinearWrap : register(s0);
SamplerState SSPointClamp : register(s1);

[shader("pixel")]
float4 ps_main(VsOut input) : SV_Target
{
    // G-buffer samples
    float4 gBufferData1 = GBuffer1.Sample(SSLinearWrap, input.m_uv);
    float4 gBufferData2 = GBuffer2.Sample(SSLinearWrap, input.m_uv);

    float3 position = gBufferData1.xyz;
    float2 roughMetal = unpackHalf2x16ToFloat(asuint(gBufferData1.w));
    float3 albedo = gBufferData2.rgb;

    float3 normal = DecodeNormal(GBuffer3.Sample(SSLinearWrap, input.m_uv));

    // SSR
	float3 ssrRadiance = 0.0;
	if (roughMetal.x < 0.999)
	{
		ssrRadiance = ComputeSSR(
			SsrTracingMode::Linear,
			input.m_uv,
			albedo,
			position,
			normal,
			CameraCB.m_shaderCamera.m_viewMatrix,
			CameraCB.m_shaderCamera.m_projectionMatrix,
			Depth,
			Radiance,
			SSPointClamp,
			SSLinearWrap
		);
	}

	float3 wo = normalize(position - CameraCB.m_shaderCamera.m_cameraPosition);

	float3 F0 = lerp(0.04, albedo, roughMetal.y);
	float  NdotV = saturate(dot(normal, -wo));
	float3 F  = FresnelSchlickRoughness(NdotV, F0, roughMetal.x);
	float  ssrFade = 1.0 - roughMetal.x;

    float3 radiance = Radiance.Sample(SSLinearWrap, input.m_uv);
	radiance += ssrRadiance * F * ssrFade;

    return float4(TonemappingAgX(max(radiance, 0.0)), 1.0);
}