static const int TEX_ALBEDO    = 0;
static const int TEX_NORMAL    = 1;
static const int TEX_EMISSIVE  = 2;
static const int TEX_OCCLUSION = 3;
// m_texIndices2
static const int TEX_ROUGH_METAL = 0;

[ForceInline] DescriptorHandle<T> GetDescriptor<T: IOpaqueDescriptor>(int index)
{
    return DescriptorHandle<T>(uint2(uint(index), 0u));
}

struct ShaderLight
{
    float3 m_position;
    int m_type;
    float3 m_direction;
    float m_range;
    float3 m_color;
    float m_intensity;
    float m_innerAngle;
    float m_outerAngle;
    uint m_castShadows;

    float m_padding;
};

struct ShaderTransform
{
    float4x4 m_worldMatrix;
    float4x4 m_normalMatrix;
};

struct ShaderMaterial 
{
    float m_alphaCutoff;

	float3 m_emissiveFactor;
	float4 m_baseColorFactor;

	float m_metallicFactor;
	float m_roughnessFactor;
	float m_normalScale;
	float m_occlusionStrength;

    int4 m_texIndices1;
    int4 m_texIndices2;
	
    uint m_flags;
    uint m_debugMode;
    uint2 m_padding;
};

struct ShaderCamera
{
    float4x4 m_viewProjectionMatrix;
    float4x4 m_prevViewProjectionMatrix;
    float4x4 m_invViewProjectionMatrix;
    float4x4 m_viewMatrix;
    float4x4 m_projectionMatrix;
    float3 m_cameraPosition;

    float m_nearPlane;
    float m_farPlane;

    float3 m_prevCameraPosition;
};

struct CameraConstBuffer
{
    ShaderCamera m_shaderCamera;

    float4 m_padding[10];
};