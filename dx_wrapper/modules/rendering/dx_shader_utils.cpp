module;

module dx_wrapper.rendering.dx_shader_utils;
import std;
import dx_wrapper.core.dx_common;
import dx_wrapper.core.log;
import dx_wrapper.external.slang;

namespace Filesystem = std::filesystem;

static std::atomic<std::uint32_t> patch_counter{0};

// Default compiler options
#pragma region Compiler Options
static constexpr slang::CompilerOptionEntry default_slang_compiler_flags[] = {
		// Debug information: Maximum on Debug
		slang::CompilerOptionEntry{
				slang::CompilerOptionName::DebugInformation,
#ifndef NDEBUG
				slang::CompilerOptionValue{
						slang::CompilerOptionValueKind::Int, SLANG_DEBUG_INFO_LEVEL_MAXIMAL, 0, nullptr, nullptr}
#else
				slang::CompilerOptionValue{
						slang::CompilerOptionValueKind::Int, SLANG_DEBUG_INFO_LEVEL_NONE, 0, nullptr, nullptr}
#endif
		},
		// Debug info format: PDB (default for DXIL)
		slang::CompilerOptionEntry{
				slang::CompilerOptionName::DebugInformationFormat,
				slang::CompilerOptionValue{
						slang::CompilerOptionValueKind::Int, SLANG_DEBUG_INFO_FORMAT_PDB, 0, nullptr, nullptr}},
		// Optimisation: None for debug, High for release
		slang::CompilerOptionEntry{
				slang::CompilerOptionName::Optimization,
#ifndef NDEBUG
				slang::CompilerOptionValue{
						slang::CompilerOptionValueKind::Int, SLANG_OPTIMIZATION_LEVEL_NONE, 0, nullptr, nullptr}
#else
				slang::CompilerOptionValue{
						slang::CompilerOptionValueKind::Int, SLANG_OPTIMIZATION_LEVEL_MAXIMAL, 0, nullptr, nullptr}
#endif
		},
		// Force DX12 layout for DX12 and Vulkan for consistency in buffer layout
		slang::CompilerOptionEntry{slang::CompilerOptionName::ForceDXLayout,
								   slang::CompilerOptionValue{slang::CompilerOptionValueKind::Int, 1, 0, nullptr, nullptr}}};
#pragma endregion

static void DiagnoseIfNecessary(const Slang::ComPtr<slang::IBlob>& diagnosticsBlob, const std::string& location)
{
	if (diagnosticsBlob)
	{
		Log::Error("Slang diagnostics error when {}:", location);
		Log::Error("{}", static_cast<const char*>(diagnosticsBlob->getBufferPointer()));
	}
}

static Slang::ComPtr<slang::ISession> CreateSession(const Shader::CompileData& compileData, bool isLib = false)
{
	auto& [globalSession, _1, _2]	   = slang_global_session;
	const auto& [defines, includeDirs] = compileData;

	// Set the target desc
	slang::TargetDesc targetDesc{};
	targetDesc.format = SLANG_DXIL;

	if (isLib)
		targetDesc.flags = SLANG_TARGET_FLAG_GENERATE_WHOLE_PROGRAM;

	// Get the device's highest shader model and put it in the format 'sm_*_*'
	const std::string sm = isLib ? "lib_6_6" : "sm_6_6";
	targetDesc.profile	 = globalSession->findProfile(sm.c_str());

	// Start the session desc here to piece it together bit by bit
	slang::SessionDesc sessionDesc{};
	sessionDesc.defaultMatrixLayoutMode = SLANG_MATRIX_LAYOUT_COLUMN_MAJOR;

	sessionDesc.targets		= &targetDesc;
	sessionDesc.targetCount = 1;

	sessionDesc.compilerOptionEntries	 = default_slang_compiler_flags;
	sessionDesc.compilerOptionEntryCount = std::extent_v<decltype(default_slang_compiler_flags)>;

	// C++ IS GREAT. I CAN FINALLY HAVE MY array.map(|| ...).collect::<Vec<_>>() from Rust
	const auto preprocessorMacroDescs =
			defines |
			std::views::transform([](const auto& define)
								  { return slang::PreprocessorMacroDesc{define.first.c_str(), define.second.c_str()}; }) |
			std::ranges::to<std::vector>();

	sessionDesc.preprocessorMacros	   = preprocessorMacroDescs.data();
	sessionDesc.preprocessorMacroCount = preprocessorMacroDescs.size();

	// Input the include dirs
	// Is there no other way to do this? path -> string -> const char* feels a bit wasteful
	auto includeStrings =
			includeDirs | std::views::transform([](auto const& p) { return p.string(); }) | std::ranges::to<std::vector>();

	const auto includeCStrings =
			includeStrings | std::views::transform([](auto const& s) { return s.c_str(); }) | std::ranges::to<std::vector>();

	sessionDesc.searchPaths		= includeCStrings.data();
	sessionDesc.searchPathCount = includeCStrings.size();

	// Create the compilation session
	Slang::ComPtr<slang::ISession> session;
	globalSession->createSession(sessionDesc, session.writeRef());

	return session;
}

