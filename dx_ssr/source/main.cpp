import dx_wrapper.core;
import dx_wrapper.rendering;

import dx_ssr.rendering.dx_renderer;
import dx_ssr.imgui_renderer;

struct Demo
{
	explicit Demo(const DxDevice::DebugLayerMode debugLayerMode = DxDevice::DebugLayerMode::Enabled)
		: m_device{1920, 1080, "DX12 Hi-Z SSR", D3D_FEATURE_LEVEL_12_0, debugLayerMode}, m_renderer{&m_device},
		  m_imguiRenderer{&m_device}
	{}

	DxDevice	  m_device;
	DxSsrRenderer m_renderer;
	ImGuiRenderer m_imguiRenderer;

	void Run();
	void HandleInput();
};

int main(int argc, char** argv)
{
	Demo demo{DxDevice::GetDebugLayerModeFromArgs(argc, argv)};
	demo.Run();
	return 0;
}

void Demo::Run()
{
	// m_renderer.AddModel("../assets/DamagedHelmet/DamagedHelmet.gltf");
	// m_renderer.AddModel("../assets/Sponza/Sponza.gltf");
	// m_renderer.AddModel("../assets/reflecting_plane.glb");
	m_renderer.AddModel("../assets/ssr_room.glb");

	while (!m_device.ShouldClose())
	{
		m_device.BeginFrame();
		m_imguiRenderer.BeginFrame();
		HandleInput();
		m_renderer.Render();
		m_renderer.DrawDebugWindow();
		m_imguiRenderer.EndFrame();
		m_device.EndFrame();
	}
}

void Demo::HandleInput() { m_renderer.GetCamera().HandleInput(m_device); }
