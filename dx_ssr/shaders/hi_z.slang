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

// Each pyramid mip 0 texel covers exactly 2x2 depth pixels (no stretching).
// Texels past the depth buffer edge are padding and get far depth (1.0).
float Min2x2(uint2 t, uint2 size)
{
    float d = 1.0;
    [unroll] for (uint y = 0; y < 2; ++y)
    [unroll] for (uint x = 0; x < 2; ++x)
    {
        uint2 p = 2u * t + uint2(x, y);
        // Out-of-bounds Load returns 0 (= nearest), so guard it explicitly
        if (all(p < size))
            d = min(d, DepthTexture[p]);
    }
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
        float sample0 = Min2x2(texCoord, depthBufferSize);
        float sampleX = Min2x2(texCoord + uint2(1, 0), depthBufferSize);
        float sampleY = Min2x2(texCoord + uint2(0, 1), depthBufferSize);
        float sampleXY = Min2x2(texCoord + uint2(1, 1), depthBufferSize);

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