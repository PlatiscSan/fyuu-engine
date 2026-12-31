cmake_minimum_required(VERSION 3.28)
project(FyuuRHI VERSION 1.0.0 LANGUAGES C CXX)

option(FYUU_RHI_BUILD_DOCUMENTATION "Build FyuuRHI API documentation with Doxygen" OFF)
option(FYUU_RHI_BUILD_EXAMPLES "Build FyuuRHI examples" OFF)
set(CMAKE_C_STANDARD 23)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(PROJECT_IS_TOP_LEVEL)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
	if(MSVC)
		string(APPEND CMAKE_CXX_FLAGS " /EHsc /GR-")
		add_compile_options(/Zc:__cplusplus /Zc:preprocessor /permissive- /utf-8 /bigobj)
	elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
		string(APPEND CMAKE_CXX_FLAGS " -fno-rtti")
	endif()
endif()

if(EMSCRIPTEN AND NOT CMAKE_CXX_STDLIB_MODULES_JSON)
	set(CMAKE_CXX_STDLIB_MODULES_JSON
		"${EMSCRIPTEN_SYSROOT}/lib/wasm32-emscripten/libc++.modules.json")
endif()

if(NOT TARGET Plastic)
	add_subdirectory(../plastic plastic)
endif()

if(EMSCRIPTEN)
	include(cmake/browser.cmake)
	return()
endif()

# Boost
find_package(Boost CONFIG REQUIRED COMPONENTS locale scope hash2 lockfree smart_ptr unordered)

# parallel programming
find_package(PkgConfig REQUIRED)
pkg_check_modules(HWLOC REQUIRED IMPORTED_TARGET hwloc)
find_package(TBB CONFIG REQUIRED)

# Find Vulkan package and check version
find_package(Vulkan REQUIRED)
if(Vulkan_VERSION VERSION_LESS "1.3.256")
	message(FATAL_ERROR 
		"Minimum required Vulkan version for C++ modules is 1.3.256. "
		"Found ${Vulkan_VERSION}."
	)
endif()

# Vulkan memory allocator
find_package(VulkanMemoryAllocator CONFIG REQUIRED)

# webgpu Dawn
find_package(Dawn CONFIG REQUIRED)

# shader compiler
find_package(spirv_cross_core CONFIG REQUIRED)
find_package(spirv_cross_glsl CONFIG REQUIRED)
find_package(slang CONFIG REQUIRED)

# serialization
find_package(nlohmann_json CONFIG REQUIRED)

# compile-time data structure
find_package(frozen CONFIG REQUIRED)

if(WIN32)
	# DirectX
	find_package(directx-headers CONFIG REQUIRED)
	find_package(directx-dxc CONFIG REQUIRED)
	find_package(directxtk12 CONFIG REQUIRED)
	find_package(D3D12MemoryAllocator CONFIG REQUIRED)
endif(WIN32)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/collect_sources.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/collect_cxx_modules.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/disable_rtti.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/collect_headers.cmake)
include(CheckCXXSourceCompiles)

add_library(${PROJECT_NAME} STATIC)

if(NOT APPLE)
	check_cxx_source_compiles(
		"#include <version>
		#if !defined(__cpp_lib_modules) || (defined(__clang__) && defined(_MSVC_STL_VERSION))
		#error Vulkan-Hpp requires an available standard library module
		#endif
		int main() { return 0; }"
		FYUU_RHI_CAN_IMPORT_VULKAN
	)
	if(FYUU_RHI_CAN_IMPORT_VULKAN)
		add_subdirectory(external/vulkan_hpp)
	else()
		target_compile_definitions(${PROJECT_NAME} PRIVATE FYUU_RHI_USE_VULKAN_HEADER)
	endif()
endif()
if(WIN32)
	add_subdirectory(external/PixEvents-cmake)
endif()

collect_sources(${CMAKE_CURRENT_SOURCE_DIR}/src ""
	sources
)

if(ANDROID OR (UNIX AND NOT APPLE AND NOT EMSCRIPTEN))
	set_source_files_properties(src/opengl/gl.c PROPERTIES COMPILE_DEFINITIONS GLAD_GLES2_USE_SYSTEM_EGL)
elseif(NOT WIN32)
	list(FILTER sources EXCLUDE REGEX "/gl[.]c$")
endif()

collect_cxx_modules(
	${CMAKE_CURRENT_SOURCE_DIR}/module
	""
	interface_modules
	internal_modules
	module_implementation_units
)

collect_headers(${CMAKE_CURRENT_SOURCE_DIR}/include/ ""
	public_headers
)

