export module dx_ssr.rendering.dx_renderer;
import std;
import dx_wrapper.core.dx_device;
import dx_wrapper.core.camera;
import dx_wrapper.resources.dx_const_buffer;
import dx_wrapper.rendering.dx_rootsignature;
import dx_wrapper.rendering.dx_pipelinestate;
import dx_wrapper.gltf.model;
import dx_wrapper.gltf.material;
import dx_wrapper.resources.dx_render_texture;
import dx_wrapper.rendering.dx_descriptor_heap;
import dx_wrapper.resources.dx_texture;

export class DxSsrRenderer
{
public:

	explicit DxSsrRenderer(DxDevice* device);

	void AddModel(const std::filesystem::path& path);

	void Render();

	void DrawDebugWindow();

	Camera& GetCamera() { return m_camera; }

private:

	struct CameraConstBuffer
	{
		Camera::ShaderCamera m_shaderCamera;
		glm::vec4			 m_padding[10];
	};
	static_assert(sizeof(CameraConstBuffer) % 256 == 0, "Camera const buffer is not 256-byte aligned");

	struct ShaderTransform
	{
		glm::mat4 m_worldMatrix;
		glm::mat4 m_normalMatrix;
	};

	struct ShaderMaterial
	{
		float m_alphaCutoff;

		glm::vec3 m_emissiveFactor;
		glm::vec4 m_baseColorFactor;

		float m_metallicFactor;
		float m_roughnessFactor;
		float m_normalScale;
		float m_occlusionStrength;

		int m_texIndices[8];

		std::uint32_t m_flags;
		std::uint32_t m_padding[3];
	};
	static void CompileShaderMaterial(const GltfMaterial& gltfMaterial, ShaderMaterial& shaderMaterial);

	enum class SsrTracingMode
	{
		Linear = 0,
		HiZ
	};

	enum class SsrThicknessStrategy
	{
		Constant = 0
	};

	struct SsrConstants
	{
		SsrTracingMode		 m_tracingMode;
		SsrThicknessStrategy m_thicknessStrategy;
		glm::uvec2			 m_padding;
	};
	static_assert(sizeof(SsrConstants) % sizeof(glm::uvec4) == 0);
	SsrConstants m_ssrConstants{};

	void InitGBufferPipeline();
	void InitHiZPipeline();
	void InitLightingPipeline();
	void InitSsrPipeline();

	void UpdateHeapDescriptors();

	DxDevice* m_device;
	Camera	  m_camera;

	// R32G32B32A32Float -> Position (RGB) + MetalRough (A: 16-bit rough, 16-bit metal)
	DxRenderTexture m_gBuffer1;
	// R8G8B8A8Unorm -> Albedo (RGB Srgb) + AO (A)
	DxRenderTexture m_gBuffer2;
	// R16G16Float -> Normal
	DxRenderTexture m_gBuffer3;
	// R11G11B10Float -> Emissive
	DxRenderTexture m_gBuffer4;

	// HDR radiance texture
	DxRenderTexture m_radianceTexture;

	DxConstBuffer<CameraConstBuffer> m_cameraConstBuffer;

	// G-buffer pass
	DxRootSignature m_gBufferRootSig;
	DxPipelineState m_gBufferPipeline;

	DxDescriptorHeap m_gBuffersHeap;

	// Hi-Z pass
	DxRootSignature m_hiZRootSig;
	DxPipelineState m_hiZPipeline;

	DxTexture m_hiZBuffer;
	// Holds an SRV to the depth target and UAVs to all Hi-Z mips
	DxDescriptorHeap m_hiZHeap;

	// Lighting pass
	DxRootSignature m_renderRootSig;
	DxPipelineState m_renderPipeline;

	// SSR + Tonemap pass
	DxRootSignature	 m_ssrRootSig;
	DxPipelineState	 m_ssrPipeline;
	DxDescriptorHeap m_ssrHeap;

	std::vector<GltfModel<>> m_models;
};
