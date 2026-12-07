cmake_minimum_required(VERSION 4.2.3)

project(FyuuHost VERSION 1.0.0 LANGUAGES CXX)

include(${PROJECT_ROOT_DIR}/cmake/disable_rtti.cmake)
include(${PROJECT_ROOT_DIR}/cmake/collect_cxx_modules.cmake)

add_library(${PROJECT_NAME} STATIC)

collect_cxx_modules(
	${CMAKE_CURRENT_SOURCE_DIR}/module
	""
	public_modules
	internal_modules
	implementation_units
)

if(MSVC AND CMAKE_GENERATOR MATCHES "^Visual Studio")
	# Preserve source-relative paths so equal basenames do not overwrite module scans or IFCs.
	foreach(source_file IN LISTS public_modules internal_modules implementation_units)
		file(RELATIVE_PATH source_path "${CMAKE_CURRENT_SOURCE_DIR}" "${source_file}")
		set_property(SOURCE "${source_file}" APPEND PROPERTY VS_SETTINGS
			"ObjectFileName=$(IntDir)${source_path}.obj"
			"ModuleOutputFile=$(IntDir)${source_path}.ifc"
			"ModuleDependenciesFile=$(IntDir)${source_path}.module.json"
		)
	endforeach()
endif()

target_sources(${PROJECT_NAME}
	PUBLIC FILE_SET public_modules TYPE CXX_MODULES
		BASE_DIRS
			${CMAKE_CURRENT_SOURCE_DIR}/module
		FILES
			${public_modules}
	PRIVATE
		${internal_modules}
		${implementation_units}
)

target_link_libraries(${PROJECT_NAME}
	PUBLIC
		FyuuEngine
		FyuuRHI
)

disable_rtti(${PROJECT_NAME})