target_include_directories(${PROJECT_NAME} 
	PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(APPLE)
	enable_language(OBJCXX)
	set_target_properties(${PROJECT_NAME} PROPERTIES
		OBJCXX_STANDARD 23
		OBJCXX_STANDARD_REQUIRED ON
		OBJCXX_EXTENSIONS OFF
	)
	target_sources(${PROJECT_NAME} PRIVATE src/metal/instance.mm src/metal/shared_handle.mm)
	set_source_files_properties(src/metal/instance.mm src/metal/shared_handle.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
	target_include_directories(
		${PROJECT_NAME}
		PRIVATE
			${PROJECT_SOURCE_DIR}/external/metal-cpp
	)
endif()
	
target_sources(${PROJECT_NAME}
	PRIVATE 
		${public_headers}
	PRIVATE
		${sources}
		${module_implementation_units}
)

target_compile_definitions(${PROJECT_NAME} 
	PRIVATE
		VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1
		PIX_ENABLED
		__STDC_WANT_LIB_EXT1__
)

target_link_libraries(${PROJECT_NAME}
	PRIVATE
		#-- Boost
		Boost::locale
		Boost::scope
		Boost::hash2
		Boost::lockfree
		Boost::smart_ptr
		Boost::unordered
		# parallel programming
		TBB::tbb TBB::tbbmalloc
		#-- Vulkan
		Vulkan::Vulkan
		GPUOpen::VulkanMemoryAllocator
		#-- webgpu Dawn
		dawn::webgpu_dawn
		#-- shader compiler
		spirv-cross-core
		spirv-cross-glsl
		slang::slang
		#-- serialization
		nlohmann_json::nlohmann_json
		# compile-time data structure
		frozen::frozen frozen::frozen-headers
)

target_link_libraries(${PROJECT_NAME} PUBLIC Plastic)

if(NOT APPLE)
	target_link_libraries(${PROJECT_NAME} PRIVATE TBB::tbbbind_2_5 TBB::tbbmalloc_proxy)
elseif(TARGET TBB::tbbmalloc_proxy)
	target_link_libraries(${PROJECT_NAME} PRIVATE TBB::tbbmalloc_proxy)
endif()

if(TARGET VulkanHppModule)
	target_link_libraries(${PROJECT_NAME} PRIVATE VulkanHppModule)
endif()

if(WIN32)
	target_compile_definitions(
		${PROJECT_NAME}
		PRIVATE
			NOMINMAX
			VK_USE_PLATFORM_WIN32_KHR
	)

	target_link_libraries(${PROJECT_NAME}
		PRIVATE
			Microsoft::DirectXShaderCompiler
			d3d12
			dxgi
			runtimeobject
		PUBLIC			
			Microsoft::DirectX-Headers
			Microsoft::DirectXTK12
			GPUOpen::D3D12MemoryAllocator

			WinPixEventRuntime


			Opengl32.lib
	)
elseif(UNIX AND NOT ANDROID AND NOT APPLE)
	target_compile_definitions(${PROJECT_NAME} PRIVATE VK_USE_PLATFORM_WAYLAND_KHR VK_USE_PLATFORM_XLIB_KHR)
	find_package(OpenGL REQUIRED COMPONENTS OpenGL EGL GLX)
	find_package(X11 REQUIRED)
	pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
	pkg_check_modules(WAYLAND_EGL REQUIRED IMPORTED_TARGET wayland-egl)
	pkg_check_modules(LIBDRM REQUIRED IMPORTED_TARGET libdrm)
	target_link_libraries(
		${PROJECT_NAME}
		PRIVATE
			OpenGL::OpenGL
			OpenGL::EGL
			OpenGL::GLX
			X11::X11
			PkgConfig::WAYLAND_CLIENT
			PkgConfig::WAYLAND_EGL
			PkgConfig::LIBDRM
	)
elseif(ANDROID)
	target_compile_definitions(${PROJECT_NAME} PRIVATE VK_USE_PLATFORM_ANDROID_KHR)
	target_link_libraries(
		${PROJECT_NAME}
		PRIVATE
			EGL
			GLESv3
			${CMAKE_DL_LIBS}
	)
elseif(APPLE)
	target_link_libraries(
		${PROJECT_NAME}
		PRIVATE
			"-framework Foundation"
			"-framework QuartzCore"
			"-framework Metal"
	)
endif()

disable_rtti(${PROJECT_NAME})
include(cmake/storage_layout.cmake)
fyuu_rhi_modules(${PROJECT_NAME})


if(FYUU_RHI_BUILD_DOCUMENTATION)
	add_subdirectory(doc)
endif()

if(FYUU_RHI_BUILD_EXAMPLES AND CMAKE_SYSTEM_NAME MATCHES "^(Windows|Linux|Darwin)$")
	add_subdirectory(example)
endif()
