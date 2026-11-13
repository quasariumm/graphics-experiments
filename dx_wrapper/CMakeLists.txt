cmake_minimum_required(VERSION 3.28)

include(${CMAKE_CURRENT_SOURCE_DIR}/../common/cmake/setup_cxx.cmake)

project(dx_wrapper)

include(${CMAKE_CURRENT_SOURCE_DIR}/../common/cmake/setup_experiment.cmake)
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)

#
# Fetch Repos
#

#===================================
# DirectX Headers
#===================================

CPMAddPackage("gh:microsoft/DirectX-Headers@v1.619.1")

#===================================
# Pix Events
#===================================

# Why only NuGet???!?!?! No GitHub release ;(

CPMAddPackage(
		NAME PixEvents
		VERSION 1.0.240308001
		URL https://www.nuget.org/api/v2/package/WinPixEventRuntime/1.0.240308001
		DOWNLOAD_NAME PixEvents.zip
		DOWNLOAD_ONLY YES
)

if (PixEvents_ADDED)
	add_library(PixEvents SHARED IMPORTED GLOBAL)
	set_target_properties(PixEvents PROPERTIES
			IMPORTED_IMPLIB "${PixEvents_SOURCE_DIR}/bin/x64/WinPixEventRuntime.lib"
			IMPORTED_LOCATION "${PixEvents_SOURCE_DIR}/bin/x64/WinPixEventRuntime.dll"
			INTERFACE_INCLUDE_DIRECTORIES "${PixEvents_SOURCE_DIR}/Include/WinPixEventRuntime"
			INTERFACE_COMPILE_DEFINITIONS "$<$<NOT:$<CONFIG:Release>>:USE_PIX>"
	)
endif ()

#===================================
# DirectX Math (for DirectXTex)
#===================================

CPMAddPackage("gh:microsoft/DirectXMath@apr2025")
add_library(Microsoft::DirectXMath ALIAS DirectXMath)

#===================================
# IMath (for OpenEXR)
#===================================

CPMAddPackage("gh:AcademySoftwareFoundation/Imath@v3.1.12")

#===================================
# OpenEXR
#===================================

CPMAddPackage(
		URI "gh:AcademySoftwareFoundation/openexr@v3.4.10"
		OPTIONS "OPENEXR_BUILD_LIBS ON" "OPENEXR_BUILD_TOOLS OFF" "OPENEXR_BUILD_EXAMPLES OFF"
)

#===================================
# DirectXTex
#===================================

# Fuck you Microsoft
set(CMAKE_SKIP_INSTALL_RULES ON)

CPMAddPackage(
		URI "gh:microsoft/DirectXTex@mar2026"
		OPTIONS "BUILD_TOOLS OFF" "BUILD_SAMPLE OFF" "BUILD_DX11 OFF" "ENABLE_OPENEXR_SUPPORT ON" "BUILD_TESTING OFF"
)

set(directxmath_DIR ${directxmath_BINARY_DIR} CACHE PATH "" FORCE)

set(CMAKE_SKIP_INSTALL_RULES OFF)

#===================================
# Slang
#===================================
set(SLANG_VERSION "2026.14.1")
if (UNIX)
	set(SLANG_OS "linux")
	set(SLANG_GLIBC_SUFFIX "-glibc-2.28")
else ()
	set(SLANG_OS "windows")
	set(SLANG_GLIBC_SUFFIX "")
endif ()
set(SLANG_ARCH "x86_64")

CPMAddPackage(
		NAME slang
		VERSION v${SLANG_VERSION}
		URL "https://github.com/shader-slang/slang/releases/download/v${SLANG_VERSION}/slang-${SLANG_VERSION}-${SLANG_OS}-${SLANG_ARCH}${SLANG_GLIBC_SUFFIX}.zip"
)

set(SLANG_SOURCE_DIR ${slang_SOURCE_DIR} CACHE PATH "" FORCE)

#
# FastGLTF
#

FetchContent_Declare(
		fastgltf
		GIT_REPOSITORY https://github.com/spnda/fastgltf.git
		GIT_TAG v0.9.0
		GIT_SHALLOW TRUE
)

set(FASTGLTF_COMPILE_AS_CPP20 ON)

FetchContent_MakeAvailable(fastgltf)

#
# GLM
#

FetchContent_Declare(
		glm
		GIT_REPOSITORY https://github.com/g-truc/glm.git
		GIT_TAG 1.0.3
		GIT_SHALLOW TRUE
)

set(GLM_ENABLE_CXX_20 ON)
set(GLM_ENABLE_SIMD_AVX2 ON)

FetchContent_MakeAvailable(glm)

#
# MikkTSpace
#

FetchContent_Declare(
		mikktspace
		GIT_REPOSITORY https://github.com/mmikk/MikkTSpace.git
		GIT_TAG 3e895b4
		GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(mikktspace)

add_library(mikktspace STATIC
		${mikktspace_SOURCE_DIR}/mikktspace.c
		${mikktspace_SOURCE_DIR}/mikktspace.h
)
target_include_directories(mikktspace PUBLIC ${mikktspace_SOURCE_DIR})

#
# Target settings
#

add_library(dx_wrapper STATIC)

setup_common_compiler_args(dx_wrapper)

target_compile_definitions(dx_wrapper PUBLIC DX_WRAPPER_PATH="${CMAKE_CURRENT_SOURCE_DIR}/")

include(${CMAKE_CURRENT_SOURCE_DIR}/../common/cmake/setup_sources.cmake)

target_include_directories(dx_wrapper PUBLIC
		${CMAKE_CURRENT_SOURCE_DIR}/include
		../external
)
# This makes these have higher precedence over the system's headers
target_include_directories(dx_wrapper BEFORE PUBLIC
		${SLANG_SOURCE_DIR}/include
		${DirectX-Headers_SOURCE_DIR}/include/directx
)

target_link_libraries(dx_wrapper PUBLIC
		d3d12
		dxgi
		dxguid
		Microsoft::DirectX-Headers
		Microsoft::DirectX-Guids
		PixEvents
		DirectXMath
		DirectXTex
		${SLANG_SOURCE_DIR}/lib/slang-compiler.lib
		fastgltf
		mikktspace
		glm::glm
)

if (NOT USE_IMPORT_STD)
	target_link_libraries(dx_wrapper PUBLIC std_module)
endif ()

target_compile_definitions(dx_wrapper PUBLIC GLM_ENABLE_EXPERIMENTAL)

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
	target_compile_options(DirectXMath INTERFACE -Wno-defaulted-function-deleted)
endif ()

if (WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
	set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-gnu)
	target_compile_definitions(dx_wrapper PUBLIC _AMD64_)
endif ()

set(DXC_SOURCE_DIR ${dxc_SOURCE_DIR} CACHE PATH "" FORCE)
function(copy_dlls target)
	add_custom_command(TARGET ${target} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different
			${SLANG_SOURCE_DIR}/bin/slang-compiler.dll
			${TESTPLATES_DIR}/agility_sdk/D3D12Core.dll
			${TESTPLATES_DIR}/agility_sdk/d3d12SDKLayers.dll
			$<TARGET_FILE_DIR:${target}>)
endfunction()