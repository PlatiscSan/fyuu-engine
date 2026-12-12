find_package(SDL3 CONFIG REQUIRED)
find_package(CLI11 CONFIG REQUIRED)
find_package(Boost CONFIG REQUIRED COMPONENTS scope)
find_package(yaml-cpp CONFIG REQUIRED)
find_package(Stb REQUIRED)

include("${PROJECT_ROOT_DIR}/cmake/collect_sources.cmake")
include("${PROJECT_ROOT_DIR}/cmake/collect_cxx_modules.cmake")

collect_sources("${CMAKE_CURRENT_SOURCE_DIR}/src" "" gbc_sources)
collect_cxx_modules(
    "${CMAKE_CURRENT_SOURCE_DIR}/module"
    ""
    gbc_modules
    gbc_internal_modules
    gbc_implementation_units
)

add_executable(FyuuGBC)
embed_example_shaders(FyuuGBC display.slang)
target_sources(FyuuGBC
    PRIVATE
        ${gbc_sources}
        ${gbc_implementation_units}
    PRIVATE FILE_SET CXX_MODULES FILES
        ${gbc_modules}
        ${gbc_internal_modules}
)
target_link_libraries(FyuuGBC
    PRIVATE FyuuEngine SDL3::SDL3 CLI11::CLI11 Boost::scope yaml-cpp::yaml-cpp)
target_include_directories(FyuuGBC SYSTEM PRIVATE ${Stb_INCLUDE_DIR})
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(X11 REQUIRED)
    target_link_libraries(FyuuGBC PRIVATE X11::X11)
endif()
add_custom_command(TARGET FyuuGBC POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:FyuuGBC>/gbc-assets"
    VERBATIM)
if(WIN32)
    find_package(directx-dxc CONFIG REQUIRED)
    cmake_path(GET DIRECTX_DXC_TOOL PARENT_PATH dxc_runtime_directory)
    add_custom_command(TARGET FyuuGBC POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${dxc_runtime_directory}/dxcompiler.dll"
            "${dxc_runtime_directory}/dxil.dll"
            "$<TARGET_FILE_DIR:FyuuGBC>"
        VERBATIM)
endif()
disable_rtti(FyuuGBC)
