// https://liamtyler.github.io/posts/octahedral_analysis/

export float2 EncodeNormal(float3 v)
{
    v = v / ( abs( v.x ) + abs( v.y ) + abs( v.z ) );
    float2 oct;
    oct.x = v.x + v.y;
    oct.y = -v.x + v.y;

    if ( v.z > 0 )
        oct.x += 2;
    oct.x = 0.5f * oct.x - 0.5f; // from [-1,3] to [-1, 1]

    return 0.5f * oct + + 0.5f; // from [-1, 1] to [0, 1]
}

export float3 DecodeNormal(float2 oct)
{
    float hemisphere = -1;
    oct.x *= 2; // [0, 2]
    if ( oct.x > 1 )
    {
        hemisphere = 1;
        oct.x -= 1; // [1, 2] -> [0, 1]
    }
    float2 octaPos = 2.0f * oct - 1.0f; // [0, 1] -> [-1, 1]

    float3 v;
    v.x = 0.5f * ( octaPos.x - octaPos.y );
    v.y = 0.5f * ( octaPos.x + octaPos.y );
    v.z = hemisphere * ( 1.0f - abs( v.x ) - abs( v.y ) );
    return normalize( v );
}