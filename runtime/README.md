# FyuuRuntime

[简体中文](README.zh-CN.md) · [API reference](https://platiscsan.github.io/fyuu-engine/runtime/en/html/) · [C interface](../include/fyuu_runtime.h)

FyuuRuntime provides scene loading and rendering, rigid-body simulation, skeletal animation, and scripted asset packages for FyuuEngine applications.

## Build and run the examples

Use a C++23 compiler with module support, CMake 4.2.3 or later, and vcpkg. Run these commands from the repository root.

```sh
cmake -S . -B cmake-build/runtime -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_BUILD_EXAMPLES=ON
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuRuntimeExamples
```

- Explore generated terrain with a first-person camera and rigid-body collisions. [Walking simulator](example/walking_simulator/README.md)
- Run GB and GBC cartridges in a desktop application that presents frames with Runtime. [FyuuGBC](example/gbc_emulator/README.md)

## Use Runtime in an application

```cmake
set(FYUU_BUILD_EXAMPLES OFF)
set(FYUU_BUILD_HOST OFF)
add_subdirectory(path/to/FyuuEngine fyuu_engine)
target_link_libraries(app PRIVATE FyuuEngine)
include(path/to/FyuuEngine/cmake/disable_rtti.cmake)
disable_rtti(app)
```

Add `import fyuu_engine;` to the application source.

```cpp
fyuu_engine::Runtime runtime({.application_name = "MyApp"});
auto renderer = runtime.CreateRenderer();
auto world = runtime.CreateWorld();
auto camera = world.PlaceCamera({.projection = fyuu_engine::PerspectiveProjection{}});
camera.Activate();

constexpr auto width = 640u;
constexpr auto height = 360u;
auto output = renderer.CreateOutput({.width = width, .height = height});
fyuu_engine::RenderView const views[]{
    {
        .camera_id = camera.GetID(),
        .output_id = output.get(),
        .viewport = {.width = width, .height = height}
    }
};
```

Submit the frame from an application coroutine.

```cpp
auto const result = co_await renderer.Render(world, views);
```

[MIT License](../LICENSE.txt)
