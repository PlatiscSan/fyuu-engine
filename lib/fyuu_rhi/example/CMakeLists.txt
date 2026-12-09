find_package(SDL3 CONFIG REQUIRED)
include(CheckCXXSourceCompiles)
include(CMakePushCheckState)

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/bin")
endif()

if(WIN32)
	find_package(directx-dxc CONFIG REQUIRED)
	cmake_path(GET DIRECTX_DXC_TOOL PARENT_PATH dxc_runtime_directory)
	set(example_runtime_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
	if(CMAKE_CONFIGURATION_TYPES AND NOT example_runtime_directory MATCHES "\\$<")
		string(APPEND example_runtime_directory "/$<CONFIG>")
	endif()
	set(dxc_libraries
		"${dxc_runtime_directory}/dxcompiler.dll"
		"${dxc_runtime_directory}/dxil.dll"
	)
	set(example_dxc_libraries
		"${example_runtime_directory}/dxcompiler.dll"
		"${example_runtime_directory}/dxil.dll"
	)
	add_custom_command(OUTPUT ${example_dxc_libraries}
		COMMAND ${CMAKE_COMMAND} -E make_directory "${example_runtime_directory}"
		COMMAND ${CMAKE_COMMAND} -E copy_if_different
			${dxc_libraries} "${example_runtime_directory}"
		DEPENDS ${dxc_libraries}
		VERBATIM
	)
	add_custom_target(FyuuRHIExampleDXC DEPENDS ${example_dxc_libraries})
endif()

add_library(FyuuRHIExampleWindow STATIC)
target_sources(FyuuRHIExampleWindow PUBLIC FILE_SET CXX_MODULES FILES common/example_window.cppm)
target_link_libraries(FyuuRHIExampleWindow PUBLIC FyuuRHI SDL3::SDL3)
disable_rtti(FyuuRHIExampleWindow)

function(add_fyuu_rhi_graphics_example target source shader)
	add_executable(${target} "${source}" "${shader}")
	target_link_libraries(${target} PRIVATE FyuuRHIExampleWindow Boost::scope)
	if(TARGET FyuuRHIExampleDXC)
		add_dependencies(${target} FyuuRHIExampleDXC)
	endif()
	disable_rtti(${target})

	set(shader_file "${CMAKE_CURRENT_SOURCE_DIR}/${shader}")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${shader_file}")

	cmake_push_check_state(RESET)
	set(CMAKE_REQUIRED_INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}")
	if(MSVC)
		set(CMAKE_REQUIRED_FLAGS "/Zc:preprocessor")
	endif()
	check_cxx_source_compiles("
constexpr unsigned char source[]{
#embed \"${shader}\"
};
static_assert(sizeof(source) > 0);
int main() {}
" FYUU_RHI_EXAMPLE_HAS_EMBED)
	cmake_pop_check_state()

	if(NOT FYUU_RHI_EXAMPLE_HAS_EMBED)
		file(READ "${shader_file}" shader_hex HEX)
		string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," shader_bytes "${shader_hex}")
		target_compile_definitions(${target} PRIVATE "FYUU_RHI_EXAMPLE_SHADER_BYTES=${shader_bytes}")
	endif()
endfunction()

add_subdirectory(enumerate_devices)
add_subdirectory(hello_triangle)
add_subdirectory(hello_compute)
add_custom_target(FyuuRHIExamples
	DEPENDS FyuuRHIEnumerateDevices FyuuRHIHelloTriangle FyuuRHIHelloCompute
)

if(NOT APPLE)
	add_subdirectory(hello_mesh)
	add_subdirectory(hello_ray_tracing)
	add_dependencies(FyuuRHIExamples FyuuRHIHelloMesh FyuuRHIHelloRayTracing)
endif()
