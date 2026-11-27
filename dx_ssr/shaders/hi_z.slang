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

groupshared float GS_depth[256];

float StretchedMin(uint2 t, uint2 size, uint2 P)
{
    uint2 lo = (t * size) / P;
    uint2 hi = min(((t + 1) * size + P - 1) / P, size) - 1;
    float d = 1.0;
    for (uint y = lo.y; y <= hi.y; ++y)
        for (uint x = lo.x; x <= hi.x; ++x)
            d = min(d, DepthTexture[uint2(x, y)]);
    return d;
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

    let Mip0 = GetDescriptor<RWTexture2D<float>>(1);

    float sample1;

    // Mip level 0 and 1
    {
        uint2 texCoord = 2u * tId;
        float sample0 = StretchedMin(texCoord, depthBufferSize, Constants32C.m_pyramidResolution);
        float sampleX = StretchedMin(texCoord + uint2(1, 0), depthBufferSize, Constants32C.m_pyramidResolution);
        float sampleY = StretchedMin(texCoord + uint2(0, 1), depthBufferSize, Constants32C.m_pyramidResolution);
        float sampleXY = StretchedMin(texCoord + uint2(1, 1), depthBufferSize, Constants32C.m_pyramidResolution);

        Mip0[texCoord] = sample0;
        Mip0[texCoord + uint2(1, 0)] = sampleX;
        Mip0[texCoord + uint2(0, 1)] = sampleY;
        Mip0[texCoord + uint2(1, 1)] = sampleXY;

        sample1 = sample0;
        sample1 = min(sample1, sampleX);
        sample1 = min(sample1, sampleY);
        sample1 = min(sample1, sampleXY);

        if (Constants32C.m_pyramidMips > 1)
        {
            let Mip1 = GetDescriptor<RWTexture2D<float>>(2);
            Mip1[tId] = sample1;
        }

        GS_depth[gIdx] = sample1;
    }

    if (Constants32C.m_pyramidMips <= 2)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 2

    let Mip2 = GetDescriptor<RWTexture2D<float>>(3);

    // 0x11 ==> 0b00010001, check if x and y are even
    if ((gIdx & 0x11) == 0)
    {
        sample1 = min(sample1, GS_depth[gIdx + 0x01]);
        sample1 = min(sample1, GS_depth[gIdx + 0x10]);
        sample1 = min(sample1, GS_depth[gIdx + 0x11]);

        Mip2[tId >> 1] = sample1;

        GS_depth[gIdx] = sample1;
    }

    if (Constants32C.m_pyramidMips == 3)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 3

    let Mip3 = GetDescriptor<RWTexture2D<float>>(4);

    // 0x33 ==> 0b00110011, check if x and y are multiples of 4
    if ((gIdx & 0x33) == 0)
    {
        sample1 = min(sample1, GS_depth[gIdx + 0x02]);
        sample1 = min(sample1, GS_depth[gIdx + 0x20]);
        sample1 = min(sample1, GS_depth[gIdx + 0x22]);

        Mip3[tId >> 2] = sample1;

        GS_depth[gIdx] = sample1;
    }

    if (Constants32C.m_pyramidMips == 4)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 4

    let Mip4 = GetDescriptor<RWTexture2D<float>>(5);

    // 0x77 ==> 0b01110111, check if x and y are multiples of 8
    if ((gIdx & 0x77) == 0)
    {
        sample1 = min(sample1, GS_depth[gIdx + 0x04]);
        sample1 = min(sample1, GS_depth[gIdx + 0x40]);
        sample1 = min(sample1, GS_depth[gIdx + 0x44]);

        Mip4[tId >> 3] = sample1;

        GS_depth[gIdx] = sample1;
    }

    if (Constants32C.m_pyramidMips == 5)
        return;

    GroupMemoryBarrierWithGroupSync();

    // Mip level 5

    let Mip5 = GetDescriptor<RWTexture2D<float>>(6);

    // Check if x and y are multiples of 16
    if (gIdx == 0) 
    {
        sample1 = min(sample1, GS_depth[gIdx + 0x08]);
        sample1 = min(sample1, GS_depth[gIdx + 0x80]);
        sample1 = min(sample1, GS_depth[gIdx + 0x88]);

        Mip5[tId >> 4] = sample1;
    }
}