module;

module dx_ssr.rendering.dx_renderer;
import std;
import dx_wrapper.external.directx12;
import dx_wrapper.helpers.dx_format_helpers;
import dx_wrapper.core.camera;
import dx_wrapper.core.dx_common;
import dx_wrapper.external.glm;
import dx_wrapper.resources.dx_resource;
import dx_wrapper.resources.dx_texture;
import dx_ssr.external.imgui;

static constexpr std::uint32_t hi_z_mips			  = 6u;
static constexpr std::uint32_t hi_z_thread_group_size = 16u;

DxSsrRenderer::DxSsrRenderer(DxDevice* device)
	: m_device{device}, m_gBuffer1{*m_device,
								   TextureType::D2,
								   DXGI_FORMAT_R32G32B32A32_FLOAT,
								   static_cast<std::uint32_t>(m_device->GetWidth()),
								   static_cast<std::uint32_t>(m_device->GetHeight()),
								   1,
								   1,
								   true},
	  m_gBuffer2{*m_device,
				 TextureType::D2,
				 DXGI_FORMAT_R8G8B8A8_UNORM,
				 static_cast<std::uint32_t>(m_device->GetWidth()),
				 static_cast<std::uint32_t>(m_device->GetHeight()),
				 1,
				 1,
				 true},
	  m_gBuffer3{*m_device,
				 TextureType::D2,
				 DXGI_FORMAT_R16G16_FLOAT,
				 static_cast<std::uint32_t>(m_device->GetWidth()),
				 static_cast<std::uint32_t>(m_device->GetHeight()),
				 1,
				 1,
				 true},
	  m_gBuffer4{*m_device,
				 TextureType::D2,
				 DXGI_FORMAT_R11G11B10_FLOAT,
				 static_cast<std::uint32_t>(m_device->GetWidth()),
				 static_cast<std::uint32_t>(m_device->GetHeight()),
				 1,
				 1,
				 true},
	  m_radianceTexture{*m_device,
						TextureType::D2,
						DXGI_FORMAT_R11G11B10_FLOAT,
						static_cast<std::uint32_t>(m_device->GetWidth()),
						static_cast<std::uint32_t>(m_device->GetHeight()),
						1,
						1,
						true},
	  m_hiZBuffer{*m_device, TextureType::D2, DXGI_FORMAT_R32G32_FLOAT, 1, 1, 1, hi_z_mips}
{
	// Set names
	CheckHR(m_gBuffer1->SetName(L"G-Buffer 1: Position + MetalRough"));
	CheckHR(m_gBuffer2->SetName(L"G-Buffer 2: Albedo + AO"));
	CheckHR(m_gBuffer3->SetName(L"G-Buffer 3: Normals"));
	CheckHR(m_gBuffer4->SetName(L"G-Buffer 4: Emissive"));
	CheckHR(m_hiZBuffer->SetName(L"Hi-Z Buffer"));

	m_camera = Camera{m_device};
	m_camera.GetTransform().SetPosition(glm::vec3{0, 0, 4});

	m_cameraConstBuffer = DxConstBuffer<CameraConstBuffer>{*m_device, nullptr, ConstBufferType::Static};

	InitGBufferPipeline();
	InitHiZPipeline();
	InitLightingPipeline();
	InitSsrPipeline();
}

void DxSsrRenderer::AddModel(const std::filesystem::path& path) { m_models.emplace_back(*m_device, path); }

