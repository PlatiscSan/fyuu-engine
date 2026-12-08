cmake_minimum_required(VERSION 4.2.3)

find_package(frozen CONFIG REQUIRED)
find_package(Boost CONFIG REQUIRED COMPONENTS scope)
find_package(SDL3 CONFIG REQUIRED)
find_package(CLI11 CONFIG REQUIRED)

if(ANDROID)
    add_library(FyuuWalkingSimulator SHARED src/main.cpp)
    set_target_properties(FyuuWalkingSimulator PROPERTIES OUTPUT_NAME main)
    target_link_libraries(FyuuWalkingSimulator PRIVATE SDL3::SDL3-shared)
else()
    add_executable(FyuuWalkingSimulator src/main.cpp)
    target_link_libraries(FyuuWalkingSimulator PRIVATE SDL3::SDL3)
endif()
target_compile_features(FyuuWalkingSimulator PRIVATE cxx_std_23)
embed_example_shaders(FyuuWalkingSimulator
    world_lighting.slang meadow.slang sky.slang ground.slang leaves.slang grass.slang)
collect_cxx_modules("${CMAKE_CURRENT_SOURCE_DIR}/module" "" walking_modules walking_internal walking_implementation)
target_sources(FyuuWalkingSimulator PUBLIC
    FILE_SET walking_interfaces TYPE CXX_MODULES
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/module"
    FILES ${walking_modules})
target_sources(FyuuWalkingSimulator PUBLIC
    FILE_SET walking_internal_modules TYPE CXX_MODULES
    FILES ${walking_internal})
target_sources(FyuuWalkingSimulator PRIVATE ${walking_implementation})
target_include_directories(FyuuWalkingSimulator SYSTEM PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/external/PerlinNoise)
target_link_libraries(FyuuWalkingSimulator PRIVATE FyuuEngine FyuuRHI CLI11::CLI11 Boost::scope frozen::frozen)

add_custom_command(TARGET FyuuWalkingSimulator POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/external/PerlinNoise/LICENSE
        $<TARGET_FILE_DIR:FyuuWalkingSimulator>/FyuuWalkingSimulator-PerlinNoise-LICENSE.txt
    VERBATIM)
if(WIN32)
    find_file(WALKING_DXCOMPILER_RUNTIME NAMES dxcompiler.dll
        HINTS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/tools/directx-dxc" "$ENV{VULKAN_SDK}/Bin"
        REQUIRED)
    get_filename_component(WALKING_DXC_RUNTIME_DIRECTORY "${WALKING_DXCOMPILER_RUNTIME}" DIRECTORY)
    if(NOT EXISTS "${WALKING_DXC_RUNTIME_DIRECTORY}/dxil.dll")
        message(FATAL_ERROR "Walking Simulator requires dxcompiler.dll and dxil.dll from the same runtime directory")
    endif()
    add_custom_command(TARGET FyuuWalkingSimulator POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${WALKING_DXCOMPILER_RUNTIME}"
            "${WALKING_DXC_RUNTIME_DIRECTORY}/dxil.dll"
            $<TARGET_FILE_DIR:FyuuWalkingSimulator>
        VERBATIM)
endif()

disable_rtti(FyuuWalkingSimulator)
