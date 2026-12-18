module;

#include <limits>

module dx_wrapper.rendering.dx_pipelinestate;
import std;
import dx_wrapper.core.dx_common;
import dx_wrapper.rendering.dx_shader_utils;

template <class... Ts>
struct Overload : Ts...
{
	using Ts::operator()...;
};

D3D12_SHADER_BYTECODE GetBytecode(const WidePointer<std::byte>& blob)
{
	if (!blob)
		return CD3DX12_SHADER_BYTECODE{};
	return CD3DX12_SHADER_BYTECODE{blob.m_data, blob.m_size};
}

DxPipelineState& DxPipelineState::SetVertexShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<GraphicsPipeline>(&m_shaders))
		gp->m_vertexShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = GraphicsPipeline{.m_vertexShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetHullShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<GraphicsPipeline>(&m_shaders))
		gp->m_hullShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = GraphicsPipeline{.m_hullShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetDomainShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<GraphicsPipeline>(&m_shaders))
		gp->m_domainShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = GraphicsPipeline{.m_domainShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetGeometryShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<GraphicsPipeline>(&m_shaders))
		gp->m_geometryShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = GraphicsPipeline{.m_geometryShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetPixelShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<GraphicsPipeline>(&m_shaders))
		gp->m_pixelShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = GraphicsPipeline{.m_pixelShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetComputeShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<ComputePipeline>(&m_shaders))
		gp->m_computeShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = ComputePipeline{.m_computeShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetAmplificationShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<MeshPipeline>(&m_shaders))
		gp->m_amplificationShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = MeshPipeline{.m_amplificationShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetMeshShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<MeshPipeline>(&m_shaders))
		gp->m_meshShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = MeshPipeline{.m_meshShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::SetMeshPixelShader(const std::filesystem::path& path, const std::string& entrypoint)
{
	if (auto* gp = std::get_if<MeshPipeline>(&m_shaders))
		gp->m_pixelShader = EntrypointReference{path, entrypoint};
	else
		m_shaders = MeshPipeline{.m_pixelShader = EntrypointReference{path, entrypoint}};
	return *this;
}

DxPipelineState& DxPipelineState::AddVertexInput(const std::string& semantic, DXGI_FORMAT format, std::uint32_t semanticIndex,
												 std::uint32_t inputSlot, D3D12_INPUT_CLASSIFICATION classification,
												 std::uint32_t instanceStepRate)
{
	m_vertexInputs.emplace_back(semantic, format, semanticIndex, inputSlot, classification, instanceStepRate);
	return *this;
}

DxPipelineState& DxPipelineState::AddRenderTarget(DXGI_FORMAT format)
{
	m_renderTargets.emplace_back(format);
	return *this;
}

DxPipelineState& DxPipelineState::SetDepthRenderTarget(const DXGI_FORMAT format)
{
	m_depthFormat = format;
	return *this;
}

DxPipelineState& DxPipelineState::SetBlending(const bool blend)
{
	m_params.m_blend = blend;
	return *this;
}

DxPipelineState& DxPipelineState::SetCullMode(const D3D12_CULL_MODE mode)
{
	m_params.m_cullMode = mode;
	return *this;
}

DxPipelineState& DxPipelineState::SetDepthTesting(const bool testDepth)
{
	m_params.m_depthTesting = testDepth;
	return *this;
}

DxPipelineState& DxPipelineState::SetDepthWriting(bool writeDepth)
{
	m_params.m_depthWriting = writeDepth;
	return *this;
}

DxPipelineState& DxPipelineState::SetPrimitiveTopology(const D3D12_PRIMITIVE_TOPOLOGY_TYPE type)
{
	m_params.m_primitiveTopology = type;
	return *this;
}

void DxPipelineState::Finalize(DxDevice& device, const DxRootSignature& rootSignature, const std::string& name)
{
	m_device		= &device;
	m_rootSignature = &rootSignature;
	m_name			= name;

	// Create Input Layout
	std::vector<D3D12_INPUT_ELEMENT_DESC> inputLayout;

	for (const VertexInput& vertexInput : m_vertexInputs)
	{
		D3D12_INPUT_ELEMENT_DESC desc = {};

		desc.SemanticName		  = vertexInput.m_semantic.c_str();
		desc.SemanticIndex		  = vertexInput.m_semanticIndex;
		desc.Format				  = vertexInput.m_format;
		desc.InputSlot			  = vertexInput.m_inputSlot;
		desc.AlignedByteOffset	  = D3D12_APPEND_ALIGNED_ELEMENT;
		desc.InputSlotClass		  = vertexInput.m_classification;
		desc.InstanceDataStepRate = vertexInput.m_instanceStepRate;

		inputLayout.push_back(desc);
	}

	m_compiledShaders.clear();

	if (m_pipelineState)
		device.Flush();

	std::visit(Overload{[&](const GraphicsPipeline& shaders)
						{
							// Graphics pipeline (Vertex -> [Hull] -> [Domain] -> [Geometry] -> [Pixel])
							D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
							psoDesc.pRootSignature = *rootSignature;
							psoDesc.InputLayout	   = {inputLayout.data(), static_cast<UINT>(inputLayout.size())};

							// Shaders
							psoDesc.VS = GetShaderBlob(shaders.m_vertexShader);
							psoDesc.HS = GetShaderBlob(shaders.m_hullShader);
							psoDesc.DS = GetShaderBlob(shaders.m_domainShader);
							psoDesc.GS = GetShaderBlob(shaders.m_geometryShader);
							psoDesc.PS = GetShaderBlob(shaders.m_pixelShader);
							// Other
							psoDesc.RasterizerState						  = CD3DX12_RASTERIZER_DESC{D3D12_DEFAULT};
							psoDesc.RasterizerState.CullMode			  = m_params.m_cullMode;
							psoDesc.RasterizerState.FrontCounterClockwise = TRUE;

							psoDesc.BlendState = CD3DX12_BLEND_DESC{D3D12_DEFAULT};
							if (m_params.m_blend)
							{
								psoDesc.BlendState.AlphaToCoverageEnable				 = TRUE;
								psoDesc.BlendState.IndependentBlendEnable				 = FALSE;
								psoDesc.BlendState.RenderTarget[0].BlendEnable			 = TRUE;
								psoDesc.BlendState.RenderTarget[0].SrcBlend				 = D3D12_BLEND_SRC_ALPHA;
								psoDesc.BlendState.RenderTarget[0].DestBlend			 = D3D12_BLEND_INV_SRC_ALPHA;
								psoDesc.BlendState.RenderTarget[0].BlendOp				 = D3D12_BLEND_OP_ADD;
								psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
							}

							psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC{D3D12_DEFAULT};

							if (!m_params.m_depthTesting)
								psoDesc.DepthStencilState.DepthEnable = FALSE;

							psoDesc.SampleMask			  = std::numeric_limits<std::uint32_t>::max();
							psoDesc.PrimitiveTopologyType = m_params.m_primitiveTopology;

							psoDesc.NumRenderTargets = static_cast<UINT>(m_renderTargets.size());
							std::memcpy(&psoDesc.RTVFormats[0],
										m_renderTargets.data(),
										m_renderTargets.size() * sizeof(DXGI_FORMAT));

							psoDesc.DSVFormat		   = m_depthFormat;
							psoDesc.SampleDesc.Count   = 1;
							psoDesc.SampleDesc.Quality = 0;

							CheckHR(device.GetDXDevice()->CreateGraphicsPipelineState(&psoDesc,
																					  GetIID(m_pipelineState),
																					  GetPPV(m_pipelineState)));
						},
						[&](const ComputePipeline& shader)
						{
							D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc{};
							psoDesc.pRootSignature = *rootSignature;
							psoDesc.CS			   = GetShaderBlob(shader.m_computeShader);

							CheckHR(device.GetDXDevice()->CreateComputePipelineState(&psoDesc,
																					 GetIID(m_pipelineState),
																					 GetPPV(m_pipelineState)));
						},
						[&](const MeshPipeline& shaders)
						{
							D3DX12_MESH_SHADER_PIPELINE_STATE_DESC psoDesc{};

							psoDesc.pRootSignature = *rootSignature;

							psoDesc.AS = GetShaderBlob(shaders.m_amplificationShader);
							psoDesc.MS = GetShaderBlob(shaders.m_meshShader);
							psoDesc.PS = GetShaderBlob(shaders.m_pixelShader);

							// Normal graphics stuff
							psoDesc.RasterizerState			 = CD3DX12_RASTERIZER_DESC{D3D12_DEFAULT};
							psoDesc.RasterizerState.CullMode = m_params.m_cullMode;
							psoDesc.RasterizerState.FrontCounterClockwise = TRUE;

							psoDesc.BlendState = CD3DX12_BLEND_DESC{D3D12_DEFAULT};
							if (m_params.m_blend)
							{
								psoDesc.BlendState.AlphaToCoverageEnable				 = TRUE;
								psoDesc.BlendState.IndependentBlendEnable				 = FALSE;
								psoDesc.BlendState.RenderTarget[0].BlendEnable			 = TRUE;
								psoDesc.BlendState.RenderTarget[0].SrcBlend				 = D3D12_BLEND_SRC_ALPHA;
								psoDesc.BlendState.RenderTarget[0].DestBlend			 = D3D12_BLEND_INV_SRC_ALPHA;
								psoDesc.BlendState.RenderTarget[0].BlendOp				 = D3D12_BLEND_OP_ADD;
								psoDesc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
							}

							psoDesc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC{D3D12_DEFAULT};

							if (!m_params.m_depthTesting)
								psoDesc.DepthStencilState.DepthEnable = FALSE;

							psoDesc.SampleMask = std::numeric_limits<std::uint32_t>::max();

							psoDesc.NumRenderTargets = static_cast<UINT>(m_renderTargets.size());
							std::memcpy(&psoDesc.RTVFormats[0],
										m_renderTargets.data(),
										m_renderTargets.size() * sizeof(DXGI_FORMAT));

							psoDesc.DSVFormat		   = m_depthFormat;
							psoDesc.SampleDesc.Count   = 1;
							psoDesc.SampleDesc.Quality = 0;

							auto psoStream = CD3DX12_PIPELINE_STATE_STREAM2(psoDesc);

							D3D12_PIPELINE_STATE_STREAM_DESC streamDesc = {};
							streamDesc.SizeInBytes						= sizeof(psoStream);
							streamDesc.pPipelineStateSubobjectStream	= &psoStream;

							CheckHR(device.GetDXDevice()->CreatePipelineState(&streamDesc,
																			  GetIID(m_pipelineState),
																			  GetPPV(m_pipelineState)));
						}},
			   m_shaders);

	if (!name.empty())
	{
		std::wstring wname = std::filesystem::path{name}.wstring();
		CheckHR(m_pipelineState->SetName(wname.c_str()));
	}
}

bool DxPipelineState::HotReload()
{
	if (!m_device || !m_rootSignature)
		return false;
	bool reloadAny = false;
	for (auto& [shader, entryPoint] : m_compiledShaders)
	{
		if (shader.HotReload(entryPoint))
			reloadAny = true;
	}
	if (reloadAny)
		Finalize(*m_device, *m_rootSignature, m_name);
	return reloadAny;
}

CD3DX12_SHADER_BYTECODE DxPipelineState::GetShaderBlob(const EntrypointReference& shader)
{
	if (shader.m_path.empty())
		return {};
	m_compiledShaders.emplace_back(Shader{shader.m_path}, shader.m_entryPoint);
	auto result = m_compiledShaders.back().first.AddEntryPoint(shader.m_entryPoint);
	if (!result)
		return {};
	return CD3DX12_SHADER_BYTECODE{result->m_data, result->m_size};
}
