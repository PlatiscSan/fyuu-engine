include(${CMAKE_CURRENT_LIST_DIR}/collect_cxx_modules.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/disable_rtti.cmake)

collect_cxx_modules(
	${PROJECT_SOURCE_DIR}/module
	""
	interface_modules
	internal_modules
	module_implementation_units
)

foreach(source_list IN ITEMS internal_modules module_implementation_units)
	list(FILTER ${source_list} EXCLUDE REGEX "/(d3d12|vulkan|opengl|metal)(/|\\.cpp$)")
	list(FILTER ${source_list} EXCLUDE REGEX "/instance/(wgl|glx|egl|gl_common)\\.cpp$")
endforeach()

find_package(Boost CONFIG REQUIRED COMPONENTS container container_hash hash2 scope smart_ptr unordered)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(frozen CONFIG REQUIRED)
add_subdirectory(cmake/wasm EXCLUDE_FROM_ALL)

add_library(${PROJECT_NAME} STATIC)
target_sources(${PROJECT_NAME}
	PRIVATE ${module_implementation_units}
)
target_include_directories(${PROJECT_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/include)
execute_process(
	COMMAND "${CMAKE_CXX_COMPILER}" --use-port=emdawnwebgpu --cflags
	OUTPUT_VARIABLE webgpu_flags OUTPUT_STRIP_TRAILING_WHITESPACE
	COMMAND_ERROR_IS_FATAL ANY
)
file(TO_CMAKE_PATH "${webgpu_flags}" webgpu_flags)
separate_arguments(webgpu_flags UNIX_COMMAND "${webgpu_flags}")
foreach(flag IN LISTS webgpu_flags)
	if(EXISTS "${flag}/webgpu/webgpu.h" OR EXISTS "${flag}/webgpu/webgpu_cpp.h")
		target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE "${flag}")
	endif()
endforeach()
target_link_libraries(${PROJECT_NAME}
	PUBLIC Plastic
	PRIVATE Boost::container Boost::container_hash Boost::hash2 Boost::scope Boost::smart_ptr
		Boost::unordered nlohmann_json::nlohmann_json frozen::frozen-headers slang
)
target_compile_options(Plastic PRIVATE -sWASM_WORKERS=1)
target_compile_options(${PROJECT_NAME} PUBLIC --use-port=emdawnwebgpu -fexceptions -sWASM_WORKERS=1)
target_link_options(${PROJECT_NAME}
	PUBLIC --use-port=emdawnwebgpu -fexceptions -sWASM_WORKERS=1 -sASYNCIFY=1 -sALLOW_MEMORY_GROWTH=1
		"-sASYNCIFY_REMOVE=__cxx_global_var_init*"
)
disable_rtti(${PROJECT_NAME})
include(${CMAKE_CURRENT_LIST_DIR}/storage_layout.cmake)
fyuu_rhi_modules(${PROJECT_NAME})