SlangGlobalSession::SlangGlobalSession()
{
	slang::createGlobalSession(m_globalSession.writeRef());

	static const auto compile_data = Shader::CompileData{
		.m_extraIncludeDirs = {DX_WRAPPER_PATH"../common/shaders"}
	};

	m_compileSession	= CreateSession(compile_data);
	m_compileLibSession = CreateSession(compile_data, true);
}


Shader::Shader(const std::filesystem::path& path) { m_shaderPath = path; }

std::optional<WidePointer<std::byte>> Shader::AddEntryPoint(const std::string& name, const CompileData& additionalOptions)
{
	// Get the additional data
	const auto& [defines, includeDirs] = additionalOptions;

	// Get the global sessions
	auto& [globalSession, commonSession, _] = slang_global_session;

	// Choose a session based on given additionalOptions
	const auto session = (defines.empty() && includeDirs.empty()) ? commonSession : CreateSession(additionalOptions);

	// Compile the shader code
	const auto result = Compile(session, name);
	if (!result)
		return std::nullopt;

	const auto compiledBlob = *result;

	// Sore in the endpoint array
	m_endpoints.insert_or_assign(name, EndpointData{session, compiledBlob});
	return WidePointer<std::byte>{compiledBlob->getBufferPointer(), compiledBlob->getBufferSize()};
}

void Shader::RemoveEntryPoint(const std::string& name)
{
	if (m_endpoints.contains(name))
		m_endpoints.erase(name);
}

std::optional<WidePointer<std::byte>> Shader::AddLibrary(const std::vector<std::string>& entryPoints,
														 const CompileData&				 options)
{
	// Cache/hot-reload key must cover the entry set, or changing the set serves a stale .bin
	std::string key = "lib";
	for (const auto& e : entryPoints)
		key += ':' + e;

	auto& [globalSession, _, libSession] = slang_global_session;
	const auto& [defines, includeDirs]	 = options;

	const auto session = (defines.empty() && includeDirs.empty()) ? libSession : CreateSession(options, true);

	const auto result = CompileLibrary(session, key);
	if (!result)
		return std::nullopt;

	m_endpoints.insert_or_assign(key, EndpointData{session, *result});
	return WidePointer<std::byte>{(*result)->getBufferPointer(), (*result)->getBufferSize()};
}

void Shader::RemoveLibrary(const std::vector<std::string>& entryPoints)
{
	std::string key = "lib";
	for (const auto& e : entryPoints)
		key += ':' + e;

	if (m_endpoints.contains(key))
		m_endpoints.erase(key);
}

WidePointer<std::byte> Shader::GetEntryPointBytecode(const std::string& name)
{
	if (!m_endpoints.contains(name))
		return nullptr;
	const auto& data = m_endpoints[name].m_compiledData;
	if (!data)
		return nullptr;
	return {data->getBufferPointer(), data->getBufferSize()};
}

bool Shader::HotReload(const std::string& name)
{
	if (!m_endpoints.contains(name))
		return false;

	if (!ShouldRecompile(name))
		return false;

	auto& [session, data] = m_endpoints[name];
	// Recompile
	const auto result = m_isLib ? CompileLibrary(session, name) : Compile(session, name);
	if (!result)
		return false;

	// Save result in the endpoint data
	data = *result;
	return true;
}

