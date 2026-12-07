# FyuuRHI

[English](README.md) · [API 参考](https://platiscsan.github.io/fyuu-engine/zh-CN/html/)

FyuuRHI 是 C++23 渲染硬件接口，支持通过 Direct3D 12、Vulkan、OpenGL、Metal 和 WebGPU 提交 GPU 工作。应用用 Slang 着色器创建管线，再把绘制、计算派发、光线追踪和呈现录入命令图。调度器根据节点依赖和资源访问声明安排执行与同步。

## 构建和运行示例

使用支持模块的 C++23 编译器、CMake 3.28 或更新版本和 vcpkg，在 FyuuRHI 源码目录运行以下命令。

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
