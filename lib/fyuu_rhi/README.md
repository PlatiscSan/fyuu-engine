# FyuuRHI

[简体中文](README.zh-CN.md) · [API reference](https://platiscsan.github.io/fyuu-engine/en/html/)

FyuuRHI is a C++23 interface for submitting GPU work through Direct3D 12, Vulkan, OpenGL, Metal, and WebGPU. Build pipelines from Slang shaders and record draws, dispatches, ray tracing, and presentation in a command graph. The scheduler uses node dependencies and declared resource accesses to order and synchronize the work.

## Build and run the examples

Run these commands from the FyuuRHI source directory with a C++23 compiler that supports modules, CMake 3.28 or later, and vcpkg.

Linux builds require the `libdrm` development package.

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

Link the application target to `FyuuRHI` and compile it and the standard library module with RTTI disabled.

For WebGPU on Windows, place `dxcompiler.dll` and `dxil.dll` from the same `directx-dxc` package next to the executable. The graphics examples copy both libraries during the build.

For browser WebGPU, activate Emscripten and set `VCPKG_ROOT` to the vcpkg installation directory. Run the following commands from the FyuuRHI directory with Ninja and a native C++ compiler installed.

```sh
cmake --preset wasm
cmake --build --preset wasm
```

The preset installs `wasm32-emscripten` dependencies in `cmake-build/rhi-wasm/vcpkg_installed`. It builds the Slang generators for the host and the static Slang compiler for WebAssembly.

Browser WebGPU builds use Web Workers to prepare command graph nodes in parallel. Serve the application in a secure context with cross-origin isolation enabled so workers can share WebAssembly memory. Set these HTTP response headers on the application page.

```http
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

```cpp
import std;
import fyuu_rhi;

void SubmitBufferCopy(
    fyuu_rhi::execution::CommandScheduler& scheduler,
    fyuu_rhi::Resource const& source,
    fyuu_rhi::Resource const& destination,
    std::size_t size,
    auto receiver
) {
    using namespace fyuu_rhi::execution;

    auto graph = scheduler.schedule();
    auto const input = graph.RegisterResource(source);
    auto const output = graph.RegisterResource(destination);
    BufferRange const range{.size = size};

    graph.CreateNode(QueueType::Transfer)
        .Access({input, AccessMode::Read, ResourceUsage::CopySource, range})
        .Access({output, AccessMode::Write, ResourceUsage::CopyDestination, range})
        .Record(CopyBuffer{.source = input, .destination = output, .size = size});

    auto operation = graph.connect(std::move(receiver));
    operation.start();
}
```

Keep `operation` alive until the receiver enters `set_value()`, `set_error()`, or `set_stopped()`. The example uses a local variable because `start()` completes synchronously.

## Direct display on Linux

Configure the active display mode, bind `DrmPlatformHandle{master_fd, crtc_id}`, and record `Present` with `PresentationMode::FullScreen`. Supply a primary DRM device descriptor with master permissions. The backend duplicates the descriptor during submission. Retain master permissions and keep the output mode configured until the scheduler is destroyed. An explicit `Present::fullscreen_resolution` must match the active mode.

Vulkan enables `VK_KHR_display`, `VK_EXT_direct_mode_display`, and `VK_EXT_acquire_drm_display` together when available. It requires a single active connector on the CRTC and selects the mode at the active resolution with the closest refresh rate.

OpenGL opens a separate EGL display and context at the first DRM presentation. It reads back the color texture and uploads it to the presentation context on each frame, so the original rendering resources stay in use. The DRM device needs OpenGL 4.5 and an EGL driver with DRM output and EGLStream support.

[Apache License 2.0](LICENSE.txt)
