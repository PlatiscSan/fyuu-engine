# FyuuRHI

[English](README.md) · [API 参考](https://platiscsan.github.io/fyuu-engine/zh-CN/html/)

FyuuRHI 是 FyuuEngine 的 C++23 渲染硬件接口。应用用 Slang 编写着色器，将绘制、计算、光线追踪和呈现记录到命令图中。调度器根据节点依赖和资源访问安排 GPU 工作并处理同步。

后端包括 Direct3D 12、Vulkan、OpenGL、Metal 和 WebGPU。

## 画一个三角形

使用支持 C++23 模块的编译器、CMake 4.2.3 或更新版本和 vcpkg。在仓库根目录运行以下命令，填入本机的 vcpkg 工具链路径。

```sh
git submodule update --init -- lib/fyuu_rhi/external/metal-cpp
cmake -S lib/fyuu_rhi -B cmake-build/rhi --toolchain path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_RHI_BUILD_EXAMPLES=ON
cmake --build cmake-build/rhi --config RelWithDebInfo --target FyuuRHIExamples
./cmake-build/rhi/bin/RelWithDebInfo/FyuuRHIHelloTriangle
```

这个示例展示如何创建图形管线、记录绘制命令，并将结果呈现到窗口。[Hello Triangle](example/hello_triangle/HelloTriangle.cpp)

- 列出各后端识别到的适配器。[设备枚举](example/enumerate_devices/EnumerateDevices.cpp)
- 用 Mesh Shader 生成圆环，标出各网格块的边界。[Hello Mesh](example/hello_mesh/HelloMesh.cpp)
- 追踪两个方块在棋盘地面上的阴影和倒影。[Hello Ray Tracing](example/hello_ray_tracing/HelloRayTracing.cpp)
- 用计算着色器生成曼德布洛特分形。[Hello Compute](example/hello_compute/HelloCompute.cpp)

## 接入应用

链接 CMake 目标 `FyuuRHI`，在 C++ 中写 `import fyuu_rhi;`。[使用指南](doc/mainpage.zh-CN.dox)

[Apache License 2.0](LICENSE.txt)
