# FyuuRHI

[简体中文](README.zh-CN.md) · [API reference](https://platiscsan.github.io/fyuu-engine/en/html/)

FyuuRHI is FyuuEngine’s C++23 rendering hardware interface. Applications write shaders in Slang and record draws, compute dispatches, ray tracing, and presentation in a command graph. The scheduler uses node dependencies and resource accesses to order and synchronize GPU work.

Backends include Direct3D 12, Vulkan, OpenGL, Metal, and WebGPU.

## Draw a triangle

Use a compiler with C++23 modules support, CMake 4.2.3 or later, and vcpkg. Run these commands from the repository root with your vcpkg toolchain path.

```sh
git submodule update --init -- lib/fyuu_rhi/external/metal-cpp
cmake -S lib/fyuu_rhi -B cmake-build/rhi --toolchain path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_RHI_BUILD_EXAMPLES=ON
cmake --build cmake-build/rhi --config RelWithDebInfo --target FyuuRHIExamples
./cmake-build/rhi/bin/RelWithDebInfo/FyuuRHIHelloTriangle
```

The example shows how to create a graphics pipeline, record draw commands, and present the result in a window. [Hello Triangle](example/hello_triangle/HelloTriangle.cpp)

- List the adapters detected by each backend. [Device enumeration](example/enumerate_devices/EnumerateDevices.cpp)
- Generate a torus with a mesh shader and outline each meshlet. [Hello Mesh](example/hello_mesh/HelloMesh.cpp)
- Trace shadows and reflections from two boxes on a tiled floor. [Hello Ray Tracing](example/hello_ray_tracing/HelloRayTracing.cpp)
- Generate a Mandelbrot fractal with a compute shader. [Hello Compute](example/hello_compute/HelloCompute.cpp)

## Integrate FyuuRHI into an application

Link the CMake target `FyuuRHI` and write `import fyuu_rhi;` in your C++ source. [Usage guide](doc/mainpage.dox)

[Apache License 2.0](LICENSE.txt)
