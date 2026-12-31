# FyuuRHI

[English](README.md) · [API 参考](https://platiscsan.github.io/fyuu-engine/zh-CN/html/)

FyuuRHI 让你用同一套 C++23 接口在不同 GPU 上绘图和运行计算着色器。比如，要把一张分形图显示在窗口里，可以先让计算着色器把颜色写入纹理，再让窗口显示这张纹理。把这两步和它们的先后关系写进命令图，调度器就能安排 GPU 何时写入、何时读取。

可用后端包括 Direct3D 12、Vulkan、OpenGL、Metal 和 WebGPU。用 `EnumerateBackends()` 查看当前构建提供了哪些后端。

## 构建和运行示例

使用支持模块的 C++23 编译器、CMake 3.28 或更新版本和 vcpkg，在 FyuuRHI 源码目录运行以下命令。

Linux 构建需要 `libdrm` 开发包。

```sh
git submodule update --init -- external/metal-cpp
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_RHI_BUILD_EXAMPLES=ON
cmake --build build --config RelWithDebInfo --target FyuuRHIExamples
./build/bin/RelWithDebInfo/FyuuRHIEnumerateDevices
```

- [FyuuRHIEnumerateDevices](example/enumerate_devices/EnumerateDevices.cpp) 列出每个后端能找到的 GPU。
- [FyuuRHIHelloTriangle](example/hello_triangle/HelloTriangle.cpp) 录制图形通道并呈现到 SDL 窗口。
- [FyuuRHIHelloCompute](example/hello_compute/HelloCompute.cpp) 用计算着色器生成曼德布洛特分形。
- [FyuuRHIHelloMesh](example/hello_mesh/HelloMesh.cpp) 用 Mesh Shader 生成圆环，并为各网格块着色。
- [FyuuRHIHelloRayTracing](example/hello_ray_tracing/HelloRayTracing.cpp) 构建加速结构并追踪阴影和倒影。

### 在 macOS 上编译 Metal

在 GitHub 的 **Actions → Metal Test → Run workflow** 中选择分支。这个工作流只在手动启动时编译 FyuuRHI、HelloCompute 和 HelloTriangle。两个窗口示例都会用到 `Present`，目前 Metal 后端支持录制绘制、计算和复制命令，尚未实现窗口呈现。

## 接入应用

应用目标链接 `FyuuRHI`，编译应用和标准库模块时关闭 RTTI。

Windows 上使用 WebGPU 时，将同一份 `directx-dxc` 包中的 `dxcompiler.dll` 和 `dxil.dll` 放在可执行文件旁。图形示例会在构建时复制这两个库。

## 复制一段缓冲区数据

下面的代码把源缓冲区开头的 `size` 个字节复制到目标缓冲区。创建这两个缓冲区时，分别选用 `CopySRC` 和 `CopyDST`。示例假设你已有调度器 `scheduler`、两个缓冲区和接收完成通知的 `receiver`。

`RegisterResource()` 给每个缓冲区分配一个编号。`Access()` 告诉调度器这次会读写哪些字节，`Record()` 则写下实际的复制命令。

```cpp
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
```

调用 `start()` 后，GPU 可能还在复制。把 `operation` 保存在能活到回调开始的位置，例如当前帧的对象中。接收器会收到一次通知，`set_value()` 表示复制成功，`set_error()` 报告错误，`set_stopped()` 表示操作已取消。可以在 [HelloCompute](example/hello_compute/HelloCompute.cpp) 中看到如何一边处理窗口事件，一边等候通知。

## 在浏览器中使用 WebGPU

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

## Linux 直连显示

配置活动显示模式，绑定 `DrmPlatformHandle{master_fd, crtc_id}`，并以 `PresentationMode::FullScreen` 录制 `Present`。传入具有 master 权限的 DRM 主设备描述符，后端会在提交时复制它。请保留 master 权限和配置好的输出模式，直到调度器销毁。如果指定 `Present::fullscreen_resolution`，它必须与活动模式一致。

Vulkan 在驱动支持时一并启用 `VK_KHR_display`、`VK_EXT_direct_mode_display` 和 `VK_EXT_acquire_drm_display`。它要求该 CRTC 上有一个活动连接器，并按活动分辨率选择刷新率最接近的显示模式。

OpenGL 在首次 DRM 呈现时打开独立的 EGL display 和 context。每帧读回颜色纹理，再上传到呈现 context，原有渲染资源可继续使用。DRM 设备需要 OpenGL 4.5，以及支持 DRM 输出和 EGLStream 的 EGL 驱动。

[Apache License 2.0](LICENSE.txt)
