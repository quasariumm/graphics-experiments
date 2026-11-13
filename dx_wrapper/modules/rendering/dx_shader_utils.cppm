module;

export module dx_wrapper.rendering.dx_shader_utils;
import std;
import dx_wrapper.core.dx_common;
import dx_wrapper.external.slang;

export struct EntrypointReference
{
	std::filesystem::path m_path{};
	std::string			  m_entryPoint{};
};

export struct SlangGlobalSession
{
	SlangGlobalSession();

	Slang::ComPtr<slang::IGlobalSession> m_globalSession;
	Slang::ComPtr<slang::ISession>		 m_compileSession;
	Slang::ComPtr<slang::ISession>		 m_compileLibSession;
};

export SlangGlobalSession slang_global_session{};

/** A class for compiling a Slang shader */
export class Shader final
{

public:

	Shader() = default;
	explicit Shader(const std::filesystem::path& path);

	struct CompileData
	{
		/** A list of preprocessor defines in the format {name, value} both as strings */
		std::vector<std::pair<std::string, std::string>> m_preprocessorDefines;
		/** A list of extra directories to search for shaders */
		std::vector<std::filesystem::path> m_extraIncludeDirs;
	};

	/**
	 * @brief Compiles the shader given a
	 * @param name The name of the shader endpoint to build
	 * @param additionalOptions Optionally some extra info for compiling. By default the following is defined:
	 *	- SUPPORTS_BINDLESS: When the GPU supports it
	 */
	std::optional<WidePointer<std::byte>> AddEntryPoint(const std::string& name, const CompileData& additionalOptions = {});

	void RemoveEntryPoint(const std::string& name);

	std::optional<WidePointer<std::byte>> AddLibrary(const std::vector<std::string>& entryPoints,
													 const CompileData&				 options = {});

	void RemoveLibrary(const std::vector<std::string>& entryPoints);

	/** Gets the blob data from an endpoint */
	WidePointer<std::byte> GetEntryPointBytecode(const std::string& name);

	/**
	 * @brief Reloads the given shader endpoint loaded in this shader.
	 * @attention You do need to recompile the pipeline yourself if the source changed
	 * @param name The shader endpoint to hot reload
	 * @returns Whether the compiled blob changed
	 */
	bool HotReload(const std::string& name);

private:

	std::optional<Slang::ComPtr<slang::IBlob>> Compile(const Slang::ComPtr<slang::ISession>& session,
													   const std::string&					 entryPoint);

	std::optional<Slang::ComPtr<slang::IBlob>> CompileLibrary(const Slang::ComPtr<slang::ISession>& session,
															  const std::string&					key);

	// Cache save
	void SaveCache(slang::IModule* module, const Slang::ComPtr<slang::IBlob>& compiledData,
				   const std::string& entryPoint) const;

	// Cache check
	bool ShouldRecompile(const std::string& entryPoint) const;

	struct EndpointData
	{
		Slang::ComPtr<slang::ISession> m_compileSession;
		Slang::ComPtr<slang::IBlob>	   m_compiledData;
	};

	std::filesystem::path m_shaderPath;

	std::unordered_map<std::string, EndpointData> m_endpoints;

	bool m_isLib = false;
};
