# FyuuEngine

[English](README.md) · [API 参考](https://platiscsan.github.io/fyuu-engine/)

FyuuEngine 是 C++23 图形与仿真引擎。应用可以创建场景、渲染相机视图，并运行刚体仿真和骨骼动画。用 FyuuStudio 制作的场景可以保存为 `.fyworld`，再载入应用。

## 组件

- 把场景、渲染、仿真和资源包接入应用。[FyuuRuntime](runtime/README.zh-CN.md)
- 编辑场景、雕刻地形和制作动画。[FyuuStudio](studio/README.md)
- 编写 Slang 着色器并通过命令图提交 GPU 工作。[FyuuRHI](lib/fyuu_rhi/README.zh-CN.md)

## 构建和运行示例

使用支持模块的 C++23 编译器、CMake 4.2.3 或更新版本和 vcpkg，在仓库根目录运行以下命令。

```sh
git submodule update --init --recursive
cmake -S . -B cmake-build/runtime -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_BUILD_EXAMPLES=ON
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuRuntimeExamples
```

- 用第一人称相机探索程序生成的地形。[散步模拟器](runtime/example/walking_simulator/README.zh-CN.md)
- 在桌面上运行 GB 和 GBC 卡带。[FyuuGBC](runtime/example/gbc_emulator/README.zh-CN.md)

[许可证](LICENSE.txt)
