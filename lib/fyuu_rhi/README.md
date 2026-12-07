# FyuuRHI

[简体中文](README.zh-CN.md) · [API reference](https://platiscsan.github.io/fyuu-engine/en/html/)

FyuuRHI is a C++23 interface for submitting GPU work through Direct3D 12, Vulkan, OpenGL, Metal, and WebGPU. Build pipelines from Slang shaders and record draws, dispatches, ray tracing, and presentation in a command graph. The scheduler uses node dependencies and declared resource accesses to order and synchronize the work.

## Build and run the examples

Run these commands from the FyuuRHI source directory with a C++23 compiler that supports modules, CMake 3.28 or later, and vcpkg.

```sh
git submodule update --init -- external/metal-cpp
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_RHI_BUILD_EXAMPLES=ON
cmake --build build --config RelWithDebInfo --target FyuuRHIExamples
./build/bin/RelWithDebInfo/FyuuRHIEnumerateDevices
```

- [Device enumeration](example/enumerate_devices/EnumerateDevices.cpp)
- Record a graphics pass and present it to an SDL window. [FyuuRHIHelloTriangle](example/hello_triangle/HelloTriangle.cpp)
- Generate a Mandelbrot image with a compute shader. [FyuuRHIHelloCompute](example/hello_compute/HelloCompute.cpp)
- Generate a torus with a mesh shader and color its meshlets. [FyuuRHIHelloMesh](example/hello_mesh/HelloMesh.cpp)
- Build acceleration structures and trace shadows and reflections. [FyuuRHIHelloRayTracing](example/hello_ray_tracing/HelloRayTracing.cpp)

## Use FyuuRHI in an application

```cmake
add_subdirectory(path/to/fyuu_rhi fyuu_rhi)
target_link_libraries(app PRIVATE FyuuRHI)
target_compile_features(app PRIVATE cxx_std_23)
include(path/to/fyuu_rhi/cmake/disable_rtti.cmake)
disable_rtti(app)
```

```cpp
import std;
import fyuu_rhi;

void SubmitBufferCopy(
    fyuu_rhi::execution::CommandScheduler& scheduler,
    fyuu_rhi::Resource source,
    fyuu_rhi::Resource destination,
    auto receiver
) {
    using namespace fyuu_rhi::execution;

    auto graph = scheduler.schedule();
    auto const input = graph.RegisterResource();
    auto const output = graph.RegisterResource();
    auto const size = source.GetBufferSize();
    BufferRange const range{.size = size};

    graph.CreateNode(QueueType::Transfer)
        .Access({input, AccessMode::Read, ResourceUsage::CopySource, range})
        .Access({output, AccessMode::Write, ResourceUsage::CopyDestination, range})
        .Record(CopyBuffer{.source = input, .destination = output, .size = size});

    auto operation = std::move(graph).connect(std::move(receiver));
    operation.BindResource(input, std::move(source));
    operation.BindResource(output, std::move(destination));
    operation.start();
}
```

[Apache License 2.0](LICENSE.txt)
