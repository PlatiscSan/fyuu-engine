include(FetchContent)
include(ExternalProject)

set(SLANG_GENERATORS_PATH "${CMAKE_BINARY_DIR}/slang-tools/bin")
set(SLANG_LIB_TYPE STATIC)
set(SLANG_EMBED_CORE_MODULE ON)
set(SLANG_EMBED_CORE_MODULE_SOURCE OFF)
set(SLANG_SLANG_LLVM_FLAVOR DISABLE)
set(SLANG_INSTALL_USER_SKILLS OFF)
set(SLANG_EXCLUDE_DAWN ON)
set(SLANG_EXCLUDE_TINT ON)
set(host_options -DSLANG_SLANG_LLVM_FLAVOR=DISABLE -DSLANG_INSTALL_USER_SKILLS=OFF
	-DSLANG_LIB_TYPE=SHARED -DSLANG_EMBED_CORE_MODULE=OFF -DSLANG_EMBED_CORE_MODULE_SOURCE=ON
	-DSLANG_EXCLUDE_DAWN=ON -DSLANG_EXCLUDE_TINT=ON)
foreach(feature IN ITEMS AFTERMATH CUDA EXAMPLES GFX MIMALLOC OPTIX REPLAYER SLANGI
	SLANG_GLSLANG SLANG_RHI SPLIT_DEBUG_INFO TESTS)
	set(SLANG_ENABLE_${feature} OFF)
	list(APPEND host_options "-DSLANG_ENABLE_${feature}=OFF")
endforeach()

set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
add_compile_options(-sWASM_WORKERS=1 -fexceptions -Os "$<$<COMPILE_LANGUAGE:CXX>:-frtti>")
FetchContent_Declare(slang
	GIT_REPOSITORY https://github.com/shader-slang/slang.git
	GIT_TAG v2026.22.1
	GIT_SHALLOW TRUE
	GIT_SUBMODULES external/cmark external/fast_float external/lz4 external/miniz
		external/lua external/spirv-headers external/unordered_dense external/vulkan external/nlohmann-json
	GIT_SUBMODULES_RECURSE FALSE
	EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(slang)
target_compile_options(slang-embedded-core-module-source PRIVATE -O0)

if(CMAKE_HOST_WIN32)
	set(host_suffix .exe)
endif()
foreach(tool IN ITEMS slang-bootstrap slang-capability-generator slang-core-module-cache
	slang-embed slang-fiddle slang-generate slang-generate-monolithic-standard-module-library
	slang-lookup-generator slang-spirv-embed-generator)
	list(APPEND generators "${SLANG_GENERATORS_PATH}/${tool}${host_suffix}")
endforeach()
ExternalProject_Add(slang-host-tools
	SOURCE_DIR "${slang_SOURCE_DIR}"
	BINARY_DIR "${CMAKE_BINARY_DIR}/slang-host"
	CONFIGURE_COMMAND "${CMAKE_COMMAND}" -S <SOURCE_DIR> -B <BINARY_DIR> ${host_options}
	BUILD_COMMAND "${CMAKE_COMMAND}" -E env --modify "PATH=path_list_prepend:<BINARY_DIR>/Release/bin"
		-- "${CMAKE_COMMAND}" --build <BINARY_DIR> --config Release --target all-generators generate_core_module_cache
	INSTALL_COMMAND "${CMAKE_COMMAND}" --install <BINARY_DIR> --config Release
		--component generators --prefix "${CMAKE_BINARY_DIR}/slang-tools"
	INSTALL_BYPRODUCTS ${generators}
)
add_dependencies(slang slang-host-tools)
