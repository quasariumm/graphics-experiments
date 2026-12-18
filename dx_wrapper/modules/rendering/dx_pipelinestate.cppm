module;

export module dx_wrapper.rendering.dx_pipelinestate;
import std;
export import dx_wrapper.rendering.dx_rootsignature;
import dx_wrapper.external.directx12;
import dx_wrapper.core.dx_device;
import dx_wrapper.rendering.dx_shader_utils;

namespace Filesystem = std::filesystem;

export class DxPipelineState
{
public:

	DxPipelineState() = default;

	ID3D12PipelineState* operator*() const { return m_pipelineState.Get(); }

	/*
	 * Shader Setters
	 */

	// Geometry pipeline
	DxPipelineState& SetVertexShader(const std::filesystem::path& path, const std::string& entrypoint = "main");
	DxPipelineState& SetHullShader(const std::filesystem::path& path, const std::string& entrypoint = "main");
	DxPipelineState& SetDomainShader(const std::filesystem::path& path, const std::string& entrypoint = "main");
	DxPipelineState& SetGeometryShader(const std::filesystem::path& path, const std::string& entrypoint = "main");
	DxPipelineState& SetPixelShader(const std::filesystem::path& path, const std::string& entrypoint = "main");

	// Compute pipeline
	DxPipelineState& SetComputeShader(const std::filesystem::path& path, const std::string& entrypoint = "main");

	// Mesh pipeline
	DxPipelineState& SetAmplificationShader(const std::filesystem::path& path, const std::string& entrypoint = "main");
	DxPipelineState& SetMeshShader(const std::filesystem::path& path, const std::string& entrypoint = "main");
	DxPipelineState& SetMeshPixelShader(const std::filesystem::path& path, const std::string& entrypoint = "main");

	/*
	 * Input / Output
	 */

	DxPipelineState& AddVertexInput(const std::string& semantic, DXGI_FORMAT format, std::uint32_t semanticIndex = 0,
									std::uint32_t			   inputSlot		= 0,
									D3D12_INPUT_CLASSIFICATION classification	= D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
									std::uint32_t			   instanceStepRate = 0);

	DxPipelineState& AddRenderTarget(DXGI_FORMAT format);
	DxPipelineState& SetDepthRenderTarget(DXGI_FORMAT format);

	/*
	 * Pipeline State
	 */

	DxPipelineState& SetBlending(bool blend);
	DxPipelineState& SetCullMode(D3D12_CULL_MODE mode);
	DxPipelineState& SetDepthTesting(bool testDepth);
	DxPipelineState& SetDepthWriting(bool writeDepth);
	DxPipelineState& SetPrimitiveTopology(D3D12_PRIMITIVE_TOPOLOGY_TYPE type);

	void Finalize(DxDevice& device, const DxRootSignature& rootSignature, const std::string& name = "Unnamed Pipeline");

	bool HotReload();

private:

	CD3DX12_SHADER_BYTECODE GetShaderBlob(const EntrypointReference& shader);

	DxDevice* m_device;
	const DxRootSignature* m_rootSignature;
	std::string m_name;

	struct GraphicsPipeline
	{
		EntrypointReference m_vertexShader;
		EntrypointReference m_domainShader;
		EntrypointReference m_hullShader;
		EntrypointReference m_geometryShader;
		EntrypointReference m_pixelShader;
	};

	struct MeshPipeline
	{
		EntrypointReference m_amplificationShader;
		EntrypointReference m_meshShader;
		EntrypointReference m_pixelShader;
	};

	struct ComputePipeline
	{
		EntrypointReference m_computeShader;
	};

	std::variant<GraphicsPipeline, ComputePipeline, MeshPipeline> m_shaders;

	std::vector<std::pair<Shader, std::string>> m_compiledShaders;

	struct VertexInput
	{
		std::string				   m_semantic;
		DXGI_FORMAT				   m_format;
		std::uint32_t			   m_semanticIndex;
		std::uint32_t			   m_inputSlot;
		D3D12_INPUT_CLASSIFICATION m_classification;
		std::uint32_t			   m_instanceStepRate;
	};
	std::vector<VertexInput> m_vertexInputs{};

	std::vector<DXGI_FORMAT> m_renderTargets{};
	DXGI_FORMAT				 m_depthFormat = DXGI_FORMAT_UNKNOWN;

	struct Params
	{
		bool						  m_blend			  = false;
		D3D12_CULL_MODE				  m_cullMode		  = D3D12_CULL_MODE_BACK;
		bool						  m_depthTesting	  = true;
		bool						  m_depthWriting	  = true;
		D3D12_PRIMITIVE_TOPOLOGY_TYPE m_primitiveTopology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	};
	Params m_params{};

	ComPtr<ID3D12PipelineState> m_pipelineState{};
};
