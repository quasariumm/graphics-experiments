# For all FetchContent
set(BUILD_SHARED_LIBS OFF)

# Common compiler/preprocessor args
function(setup_common_compiler_args target)
	if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
		target_compile_options(${target} PUBLIC -march=native)
		include(CheckCXXCompilerFlag)
		check_cxx_compiler_flag(-Wno-TU-local-entity-exposure HAS_WNO_TU_LOCAL)
		if (HAS_WNO_TU_LOCAL)
			add_compile_options(-Wno-TU-local-entity-exposure)
		endif ()
		add_compile_options(-Wno-unknown-attributes)
	else ()
		target_compile_options(${target} PUBLIC /arch:AVX2)
	endif ()
	target_compile_definitions(${target} PUBLIC _SILENCE_CXX23_DENORM_DEPRECATION_WARNING)
	target_compile_definitions(${target} PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
	target_compile_features(${target} PUBLIC cxx_std_23)

	if (USE_IMPORT_STD)
		set_target_properties(${target} PROPERTIES CXX_MODULE_STD ON)
	endif()
endfunction()