// SSR computation
import shader_resources;
import pbr;
import normal_encode;
import tonemap;

/*
    Vertex Kernel
*/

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


/*
    Texture bindings
*/


// Position (RGB) + MetalRough (A: 16-bit rough, 16-bit metal)
Texture2D<float4> GBuffer1 : register(t0);
// Albedo (RGB Srgb) + AO (A)
Texture2D<float4> GBuffer2 : register(t1);
// Normals
Texture2D<float2> GBuffer3 : register(t2);

Texture2D<float3> Radiance : register(t3);

Texture2D<float>  Depth : register(t4);
Texture2D<float2> DepthHiZ : register(t5); // Min + Max Hi-Z pyramid

ConstantBuffer<CameraConstBuffer> CameraCB : register(b0);

SamplerState SSLinearWrap : register(s0);
SamplerState SSPointClamp : register(s1);


enum SsrTracingMode
{
    Linear,
    HiZ
};

enum ThicknessStrategy
{
    Constant
};

struct Constants
{
    SsrTracingMode    m_tracingMode;
    ThicknessStrategy m_thicknessStrategy;
    uint2 m_padding;
};

ConstantBuffer<Constants> Constants32C : register(b1);



/*
    SSR Setup
*/

void CalculateReflectionVector(
    float2 uv,
    float3 worldPos,
    float3 worldNormal,
    float4x4 viewMat,
    float4x4 projMat,

    out float3 outPos,
    out float3 outWr,
    out float  outMaxDistance
)
{
    float depth = Depth.SampleLevel(SSPointClamp, uv, 0.0);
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


/*
    Linear tracing
*/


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
    float4x4 projMat
)
{
    // Determine ray bounds
    float3 reflectEnd = samplePos + wr * maxDistance;
    float3 rayDir = reflectEnd - samplePos;

    // Get depth texture size
    float2 texSize;
    Depth.GetDimensions(texSize.x, texSize.y);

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

        float sceneLinearDepth = LinearDepth(Depth.SampleLevel(SSPointClamp, rayPos.xy, 0), projMat);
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


/*
    Hi-Z tracing
*/


float2 GetCellCount(int mipLevel)
{
    float3 res;
    DepthHiZ.GetDimensions(mipLevel, res.x, res.y, res.z);
    return res.xy;
}

float2 GetCell(float2 pos, float2 cellCount)
{
    return float2(floor(pos * cellCount));
}

float3 IntersectCellBoundary(float3 rayPos, float3 rayMaxOffset, float2 cell, float2 cellCount, float2 crossStep, float2 crossOffset)
{
	float3 intersection = 0;
	
	float2 index = cell + crossStep;
	float2 boundary = index / cellCount;
	boundary += crossOffset;
	
	float2 delta = boundary - rayPos.xy;
	delta /= rayMaxOffset.xy;
	float t = min(delta.x, delta.y);
	
	intersection = rayPos + rayMaxOffset * t;
	
	return intersection;
}

bool CrossedCellBoundary(float2 oldCellIdx, float2 newCellIdx)
{
    return (oldCellIdx.x != newCellIdx.x) || (oldCellIdx.y != newCellIdx.y);
}

static const float INV_128 = 1.0 / 128.0;
static const float MAX_THICKNESS = 0.001;
static const float MIN_HIT_DISTANCE_PX = 2.0;

Optional<float3> TraceHiZ(
    float3 samplePos,
    float3 wr,
    float maxDistance,
    float4x4 projMat
)
{
    int3 res;
    DepthHiZ.GetDimensions(0, res.x, res.y, res.z);

    int2 screenRes;
    Depth.GetDimensions(screenRes.x, screenRes.y);

    // Screen-space start, kept for hit validation
    float2 startScreenUv = samplePos.xy;

    // Scale sample sizes by Hi-Z resolution
    float2 uvFactor = screenRes / (2.0 * (float2)res.xy);
    samplePos.xy *= uvFactor;
    wr.xy *= uvFactor;


    let maxLevel = res.z - 1;
    float2 texSize = (float2)res.xy;

    let hi_z_epsilon = INV_128 / texSize;

    // Determine step sizes for quad tree
    float2 crossStep = float2(wr.x >= 0.0 ? 1.0 : -1.0, wr.y >= 0.0 ? 1.0 : -1.0);
    float2 crossOffset = crossStep * hi_z_epsilon;
    crossStep = saturate(crossStep);

    // Intiialise ray
    float3 rayPos = samplePos;
    float3 rayMaxOffset = wr * maxDistance;

    float3 rayStart = rayPos;

    float minZ = rayPos.z;
    float maxZ = minZ + rayMaxOffset.z;
    float deltaZ = maxZ - minZ;

    // Determine trace bounds
    int startLevel = 2;
    int stopLevel = 0;

    float2 startCellCount = GetCellCount(startLevel);
    float2 rayCell = GetCell(rayPos.xy, startCellCount);
    
    rayPos = IntersectCellBoundary(
        rayPos,
        rayMaxOffset,
        rayCell,
        startCellCount,
        crossStep,
        64.0 * crossOffset
    );

    // Trace the ray
    int level = startLevel;
    uint iter = 0;
    bool isBackwardRay = wr.z < 0.0;
    float rayDir = isBackwardRay ? -1.0 : 1.0;

    while (level >= stopLevel && rayPos.z * rayDir <= maxZ * rayDir && iter < MAX_ITERATION)
    {
        // TODO: Cache this. EXPENSIVEEEEEE
        float2 cellCount = GetCellCount(level);
        float2 oldCellIdx = GetCell(rayPos.xy, cellCount);

        float cellMinZ = DepthHiZ.SampleLevel( SSPointClamp, (oldCellIdx + 0.5) / cellCount, level ).x;
        float3 tmpRay = ((cellMinZ > rayPos.z) && !isBackwardRay) ? (rayStart + rayMaxOffset * (cellMinZ - minZ) / deltaZ) : rayPos;

        float2 newCellIdx = GetCell(tmpRay.xy, cellCount);

        float thickness = (level == 0) ? (rayPos.z - cellMinZ) : 0.0;
        
        bool crossed = (isBackwardRay && (cellMinZ > rayPos.z)) 
            || (thickness > MAX_THICKNESS) 
            || CrossedCellBoundary(oldCellIdx, newCellIdx);

        // This if statement is made by Claude to fix the Hi-Z scan lines
        // Validate level-0 hit candidates against full-resolution depth.
        // The min-pyramid is conservative: a ray grazing just above a surface is
        // "behind" the cell's min (taken from a closer neighbouring pixel) while still
        // being in front of the actual surface at its own pixel -> false self-hit.
        if (level == 0 && !crossed)
        {
            float2 hitScreenUv = tmpRay.xy / uvFactor;
            float sceneZ = Depth.SampleLevel(SSPointClamp, hitScreenUv, 0.0);

            bool inFrontOfScene = tmpRay.z < sceneZ;
            bool tooCloseToStart = length((hitScreenUv - startScreenUv) * (float2)screenRes) < MIN_HIT_DISTANCE_PX;

            // Reject: step over this cell and keep tracing
            crossed = inFrontOfScene || tooCloseToStart;
        }

        rayPos = crossed ? IntersectCellBoundary(rayStart, rayMaxOffset, oldCellIdx, cellCount, crossStep, crossOffset) : tmpRay;
        level = crossed ? (int)min((float)maxLevel, level + 1.0f) : level - 1;
        
        ++iter;
    }

    if (level < stopLevel)
    {
        // Intersected
        return float3(rayPos.xy / uvFactor, rayPos.z);
    }
    
    return none;
}


/*
    Main computation function and pixel kernel
*/

export float3 ComputeSSR(
    SsrTracingMode mode,
    float2 uv,
    float3 albedo,
    float3 worldPos,
    float3 worldNormal,
    float4x4 viewMat,
    float4x4 projMat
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

        pos,
        wr,
        maxDistance
    );

    Optional<float3> result = none;
    switch (mode)
    {
    case SsrTracingMode::Linear:
        result = TraceLinear(
            pos,
            wr,
            maxDistance,
            projMat
        );
        break;
    case SsrTracingMode::HiZ:
        result = TraceHiZ(
            pos,
            wr,
            maxDistance,
            projMat
        );
        break;
    }

    if (!result.hasValue)
        return 0.0;

    return Radiance.SampleLevel(SSPointClamp, result.value.xy, 0.0).rgb;
}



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
			Constants32C.m_tracingMode,
			input.m_uv,
			albedo,
			position,
			normal,
			CameraCB.m_shaderCamera.m_viewMatrix,
			CameraCB.m_shaderCamera.m_projectionMatrix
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