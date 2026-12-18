import dx_wrapper.core;
import dx_wrapper.rendering;

import dx_ssr.rendering.dx_renderer;

struct Demo
{
	explicit Demo(const DxDevice::DebugLayerMode debugLayerMode = DxDevice::DebugLayerMode::Enabled)
		: m_device{1920, 1080, "DX12 Hi-Z SSR", D3D_FEATURE_LEVEL_12_0, debugLayerMode}, m_renderer{&m_device}
	{}

	DxDevice m_device;
	DxSsrRenderer m_renderer;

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
	m_renderer.AddModel("../assets/ABeautifulGame/ABeautifulGame.gltf");

	while (!m_device.ShouldClose())
	{
		m_device.BeginFrame();
		HandleInput();
		m_renderer.Render();
		m_device.EndFrame();
	}
}

void Demo::HandleInput()
{
	m_renderer.GetCamera().HandleInput(m_device);
}
