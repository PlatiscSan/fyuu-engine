# FyuuRuntime

[English](README.md) · [API 参考](https://platiscsan.github.io/fyuu-engine/runtime/zh-CN/html/) · [C 接口](../include/fyuu_runtime.h)

FyuuRuntime 为 FyuuEngine 应用提供场景载入和渲染、刚体仿真、骨骼动画以及脚本化资源包。

## 构建和运行示例

使用支持模块的 C++23 编译器、CMake 4.2.3 或更新版本和 vcpkg，在仓库根目录运行以下命令。

```sh
cmake -S . -B cmake-build/runtime -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_BUILD_EXAMPLES=ON
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuRuntimeExamples
```

- 用第一人称相机探索程序生成的地形，行走时使用刚体碰撞。[散步模拟器](example/walking_simulator/README.zh-CN.md)
- 在桌面应用中运行 GB 和 GBC 卡带，并用 Runtime 呈现画面。[FyuuGBC](example/gbc_emulator/README.zh-CN.md)

## 接入应用

应用目标链接 `FyuuEngine`，编译应用和标准库模块时关闭 RTTI。

```cpp
import fyuu_engine;

fyuu_engine::Runtime runtime({.application_name = "MyApp"});
auto renderer = runtime.CreateRenderer(fyuu_engine::RenderBackend::Unknown);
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

在应用的协程中提交帧。

```cpp
auto const result = co_await renderer.Render(world, views);
```


[MIT 许可证](../LICENSE.txt)
