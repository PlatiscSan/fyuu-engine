add_custom_target(FyuuRuntimeExamples)

if(FYUU_BUILD_HOST AND (WIN32 OR CMAKE_SYSTEM_NAME MATCHES "^(Linux|Darwin)$"))
    add_subdirectory(gbc_emulator)
    add_dependencies(FyuuRuntimeExamples FyuuGBC)
endif()

if(ANDROID OR WIN32 OR CMAKE_SYSTEM_NAME MATCHES "^(Linux|Darwin)$")
    add_subdirectory(walking_simulator)
    add_dependencies(FyuuRuntimeExamples FyuuWalkingSimulator)
endif()
