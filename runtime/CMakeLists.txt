cmake_minimum_required(VERSION 4.2.3)

project(FyuuEngine LANGUAGES CXX)

include(${PROJECT_ROOT_DIR}/cmake/disable_rtti.cmake)
include(${PROJECT_ROOT_DIR}/cmake/collect_cxx_modules.cmake)
include(${PROJECT_ROOT_DIR}/cmake/collect_headers.cmake)
include(${PROJECT_ROOT_DIR}/cmake/collect_sources.cmake)

# Studio consumes the C ABI through a DLL; other configurations follow BUILD_SHARED_LIBS.
if(FYUU_BUILD_STUDIO OR BUILD_SHARED_LIBS)
	set(FYUU_RUNTIME_SHARED ON)
else()
	set(FYUU_RUNTIME_SHARED OFF)
endif()

if(FYUU_RUNTIME_SHARED)
	add_library(${PROJECT_NAME} SHARED)
else()
	add_library(${PROJECT_NAME} STATIC)
endif()

collect_cxx_modules(
	${CMAKE_CURRENT_SOURCE_DIR}/module
	""
	public_modules
	internal_modules
	implementation_units
)
collect_headers(${PROJECT_ROOT_DIR}/include "" public_headers)
collect_sources(${CMAKE_CURRENT_SOURCE_DIR}/src "" abi_sources)

if(MSVC AND CMAKE_GENERATOR MATCHES "^Visual Studio")
	# Preserve source-relative paths so equal basenames do not overwrite module scans or IFCs.
	foreach(source_file IN LISTS public_modules internal_modules implementation_units abi_sources)
		file(RELATIVE_PATH source_path "${CMAKE_CURRENT_SOURCE_DIR}" "${source_file}")
		set_property(SOURCE "${source_file}" APPEND PROPERTY VS_SETTINGS
			"ObjectFileName=$(IntDir)${source_path}.obj"
			"ModuleOutputFile=$(IntDir)${source_path}.ifc"
			"ModuleDependenciesFile=$(IntDir)${source_path}.module.json"
		)
	endforeach()
endif()

target_sources(${PROJECT_NAME}
	PRIVATE
		${implementation_units}
		${abi_sources}
	PUBLIC FILE_SET public_headers TYPE HEADERS
		BASE_DIRS
			${PROJECT_ROOT_DIR}/include
		FILES
			${public_headers}
	PUBLIC FILE_SET public_modules TYPE CXX_MODULES
		BASE_DIRS
			${CMAKE_CURRENT_SOURCE_DIR}/module
		FILES
			${public_modules}
	PRIVATE FILE_SET internal_modules TYPE CXX_MODULES
		BASE_DIRS
			${CMAKE_CURRENT_SOURCE_DIR}/module
		FILES
			${internal_modules}
)

target_include_directories(${PROJECT_NAME}
	PUBLIC
		${PROJECT_ROOT_DIR}/include
)

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_23)

find_package(Boost REQUIRED COMPONENTS scope)
find_package(TBB CONFIG REQUIRED)
find_package(EnTT CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(Lua 5.4 REQUIRED)
find_package(Angelscript CONFIG REQUIRED)
find_package(Stb REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(LibArchive REQUIRED)
find_package(yaml-cpp CONFIG REQUIRED)
find_package(slang CONFIG REQUIRED)
set(fyuu_angelscript_addons_dir "${CMAKE_CURRENT_SOURCE_DIR}/external/angelscript_addons")
target_sources(${PROJECT_NAME}
	PRIVATE
		"${fyuu_angelscript_addons_dir}/scriptstdstring/scriptstdstring.cpp"
		"${fyuu_angelscript_addons_dir}/scriptstdstring/scriptstdstring_utils.cpp"
		"${fyuu_angelscript_addons_dir}/scriptarray/scriptarray.cpp"
		"${fyuu_angelscript_addons_dir}/scriptdictionary/scriptdictionary.cpp"
		"${fyuu_angelscript_addons_dir}/scriptany/scriptany.cpp"
)
target_include_directories(${PROJECT_NAME}
	PRIVATE
		${LUA_INCLUDE_DIR}
		${Stb_INCLUDE_DIR}
		"${fyuu_angelscript_addons_dir}"
)
find_package(Jolt CONFIG REQUIRED)
set(ozz_build_tools OFF CACHE BOOL "" FORCE)
set(ozz_build_samples OFF CACHE BOOL "" FORCE)
set(ozz_build_howtos OFF CACHE BOOL "" FORCE)
set(ozz_build_tests OFF CACHE BOOL "" FORCE)
set(ozz_build_msvc_rt_dll ON CACHE BOOL "" FORCE)
add_subdirectory(external/ozz-animation "${CMAKE_CURRENT_BINARY_DIR}/ozz")
if(WIN32)
	target_compile_definitions(ozz_base PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_compile_definitions(ozz_animation_offline PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
target_link_libraries(${PROJECT_NAME}
	PRIVATE
		Boost::scope
		Boost::headers
		TBB::tbb
		EnTT::EnTT
		spdlog::spdlog
		${LUA_LIBRARIES}
		Angelscript::angelscript
		nlohmann_json::nlohmann_json
		slang::slang
		Jolt::Jolt
		LibArchive::LibArchive
		yaml-cpp::yaml-cpp
		ozz_animation_offline
		FyuuRHI)

target_link_libraries(${PROJECT_NAME} PUBLIC Plastic)


set(FYUU_VERSION_VARIANT 0 CACHE STRING "FyuuEngine version variant")
set(FYUU_VERSION_MAJOR 0 CACHE STRING "FyuuEngine major version")
set(FYUU_VERSION_MINOR 1 CACHE STRING "FyuuEngine minor version")
set(FYUU_VERSION_PATCH 0 CACHE STRING "FyuuEngine patch version")

target_compile_definitions(${PROJECT_NAME}
	PRIVATE
		ENTT_SPARSE_PAGE=128
		FYUU_VERSION_VARIANT=${FYUU_VERSION_VARIANT}
		FYUU_VERSION_MAJOR=${FYUU_VERSION_MAJOR}
		FYUU_VERSION_MINOR=${FYUU_VERSION_MINOR}
		FYUU_VERSION_PATCH=${FYUU_VERSION_PATCH}
)

if(FYUU_RUNTIME_SHARED)
	target_compile_definitions(${PROJECT_NAME}
		PRIVATE
			FYUU_ENGINE_EXPORTS
	)
else()
	target_compile_definitions(${PROJECT_NAME}
		PUBLIC
			FYUU_STATIC
	)
endif()

disable_rtti(${PROJECT_NAME})


if(FYUU_BUILD_SCRIPT_TESTS)
	target_sources(FyuuEngine PRIVATE tests/scripting.cpp)
	add_executable(FyuuScriptTests tests/main.cpp)
	target_link_libraries(FyuuScriptTests PRIVATE FyuuEngine)
	disable_rtti(FyuuScriptTests)
	add_test(NAME FyuuScriptIntegration
		COMMAND FyuuScriptTests "${CMAKE_CURRENT_SOURCE_DIR}/tests/scripts")
	if(WIN32 AND VCPKG_INSTALLED_DIR AND VCPKG_TARGET_TRIPLET)
		set_property(TEST FyuuScriptIntegration PROPERTY ENVIRONMENT_MODIFICATION
			"PATH=path_list_prepend:${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/$<$<CONFIG:Debug>:debug/>bin")
	endif()
endif()
