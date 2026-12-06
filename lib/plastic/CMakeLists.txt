cmake_minimum_required(VERSION 3.28)
project(Plastic LANGUAGES CXX)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/collect_cxx_modules.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/disable_rtti.cmake)

add_library(${PROJECT_NAME} STATIC)

collect_cxx_modules(
	${CMAKE_CURRENT_SOURCE_DIR}/module
	""
	interface_modules
	internal_modules
	implementation_units
)

target_sources(${PROJECT_NAME}
	PUBLIC FILE_SET CXX_MODULES FILES
		${interface_modules}
	PRIVATE
		${implementation_units}
)

target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_23)
disable_rtti(${PROJECT_NAME})