std::optional<Slang::ComPtr<slang::IBlob>> Shader::Compile(const Slang::ComPtr<slang::ISession>& session,
														   const std::string&					 entryPoint)
{
	m_isLib = false;
	if (!ShouldRecompile(entryPoint))
	{
		auto& entryPointBlob = m_endpoints.try_emplace(entryPoint).first->second.m_compiledData;
		if (entryPointBlob)
		{
			// Dependencies are up to date. No work needs to be done
			return entryPointBlob;
		}
		// Load in the raw binary from the bin file
		const auto identifier = m_shaderPath.string() + entryPoint;
		const auto hash		  = Fnv1A64(identifier);

		const auto path = m_shaderPath.parent_path() / "out" / (std::to_string(hash) + ".bin");

		const auto			fileData = ReadFileBinary(path);
		const Slang::ComPtr compiledBlob{slang_createBlob(fileData.data(), fileData.size())};
		entryPointBlob = compiledBlob;
		return compiledBlob;
	}

	// Load the module
	Slang::ComPtr<slang::IModule> module = nullptr;
	if (m_endpoints.contains(entryPoint))
	{
		// Suffix with _patch{N} to invalidate internal caches
		// Unique name => guaranteed cache miss; source is read from disk by us
		const auto		  data = ReadFileBinary(m_shaderPath);
		const std::string source{data.begin(), data.end()};

		Slang::ComPtr<slang::IBlob> diagnosticsBlob;

		const auto rev		  = ++patch_counter;
		const auto uniqueName = std::format("{}_patch{}", m_shaderPath.string(), rev);
		const auto uniquePath =
				(m_shaderPath.parent_path() /
				 std::format("{}_patch{}{}", m_shaderPath.stem().string(), rev, m_shaderPath.extension().string()))
						.string();

		module = session->loadModuleFromSourceString(uniqueName.c_str(),
													 uniquePath.c_str(),
													 source.c_str(),
													 diagnosticsBlob.writeRef());
		DiagnoseIfNecessary(diagnosticsBlob, "loading module (hotreload)");
	}
	else
	{
		const auto					moduleName = m_shaderPath.string();
		Slang::ComPtr<slang::IBlob> diagnosticsBlob;
		module = session->loadModule(moduleName.c_str(), diagnosticsBlob.writeRef());
		DiagnoseIfNecessary(diagnosticsBlob, "loading module");
	}

	// Early out
	if (!module)
		return std::nullopt;

	// Get the entry point
	Slang::ComPtr<slang::IEntryPoint> slangEntryPoint;
	{
		if (slang_compat::failed(module->findEntryPointByName(entryPoint.c_str(), slangEntryPoint.writeRef())))
		{
			Log::Error("Could not find endpoint {} in shader file {}", entryPoint, m_shaderPath.filename().string());
			return std::nullopt;
		}
	}

	// Compile the program
	slang::IComponentType* const components[2] = {module, slangEntryPoint.get()};

	Slang::ComPtr<slang::IComponentType> composedProgram;
	{
		Slang::ComPtr<slang::IBlob> diagnosticsBlob;
		const SlangResult			result = session->createCompositeComponentType(components,
																		   std::extent_v<decltype(components)>,
																		   composedProgram.writeRef(),
																		   diagnosticsBlob.writeRef());
		DiagnoseIfNecessary(diagnosticsBlob, "composing program");
		if (slang_compat::failed(result))
			return std::nullopt;
	}

	auto GetStageName = [](SlangStage stage) -> std::string
	{
		switch (stage)
		{
		case SLANG_STAGE_NONE:
			return "SLANG_STAGE_NONE";
		case SLANG_STAGE_VERTEX:
			return "SLANG_STAGE_VERTEX";
		case SLANG_STAGE_HULL:
			return "SLANG_STAGE_HULL";
		case SLANG_STAGE_DOMAIN:
			return "SLANG_STAGE_DOMAIN";
		case SLANG_STAGE_GEOMETRY:
			return "SLANG_STAGE_GEOMETRY";
		case SLANG_STAGE_FRAGMENT:
			return "SLANG_STAGE_FRAGMENT";
		case SLANG_STAGE_COMPUTE:
			return "SLANG_STAGE_COMPUTE";
		case SLANG_STAGE_RAY_GENERATION:
			return "SLANG_STAGE_RAY_GENERATION";
		case SLANG_STAGE_INTERSECTION:
			return "SLANG_STAGE_INTERSECTION";
		case SLANG_STAGE_ANY_HIT:
			return "SLANG_STAGE_ANY_HIT";
		case SLANG_STAGE_CLOSEST_HIT:
			return "SLANG_STAGE_CLOSEST_HIT";
		case SLANG_STAGE_MISS:
			return "SLANG_STAGE_MISS";
		case SLANG_STAGE_CALLABLE:
			return "SLANG_STAGE_CALLABLE";
		case SLANG_STAGE_MESH:
			return "SLANG_STAGE_MESH";
		case SLANG_STAGE_AMPLIFICATION:
			return "SLANG_STAGE_AMPLIFICATION";
		case SLANG_STAGE_DISPATCH:
			return "SLANG_STAGE_DISPATCH";
		case SLANG_STAGE_NODE:
			return "SLANG_STAGE_NODE";
		case SLANG_STAGE_COUNT:
			return "SLANG_STAGE_COUNT";
		}
		return "INVALID";
	};

	Log::Info("Compiled entry point {} in {} (Stage: {})",
			  composedProgram->getLayout()->getEntryPointByIndex(0)->getName(),
			  m_shaderPath.filename().string(),
			  GetStageName(composedProgram->getLayout()->getEntryPointByIndex(0)->getStage()));

	// Link the program
	Slang::ComPtr<slang::IComponentType> linkedProgram;
	{
		Slang::ComPtr<slang::IBlob> diagnosticsBlob;
		const SlangResult			result = composedProgram->link(linkedProgram.writeRef(), diagnosticsBlob.writeRef());
		DiagnoseIfNecessary(diagnosticsBlob, "linking program");
		if (slang_compat::failed(result))
			return std::nullopt;
	}

	// Get the compiled blob associated with the program
	Slang::ComPtr<slang::IBlob> compiledBlob;
	{
		Slang::ComPtr<slang::IBlob> diagnosticsBlob;
		const SlangResult			result = linkedProgram->getEntryPointCode(0, // entryPointIndex
																	  0, // targetIndex
																	  compiledBlob.writeRef(),
																	  diagnosticsBlob.writeRef());
		DiagnoseIfNecessary(diagnosticsBlob, "getting compiled data");
		if (slang_compat::failed(result))
			return std::nullopt;
	}

	// Save the result to disk
	SaveCache(module, compiledBlob, entryPoint);

	return compiledBlob;
}

