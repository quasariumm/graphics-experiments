// Shader inspired by the mip shader from Vroom (closed-source engine)

import shader_resources;

Texture2D<float> DepthTexture : register(t0);

struct Constants
{
    uint2 m_pyramidResolution;
    uint m_pyramidMips;
    uint m_padding;
};
ConstantBuffer<Constants> Constants32C : register(b0);

groupshared float2 GS_depth[256];

float LoadDepthOrFar(uint2 p, uint2 size)
{
    return all(p < size) ? DepthTexture[p] : 1.0;
}

// Each pyramid mip 0 texel covers exactly 2x2 depth pixels (no stretching).
// Texels past the depth buffer edge are padding and get far depth (1.0).
float2 MinMax2x2(uint2 t, uint2 size)
{
    float2 d = float2(1.0, 0.0);
    [unroll] for (uint y = 0; y < 2; ++y)
    [unroll] for (uint x = 0; x < 2; ++x)
    {
        float z = LoadDepthOrFar(2u * t + uint2(x, y), size);
        d = float2(min(d.x, z), max(d.y, z));
    }
    return d;
}

float2 CalculateNewSample(float2 old, float2 sampleX, float2 sampleY, float2 sampleXY)
{
    return float2(
        min(min(min(old.x, sampleX.x), sampleY.x), sampleXY.x),
        max(max(max(old.y, sampleX.y), sampleY.y), sampleXY.y)
    );
}

[shader("compute")]
[numthreads(16, 16, 1)]
void main(uint gIdx : SV_GroupIndex, 
          uint2 gtId : SV_GroupThreadID,
          uint2 tId : SV_DispatchThreadID
)
{
    uint2 depthBufferSize;
    DepthTexture.GetDimensions(depthBufferSize.x, depthBufferSize.y);

    let Mip0 = GetDescriptor<RWTexture2D<float2>>(1);

    float2 newSample;

    // Mip level 0 and 1
    {
        uint2 texCoord = 2u * tId;
        float2 sample0 = MinMax2x2(texCoord, depthBufferSize);
        float2 sampleX = MinMax2x2(texCoord + uint2(1, 0), depthBufferSize);
        float2 sampleY = MinMax2x2(texCoord + uint2(0, 1), depthBufferSize);
        float2 sampleXY = MinMax2x2(texCoord + uint2(1, 1), depthBufferSize);

        Mip0[texCoord] = sample0;
        Mip0[texCoord + uint2(1, 0)] = sampleX;
        Mip0[texCoord + uint2(0, 1)] = sampleY;
        Mip0[texCoord + uint2(1, 1)] = sampleXY;

        newSample = CalculateNewSample(sample0, sampleX, sampleY, sampleXY);

        if (Constants32C.m_pyramidMips > 1)
        {
            let Mip1 = GetDescriptor<RWTexture2D<float2>>(2);
            Mip1[tId] = newSample;
        }

        GS_depth[gIdx] = newSample;
    }

    if (Constants32C.m_pyramidMips <= 2)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 2

    let Mip2 = GetDescriptor<RWTexture2D<float2>>(3);

    // 0x11 ==> 0b00010001, check if x and y are even
    if ((gIdx & 0x11) == 0)
    {
        Mip2[tId >> 1] = GS_depth[gIdx] = CalculateNewSample(newSample, GS_depth[gIdx + 0x01], GS_depth[gIdx + 0x10], GS_depth[gIdx + 0x11]);
    }

    if (Constants32C.m_pyramidMips == 3)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 3

    let Mip3 = GetDescriptor<RWTexture2D<float2>>(4);

    // 0x33 ==> 0b00110011, check if x and y are multiples of 4
    if ((gIdx & 0x33) == 0)
    {
        Mip3[tId >> 2] = GS_depth[gIdx] = CalculateNewSample(newSample, GS_depth[gIdx + 0x02], GS_depth[gIdx + 0x20], GS_depth[gIdx + 0x22]);
    }

    if (Constants32C.m_pyramidMips == 4)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 4

    let Mip4 = GetDescriptor<RWTexture2D<float2>>(5);

    // 0x77 ==> 0b01110111, check if x and y are multiples of 8
    if ((gIdx & 0x77) == 0)
    {
        Mip4[tId >> 3] = GS_depth[gIdx] = CalculateNewSample(newSample, GS_depth[gIdx + 0x04], GS_depth[gIdx + 0x40], GS_depth[gIdx + 0x44]);
    }

    if (Constants32C.m_pyramidMips == 5)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 5

    let Mip5 = GetDescriptor<RWTexture2D<float2>>(6);

    // Check if x and y are multiples of 16
    if (gIdx == 0) 
    {
        Mip5[tId >> 4] = CalculateNewSample(newSample, GS_depth[gIdx + 0x08], GS_depth[gIdx + 0x80], GS_depth[gIdx + 0x88]);
    }
}