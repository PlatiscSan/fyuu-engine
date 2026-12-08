include("${PROJECT_ROOT_DIR}/cmake/embed_example_shaders.cmake")

add_custom_target(FyuuRuntimeExamples)

if(WIN32 OR CMAKE_SYSTEM_NAME MATCHES "^(Linux|Darwin)$")
    add_subdirectory(gbc_emulator)
    add_dependencies(FyuuRuntimeExamples FyuuGBC)
endif()

if(ANDROID OR WIN32 OR CMAKE_SYSTEM_NAME MATCHES "^(Linux|Darwin)$")
    add_subdirectory(walking_simulator)
    add_dependencies(FyuuRuntimeExamples FyuuWalkingSimulator)
endif()