std::optional<Slang::ComPtr<slang::IBlob>> Shader::CompileLibrary(const Slang::ComPtr<slang::ISession>& session,
																  const std::string&					key)
{
	m_isLib = true;

	if (!ShouldRecompile(key))
	{
		auto& entryPointBlob = m_endpoints.try_emplace(key).first->second.m_compiledData;
		if (entryPointBlob)
		{
			// Dependencies are up to date. No work needs to be done
			return entryPointBlob;
		}
		// Load in the raw binary from the bin file
		const auto identifier = m_shaderPath.string() + key;
		const auto hash		  = Fnv1A64(identifier);

		const auto path = m_shaderPath.parent_path() / "out" / (std::to_string(hash) + ".bin");

		const auto			fileData = ReadFileBinary(path);
		const Slang::ComPtr compiledBlob{slang_createBlob(fileData.data(), fileData.size())};
		entryPointBlob = compiledBlob;
		return compiledBlob;
	}

	// Load the module
	Slang::ComPtr<slang::IModule> module = nullptr;
	if (m_endpoints.contains(key))
	{
		// Suffix with _patch{N} to invalidate internal caches
		// Unique name => guaranteed cache miss; source is read from disk by us
		const auto		  data = ReadFileBinary(m_shaderPath);
		const std::string source{data.begin(), data.end()};

		Slang::ComPtr<slang::IBlob> diagnosticsBlob;

		const auto rev		  = ++patch_counter;
		const auto uniqueName = std::format("{}_patch{}", m_shaderPath.string(), rev);
		const auto uniquePath =
				(m_shaderPath.parent_path() /
				 std::format("{}_patch{}{}", m_shaderPath.stem().string(), rev, m_shaderPath.extension().string()))
						.string();

		module = session->loadModuleFromSourceString(uniqueName.c_str(),
													 uniquePath.c_str(),
													 source.c_str(),
													 diagnosticsBlob.writeRef());
		DiagnoseIfNecessary(diagnosticsBlob, "loading module (hotreload)");
	}
	else
	{
		const auto					moduleName = m_shaderPath.string();
		Slang::ComPtr<slang::IBlob> diagnosticsBlob;
		module = session->loadModule(moduleName.c_str(), diagnosticsBlob.writeRef());
		DiagnoseIfNecessary(diagnosticsBlob, "loading module");
	}

	auto entryPoints = SplitStringAll(key, ":");
	entryPoints.erase(entryPoints.begin());

	std::vector<Slang::ComPtr<slang::IEntryPoint>> eps;
	for (const auto& name : entryPoints)
	{
		Slang::ComPtr<slang::IEntryPoint> ep;
		if (slang_compat::failed(module->findEntryPointByName(name.c_str(), ep.writeRef())))
		{
			Log::Error("Could not find entry point {} in {}", name, m_shaderPath.filename().string());
			return std::nullopt;
		}
		eps.push_back(ep);
	}

	std::vector<slang::IComponentType*> components{module};
	for (auto& ep : eps)
		components.push_back(ep.get());

	Slang::ComPtr<slang::IComponentType> composed, linked;
	Slang::ComPtr<slang::IBlob>			 diag;
	auto r = session->createCompositeComponentType(components.data(), components.size(), composed.writeRef(), diag.writeRef());
	DiagnoseIfNecessary(diag, "composing library");
	if (slang_compat::failed(r))
		return std::nullopt;

	r = composed->link(linked.writeRef(), diag.writeRef());
	DiagnoseIfNecessary(diag, "linking library");
	if (slang_compat::failed(r))
		return std::nullopt;

	Slang::ComPtr<slang::IBlob> compiledBlob;
	r = linked->getTargetCode(0, compiledBlob.writeRef(), diag.writeRef()); // whole library
	DiagnoseIfNecessary(diag, "getting library code");
	if (slang_compat::failed(r))
		return std::nullopt;

	SaveCache(module, compiledBlob, key);
	return compiledBlob;
}

