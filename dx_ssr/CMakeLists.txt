cmake_minimum_required(VERSION 3.28)

include(${CMAKE_CURRENT_SOURCE_DIR}/../common/cmake/setup_cxx.cmake)

project(dx_ssr)

include(${CMAKE_CURRENT_SOURCE_DIR}/../common/cmake/setup_experiment.cmake)

#
# Dear ImGUI module
#

# Dear ImGUI source

include(FetchContent)

FetchContent_Declare(
		imgui
		GIT_REPOSITORY https://github.com/ocornut/imgui.git
		GIT_TAG docking
)
FetchContent_MakeAvailable(imgui)

#
# This module
#

add_executable(dx_ssr)
target_compile_definitions(dx_ssr PUBLIC TESTPLATE_HAS_IMGUI)

setup_common_compiler_args(dx_ssr)

target_link_libraries(dx_ssr PRIVATE dx_wrapper)

include(${CMAKE_CURRENT_SOURCE_DIR}/../common/cmake/setup_sources.cmake)
copy_dlls(dx_ssr)

#
# ImGUI
#
target_compile_definitions(dx_ssr PRIVATE IMGUI_DEFINE_MATH_OPERATORS)
target_include_directories(dx_ssr PRIVATE ${imgui_SOURCE_DIR})

target_sources(dx_ssr
		PRIVATE
		${IMGUI_MODULE_SOURCES}
		${imgui_SOURCE_DIR}/imgui.cpp
		${imgui_SOURCE_DIR}/imgui_demo.cpp
		${imgui_SOURCE_DIR}/imgui_draw.cpp
		${imgui_SOURCE_DIR}/imgui_tables.cpp
		${imgui_SOURCE_DIR}/imgui_widgets.cpp
		external/patched_imgui_impl_dx12.cpp
		${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
)