void DxSsrRenderer::Render()
{
	/*
	 * Setup
	 */
	m_gBufferPipeline.HotReload();
	m_hiZPipeline.HotReload();
	m_renderPipeline.HotReload();
	m_ssrPipeline.HotReload();

	// Resize G-Buffers if needed
	auto HandleResize = [this](DxRenderTexture& texture, const wchar_t* name)
	{
		if (texture.GetWidth() != m_device->GetWidth() || texture.GetHeight() != m_device->GetHeight())
		{
			texture.ResizeClear(*m_device, m_device->GetWidth(), m_device->GetHeight());
			CheckHR(texture->SetName(name));
			return true;
		}
		return false;
	};
	HandleResize(m_radianceTexture, L"Radiance texture");
	HandleResize(m_gBuffer1, L"G-Buffer 1: Position + MetalRough");
	HandleResize(m_gBuffer2, L"G-Buffer 2: Albedo + AO");
	HandleResize(m_gBuffer3, L"G-Buffer 3: Normals");
	if (HandleResize(m_gBuffer4, L"G-Buffer 4: Emissive"))
	{
		UpdateHeapDescriptors();
	}

	// Resize Hi-Z if needed
	glm::uvec2 hiZResolution = {std::max(1u, std::bit_ceil(static_cast<std::uint32_t>(m_device->GetWidth())) >> 1),
								std::max(1u, std::bit_ceil(static_cast<std::uint32_t>(m_device->GetHeight())) >> 1)};
	if (m_hiZBuffer.GetWidth() != hiZResolution.x || m_hiZBuffer.GetHeight() != hiZResolution.y)
	{
		m_hiZBuffer.ResizeClear(*m_device, hiZResolution.x, hiZResolution.y);
		CheckHR(m_hiZBuffer->SetName(L"Hi-Z Buffer"));

		// Add Hi-Z mip UAVs
		for (std::uint32_t i = 0; i < m_hiZBuffer.GetNumMips(); ++i)
		{
			const auto handle  = m_hiZHeap.GetCpuHandleAt(i + 1);
			const auto uavDesc = CD3DX12_UNORDERED_ACCESS_VIEW_DESC::Tex2D(m_hiZBuffer.GetFormat(), i);
			m_device->GetDXDevice()->CreateUnorderedAccessView(m_hiZBuffer.GetResource(), nullptr, &uavDesc, handle);
		}

		// Update SSR Hi-Z Depth SRV
		{
			const auto handle  = m_ssrHeap.GetCpuHandleAt(5);
			const auto srvDesc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DepthToSrvFormat(m_hiZBuffer.GetFormat()));
			m_device->GetDXDevice()->CreateShaderResourceView(*m_hiZBuffer, &srvDesc, handle);
		}
	}

	auto* commandList = m_device->GetDXDirectComList();

	const auto rtv = m_device->GetRTV();
	const auto dsv = m_device->GetDSV();

	static constexpr float rt_clear_color[4] = {0.0f, 0.0f, 0.0f, 1.0f};
	commandList->ClearRenderTargetView(rtv, rt_clear_color, 0, nullptr);
	commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, nullptr);

	m_gBuffer1.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
	m_gBuffer2.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
	m_gBuffer3.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
	m_gBuffer4.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);

	static constexpr float g_buffer_clear_color[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	commandList->ClearRenderTargetView(m_gBuffer1.GetRtv(), g_buffer_clear_color, 0, nullptr);
	commandList->ClearRenderTargetView(m_gBuffer2.GetRtv(), g_buffer_clear_color, 0, nullptr);
	commandList->ClearRenderTargetView(m_gBuffer3.GetRtv(), g_buffer_clear_color, 0, nullptr);
	commandList->ClearRenderTargetView(m_gBuffer4.GetRtv(), g_buffer_clear_color, 0, nullptr);

	/*
	 * G-buffer pass
	 */
	{
		commandList->SetGraphicsRootSignature(*m_gBufferRootSig);
		commandList->SetPipelineState(*m_gBufferPipeline);

		const D3D12_CPU_DESCRIPTOR_HANDLE render_targets[] = {m_gBuffer1.GetRtv(),
															  m_gBuffer2.GetRtv(),
															  m_gBuffer3.GetRtv(),
															  m_gBuffer4.GetRtv()};

		commandList->OMSetRenderTargets(std::extent_v<decltype(render_targets)>, render_targets, FALSE, &dsv);
		commandList->IASetPrimitiveTopology(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

		m_camera.SetAspectRatio(m_device->GetWidth() / static_cast<float>(m_device->GetHeight()));
		m_camera.UpdateShaderCamera();
		CameraConstBuffer cameraCb = {m_camera.GetShaderCamera(), {glm::vec4{0.f}}};

		m_cameraConstBuffer.Bind(*m_device, std::move(cameraCb), 0);

		for (const auto& model : m_models)
		{
			for (const auto& node : model.GetNodes())
			{
				if (!node->m_mesh)
					continue;

				const auto& mesh = node->m_mesh;
				for (const auto& primitive : mesh->m_primitives)
				{
					primitive.Bind(*m_device, 0);

					const auto& material = primitive.GetMaterial();
					if (material)
					{
						ShaderMaterial shaderMaterial;
						CompileShaderMaterial(*material, shaderMaterial);
						commandList->SetGraphicsRoot32BitConstants(1,
																   sizeof(ShaderMaterial) / sizeof(DWORD32),
																   &shaderMaterial,
																   0);
					}

					ShaderTransform shaderTransform;
					shaderTransform.m_worldMatrix = node->m_transform.GetWorldTransform();
					shaderTransform.m_normalMatrix =
							glm::mat4{glm::mat3{glm::transpose(glm::inverse(shaderTransform.m_worldMatrix))}};
					commandList->SetGraphicsRoot32BitConstants(2,
															   sizeof(ShaderTransform) / sizeof(DWORD32),
															   &shaderTransform,
															   0);

					commandList->DrawIndexedInstanced(primitive.GetIndices().size(), 1, 0, 0, 0);
				}
			}
		}
	}

	/*
	 * Hi-Z pass
	 */

	{
		ID3D12DescriptorHeap* heaps[] = {m_hiZHeap.Heap()};
		commandList->SetDescriptorHeaps(1, heaps);

		commandList->SetComputeRootSignature(*m_hiZRootSig);
		commandList->SetPipelineState(*m_hiZPipeline);

		Transition(commandList,
				   m_device->GetDepthTarget(),
				   D3D12_RESOURCE_STATE_DEPTH_WRITE,
				   D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);

		m_hiZBuffer.Transition(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

		commandList->SetComputeRootDescriptorTable(0, m_hiZHeap.GetFirstGpuHandle());

		struct HiZConstants
		{
			glm::uvec2	  m_pyramidSize;
			std::uint32_t m_pyramidMips;
			std::uint32_t m_padding;
		};
		HiZConstants constants{hiZResolution, m_hiZBuffer.GetNumMips(), 0};
		commandList->SetComputeRoot32BitConstants(1, 4, &constants, 0);

		std::uint32_t dispatchX = std::max(CeilDiv<std::uint32_t>(hiZResolution.x >> 1u, hi_z_thread_group_size), 1u);
		std::uint32_t dispatchY = std::max(CeilDiv<std::uint32_t>(hiZResolution.y >> 1u, hi_z_thread_group_size), 1u);

		commandList->Dispatch(dispatchX, dispatchY, 1);

		m_hiZBuffer.Transition(commandList, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
	}

	/*
	 * Lighting pass
	 */
	{
		m_gBuffer1.Transition(commandList, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
		m_gBuffer2.Transition(commandList, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
		m_gBuffer3.Transition(commandList, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
		m_gBuffer4.Transition(commandList, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);

		m_radianceTexture.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);

		commandList->SetGraphicsRootSignature(*m_renderRootSig);
		commandList->SetPipelineState(*m_renderPipeline);

		const auto lightingRtv = m_radianceTexture.GetRtv();

		commandList->OMSetRenderTargets(1, &lightingRtv, FALSE, nullptr);

		ID3D12DescriptorHeap* heaps[] = {m_gBuffersHeap.Heap()};
		commandList->SetDescriptorHeaps(1, heaps);
		commandList->SetGraphicsRootDescriptorTable(0, m_gBuffersHeap.GetFirstGpuHandle());
		commandList->SetGraphicsRootDescriptorTable(1, m_gBuffersHeap.GetGpuHandleAt(4));
		commandList->SetGraphicsRootConstantBufferView(2, m_cameraConstBuffer.GetResource()->GetGPUVirtualAddress());

		commandList->DrawInstanced(3, 1, 0, 0);
	}

	/*
	 * SSR and tonemapping pass
	 */
	{
		m_radianceTexture.Transition(commandList, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);

		commandList->SetGraphicsRootSignature(*m_ssrRootSig);
		commandList->SetPipelineState(*m_ssrPipeline);

		commandList->OMSetRenderTargets(1, &rtv, TRUE, nullptr);

		ID3D12DescriptorHeap* heaps[] = {m_ssrHeap.Heap()};
		commandList->SetDescriptorHeaps(1, heaps);

		commandList->SetGraphicsRootDescriptorTable(0, m_ssrHeap.GetFirstGpuHandle());
		commandList->SetGraphicsRootConstantBufferView(1, m_cameraConstBuffer.GetResource()->GetGPUVirtualAddress());
		commandList->SetGraphicsRoot32BitConstants(2, sizeof(SsrConstants) / sizeof(DWORD32), &m_ssrConstants, 0);

		commandList->DrawInstanced(3, 1, 0, 0);

		heaps[0] = m_device->GetShaderDescriptorPile().Heap();
		commandList->SetDescriptorHeaps(1, heaps);

		Transition(commandList,
				   m_device->GetDepthTarget(),
				   D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE,
				   D3D12_RESOURCE_STATE_DEPTH_WRITE);
	}
}

void DxSsrRenderer::DrawDebugWindow()
{
	if (ImGui::Begin("Debug views"))
	{
		ImGui::Combo("Tracing Mode", reinterpret_cast<int*>(&m_ssrConstants.m_tracingMode), "Linear\0Hi-Z\0");
		ImGui::Combo("Thickness Strategy", reinterpret_cast<int*>(&m_ssrConstants.m_thicknessStrategy), "Constant");

		ImGui::End();
	}
}

void DxSsrRenderer::CompileShaderMaterial(const GltfMaterial& gltfMaterial, ShaderMaterial& shaderMaterial)
{
	shaderMaterial.m_alphaCutoff	   = gltfMaterial.m_alphaCutoff;
	shaderMaterial.m_emissiveFactor	   = gltfMaterial.m_emissiveFactor;
	shaderMaterial.m_baseColorFactor   = gltfMaterial.m_baseColorFactor;
	shaderMaterial.m_metallicFactor	   = gltfMaterial.m_metallicFactor;
	shaderMaterial.m_roughnessFactor   = gltfMaterial.m_roughnessFactor;
	shaderMaterial.m_normalScale	   = gltfMaterial.m_normalScale;
	shaderMaterial.m_occlusionStrength = gltfMaterial.m_occlusionStrength;

	const auto texIdx = gltfMaterial.GetTextureIndices();
	std::memcpy(&shaderMaterial.m_texIndices, texIdx.data(), 8 * sizeof(std::int32_t));

	shaderMaterial.m_flags = static_cast<std::uint32_t>(gltfMaterial.m_alphaMode);
	shaderMaterial.m_flags |= gltfMaterial.m_doubleSided ? (1 << 3) : 0;
}

void DxSsrRenderer::InitGBufferPipeline()
{
	m_gBufferRootSig = DxRootSignature{};
	m_gBufferRootSig.AddConstantBuffer(0); // ShaderCamera
	m_gBufferRootSig.Add32BitConstants(1, sizeof(ShaderMaterial));
	m_gBufferRootSig.Add32BitConstants(2, sizeof(ShaderTransform));
	m_gBufferRootSig.AddSampler(D3D12_FILTER_MIN_MAG_MIP_LINEAR);
	m_gBufferRootSig.Finalize(*m_device, "G Buffer Root Sig", true);

	m_gBufferPipeline = DxPipelineState{};
	m_gBufferPipeline.SetVertexShader("shaders/g_buffer_pass.slang", "vs_main");
	m_gBufferPipeline.SetPixelShader("shaders/g_buffer_pass.slang", "ps_main");
	m_gBufferPipeline.SetDepthRenderTarget(DXGI_FORMAT_D32_FLOAT);
	m_gBufferPipeline.AddRenderTarget(DXGI_FORMAT_R32G32B32A32_FLOAT);
	m_gBufferPipeline.AddRenderTarget(DXGI_FORMAT_R8G8B8A8_UNORM);
	m_gBufferPipeline.AddRenderTarget(DXGI_FORMAT_R16G16_FLOAT);
	m_gBufferPipeline.AddRenderTarget(DXGI_FORMAT_R11G11B10_FLOAT);

	m_gBufferPipeline.SetCullMode(D3D12_CULL_MODE_BACK);
	m_gBufferPipeline.AddVertexInput("POSITION", DXGI_FORMAT_R32G32B32_FLOAT);
	m_gBufferPipeline.AddVertexInput("PADDING", DXGI_FORMAT_R32_FLOAT);
	m_gBufferPipeline.AddVertexInput("UV_PRIM", DXGI_FORMAT_R32G32_FLOAT);
	m_gBufferPipeline.AddVertexInput("UV_SEC", DXGI_FORMAT_R32G32_FLOAT);
	m_gBufferPipeline.AddVertexInput("NORMAL", DXGI_FORMAT_R32G32B32_FLOAT);
	m_gBufferPipeline.AddVertexInput("PADDING_TWO", DXGI_FORMAT_R32_FLOAT);
	m_gBufferPipeline.AddVertexInput("TANGENT", DXGI_FORMAT_R32G32B32A32_FLOAT);

	m_gBufferPipeline.Finalize(*m_device, m_gBufferRootSig, "G Buffer Pass Pipeline");
}

void DxSsrRenderer::InitHiZPipeline()
{
	m_hiZRootSig = DxRootSignature{};
	m_hiZRootSig.AddDescriptorRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 1);
	m_hiZRootSig.Add32BitConstants(0, sizeof(glm::uvec4));
	m_hiZRootSig.Finalize(*m_device, "Hi-Z Root Sig", true);

	m_hiZPipeline = DxPipelineState{};
	m_hiZPipeline.SetComputeShader("shaders/hi_z.slang");
	m_hiZPipeline.Finalize(*m_device, m_hiZRootSig, "Hi-Z Pipeline");

	// Heap

	m_hiZHeap = DxDescriptorHeap{m_device->GetDXDevice(), hi_z_mips + 1};
	CheckHR(m_hiZHeap.Heap()->SetName(L"Depth SRV + Hi-Z mip UAV Heap"));

	// Add depth SRV
	{
		const auto handle = m_hiZHeap.GetFirstCpuHandle();
		const auto srvDesc =
				CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DepthToSrvFormat(m_device->GetDepthTarget()->GetDesc().Format));
		m_device->GetDXDevice()->CreateShaderResourceView(m_device->GetDepthTarget(), &srvDesc, handle);
	}

	// Add Hi-Z mip UAVs
	for (std::uint32_t i = 0; i < m_hiZBuffer.GetNumMips(); ++i)
	{
		const auto handle  = m_hiZHeap.GetCpuHandleAt(i + 1);
		const auto uavDesc = CD3DX12_UNORDERED_ACCESS_VIEW_DESC::Tex2D(m_hiZBuffer.GetFormat(), i);
		m_device->GetDXDevice()->CreateUnorderedAccessView(m_hiZBuffer.GetResource(), nullptr, &uavDesc, handle);
	}
}

void DxSsrRenderer::InitLightingPipeline()
{
	m_renderRootSig = DxRootSignature{};
	// G buffers
	m_renderRootSig.AddDescriptorRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 4);
	// Depth buffer
	m_renderRootSig.AddDescriptorRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 1);
	// Camera CB
	m_renderRootSig.AddConstantBuffer(0);
	m_renderRootSig.AddSampler(D3D12_FILTER_MIN_MAG_MIP_LINEAR);
	m_renderRootSig.AddSampler(D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	m_renderRootSig.Finalize(*m_device, "Lighting Pass Root Sig");

	m_renderPipeline = DxPipelineState{};
	m_renderPipeline.SetVertexShader("shaders/lighting_pass.slang", "vs_main");
	m_renderPipeline.SetPixelShader("shaders/lighting_pass.slang", "ps_main");
	m_renderPipeline.AddRenderTarget(DXGI_FORMAT_R11G11B10_FLOAT);
	m_renderPipeline.SetCullMode(D3D12_CULL_MODE_NONE);
	m_renderPipeline.SetDepthTesting(false);
	m_renderPipeline.SetDepthWriting(false);
	m_renderPipeline.Finalize(*m_device, m_renderRootSig, "Lighting Pass Pipeline");

	// Heap

	m_gBuffersHeap = DxDescriptorHeap{m_device->GetDXDevice(), 5uz};
	CheckHR(m_gBuffersHeap.Heap()->SetName(L"G-Buffer + Depth SRV Heap"));

	const DxRenderTexture* gBuffers[] = {&m_gBuffer1, &m_gBuffer2, &m_gBuffer3, &m_gBuffer4};
	for (const auto& [i, gBuffer] : std::views::enumerate(gBuffers))
	{
		const auto handle  = m_gBuffersHeap.GetCpuHandleAt(i);
		const auto srvDesc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(gBuffer->GetFormat());
		m_device->GetDXDevice()->CreateShaderResourceView(gBuffer->GetResource(), &srvDesc, handle);
	}

	{
		const auto handle = m_gBuffersHeap.GetCpuHandleAt(4);
		const auto srvDesc =
				CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DepthToSrvFormat(m_device->GetDepthTarget()->GetDesc().Format));
		m_device->GetDXDevice()->CreateShaderResourceView(m_device->GetDepthTarget(), &srvDesc, handle);
	}
}

void DxSsrRenderer::InitSsrPipeline()
{
	m_ssrRootSig = DxRootSignature{};
	m_ssrRootSig.AddDescriptorRange(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 0, 6);
	m_ssrRootSig.AddConstantBuffer(0);
	m_ssrRootSig.Add32BitConstants(1, sizeof(SsrConstants));
	m_ssrRootSig.AddSampler(D3D12_FILTER_MIN_MAG_MIP_LINEAR);
	m_ssrRootSig.AddSampler(D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
	m_ssrRootSig.Finalize(*m_device, "SSR + Tonemapping Pass Root Sig");

	m_ssrPipeline = DxPipelineState{};
	m_ssrPipeline.SetVertexShader("shaders/ssr.slang", "vs_main");
	m_ssrPipeline.SetPixelShader("shaders/ssr.slang", "ps_main");
	m_ssrPipeline.AddRenderTarget(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
	m_ssrPipeline.SetCullMode(D3D12_CULL_MODE_NONE);
	m_ssrPipeline.SetDepthTesting(false);
	m_ssrPipeline.SetDepthWriting(false);
	m_ssrPipeline.Finalize(*m_device, m_ssrRootSig, "SSR + Tonemapping Pass Pipeline");

	// Heap

	// 5 SRV
	m_ssrHeap = DxDescriptorHeap{m_device->GetDXDevice(), 6uz};
	CheckHR(m_ssrHeap.Heap()->SetName(L"SSR Heap"));

	// G buffers
	const DxRenderTexture* gBuffers[] = {&m_gBuffer1, &m_gBuffer2, &m_gBuffer3};
	for (const auto& [i, gBuffer] : std::views::enumerate(gBuffers))
	{
		const auto handle  = m_ssrHeap.GetCpuHandleAt(i);
		const auto srvDesc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(gBuffer->GetFormat());
		m_device->GetDXDevice()->CreateShaderResourceView(gBuffer->GetResource(), &srvDesc, handle);
	}

	// Radiance SRV
	{
		const auto handle  = m_ssrHeap.GetCpuHandleAt(3);
		const auto srvDesc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(m_radianceTexture.GetFormat());
		m_device->GetDXDevice()->CreateShaderResourceView(*m_radianceTexture, &srvDesc, handle);
	}

	// Depth SRV
	{
		const auto handle = m_ssrHeap.GetCpuHandleAt(4);
		const auto srvDesc =
				CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DepthToSrvFormat(m_device->GetDepthTarget()->GetDesc().Format));
		m_device->GetDXDevice()->CreateShaderResourceView(m_device->GetDepthTarget(), &srvDesc, handle);
	}

	// Hi-Z Depth SRV
	{
		const auto handle  = m_ssrHeap.GetCpuHandleAt(5);
		const auto srvDesc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DepthToSrvFormat(m_hiZBuffer.GetFormat()));
		m_device->GetDXDevice()->CreateShaderResourceView(*m_hiZBuffer, &srvDesc, handle);
	}
}

void DxSsrRenderer::UpdateHeapDescriptors()
{
	// Update depth SRV
	{
		const auto handle  = m_hiZHeap.GetFirstCpuHandle();
		const auto handle2 = m_gBuffersHeap.GetCpuHandleAt(4);
		const auto handle3 = m_ssrHeap.GetCpuHandleAt(4);
		const auto srvDesc =
				CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(DepthToSrvFormat(m_device->GetDepthTarget()->GetDesc().Format));
		m_device->GetDXDevice()->CreateShaderResourceView(m_device->GetDepthTarget(), &srvDesc, handle);
		m_device->GetDXDevice()->CreateShaderResourceView(m_device->GetDepthTarget(), &srvDesc, handle2);
		m_device->GetDXDevice()->CreateShaderResourceView(m_device->GetDepthTarget(), &srvDesc, handle3);
	}

	// Update G-Buffer SRVs
	const DxRenderTexture* gBuffers[] = {&m_gBuffer1, &m_gBuffer2, &m_gBuffer3, &m_gBuffer4};
	for (const auto& [i, gBuffer] : std::views::enumerate(gBuffers))
	{
		const auto handle  = m_gBuffersHeap.GetCpuHandleAt(i);
		const auto srvDesc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(gBuffer->GetFormat());
		m_device->GetDXDevice()->CreateShaderResourceView(gBuffer->GetResource(), &srvDesc, handle);

		if (i < 3)
		{
			const auto handle2 = m_ssrHeap.GetCpuHandleAt(i);
			m_device->GetDXDevice()->CreateShaderResourceView(gBuffer->GetResource(), &srvDesc, handle2);
		}
	}

	// Update radiance texture SRV
	{
		const auto handle  = m_ssrHeap.GetCpuHandleAt(3);
		const auto srvDesc = CD3DX12_SHADER_RESOURCE_VIEW_DESC::Tex2D(m_radianceTexture.GetFormat());
		m_device->GetDXDevice()->CreateShaderResourceView(*m_radianceTexture, &srvDesc, handle);
	}
}