void Shader::SaveCache(slang::IModule* module, const Slang::ComPtr<slang::IBlob>& compiledData,
					   const std::string& entryPoint) const
{
	const auto identifier = m_shaderPath.string() + entryPoint;
	const auto hash		  = Fnv1A64(identifier);

	auto path = m_shaderPath.parent_path() / "out" / (std::to_string(hash) + ".bin");

	// Write the cache entry in two parts
	// 1. A .bin file with the shader code
	WriteFileBinary(path, static_cast<const char*>(compiledData->getBufferPointer()), compiledData->getBufferSize());

	// 2. A .deps file with all the dependencies to check
	std::vector<std::string> dependencies;
	dependencies.reserve(module->getDependencyFileCount() + 1);
	dependencies.emplace_back(m_shaderPath.string());
	for (std::int32_t i = 0; i < module->getDependencyFileCount(); ++i)
	{
		std::string dep = module->getDependencyFilePath(i);
		if (dep.contains("_patch"))
			continue;
		if (dep != dependencies.front())
			dependencies.emplace_back(std::move(dep));
	}

	const auto	  depsPath = path.replace_extension(".deps");
	std::ofstream file{depsPath};
	for (const auto& dep : dependencies)
	{
		std::error_code ec;
		auto			ftime = std::filesystem::last_write_time(dep, ec);
		if (ec)
			continue;
		file << dep << ' ' << ftime.time_since_epoch().count() << '\n';
	}
}

bool Shader::ShouldRecompile(const std::string& entryPoint) const
{
	const auto identifier = m_shaderPath.string() + entryPoint;
	const auto hash		  = Fnv1A64(identifier);

	const auto depsPath = m_shaderPath.parent_path() / "out" / (std::to_string(hash) + ".deps");

	// Not cached: it should compile
	if (!std::filesystem::exists(depsPath))
		return true;

	std::ifstream file{depsPath};
	if (!file)
		return false;

	std::string	 path;
	std::int64_t recordedTime = 0;
	while (file >> path >> recordedTime)
	{
		std::error_code ec;
		const auto		ftime = std::filesystem::last_write_time(path, ec);
		if (ec || ftime.time_since_epoch().count() != recordedTime)
			return true;
	}
	return false;
}
