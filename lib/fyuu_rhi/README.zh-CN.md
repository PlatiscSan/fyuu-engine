# FyuuRHI

[English](README.md) · [API 参考](https://platiscsan.github.io/fyuu-engine/zh-CN/html/)

FyuuRHI 是 C++23 渲染硬件接口，支持通过 Direct3D 12、Vulkan、OpenGL、Metal 和 WebGPU 提交 GPU 工作。应用用 Slang 着色器创建管线，再把绘制、计算派发、光线追踪和呈现录入命令图。调度器根据节点依赖和资源访问声明安排执行与同步。

## 构建和运行示例

使用支持模块的 C++23 编译器、CMake 3.28 或更新版本和 vcpkg，在 FyuuRHI 源码目录运行以下命令。

Linux 构建需要 `libdrm` 开发包。

```sh
git submodule update --init -- external/metal-cpp
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_RHI_BUILD_EXAMPLES=ON
cmake --build build --config RelWithDebInfo --target FyuuRHIExamples
./build/bin/RelWithDebInfo/FyuuRHIEnumerateDevices
```

- [设备枚举](example/enumerate_devices/EnumerateDevices.cpp)
- 录制图形通道并呈现到 SDL 窗口。 [FyuuRHIHelloTriangle](example/hello_triangle/HelloTriangle.cpp)
- 用计算着色器生成曼德布洛特分形。 [FyuuRHIHelloCompute](example/hello_compute/HelloCompute.cpp)
- 用 Mesh Shader 生成圆环，并为各网格块着色。 [FyuuRHIHelloMesh](example/hello_mesh/HelloMesh.cpp)
- 构建加速结构并追踪阴影和倒影。 [FyuuRHIHelloRayTracing](example/hello_ray_tracing/HelloRayTracing.cpp)

## 接入应用

应用目标链接 `FyuuRHI`，编译应用和标准库模块时关闭 RTTI。

Windows 上使用 WebGPU 时，将同一份 `directx-dxc` 包中的 `dxcompiler.dll` 和 `dxil.dll` 放在可执行文件旁。图形示例会在构建时复制这两个库。

构建浏览器 WebGPU 目标时，激活 Emscripten，将 `VCPKG_ROOT` 指向 vcpkg 安装目录。安装 Ninja 和本机 C++ 编译器后，在 FyuuRHI 目录执行以下命令。

```sh
cmake --preset wasm
cmake --build --preset wasm
```

该预设将 `wasm32-emscripten` 依赖安装到 `cmake-build/rhi-wasm/vcpkg_installed`，为主机构建 Slang 代码生成工具，为 WebAssembly 构建 Slang 静态编译器库。

浏览器 WebGPU 构建使用 Web Worker 并行准备命令图节点。请在安全上下文中部署应用并启用跨源隔离，使 Worker 能共享 WebAssembly 内存。在应用页面设置以下 HTTP 响应头。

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

`operation` 必须存活到接收器开始执行 `set_value()`、`set_error()` 或 `set_stopped()`。示例中的 `start()` 同步完成，因此可以用局部变量保存操作状态。

## Linux 直连显示

配置活动显示模式，绑定 `DrmPlatformHandle{master_fd, crtc_id}`，并以 `PresentationMode::FullScreen` 录制 `Present`。传入具有 master 权限的 DRM 主设备描述符，后端会在提交时复制它。请保留 master 权限和配置好的输出模式，直到调度器销毁。如果指定 `Present::fullscreen_resolution`，它必须与活动模式一致。

Vulkan 在驱动支持时一并启用 `VK_KHR_display`、`VK_EXT_direct_mode_display` 和 `VK_EXT_acquire_drm_display`。它要求该 CRTC 上有一个活动连接器，并按活动分辨率选择刷新率最接近的显示模式。

OpenGL 在首次 DRM 呈现时打开独立的 EGL display 和 context。每帧读回颜色纹理，再上传到呈现 context，原有渲染资源可继续使用。DRM 设备需要 OpenGL 4.5，以及支持 DRM 输出和 EGLStream 的 EGL 驱动。

[Apache License 2.0](LICENSE.txt)
