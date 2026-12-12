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

## Linux EGL 直连显示

创建 OpenGL 实例时，将 `InstanceDescriptor::egl_drm_master_fd` 设为具有 master 权限的 DRM 主设备文件描述符。呈现前通过 DRM 设置活动显示模式。实例会复制该描述符，并使用支持 DRM 输出和 EGLStream 的 EGL 驱动。

将 `DrmPlatformHandle{crtc_id}` 绑定为呈现目标，并以 `PresentationMode::FullScreen` 录制 `Present`。CRTC 标识所选 DRM 设备上的活动显示控制器。如果指定 `Present::fullscreen_resolution`，它必须与活动显示模式一致。在销毁调度器前保持 DRM master 权限和已配置的显示模式。

[Apache License 2.0](LICENSE.txt)
