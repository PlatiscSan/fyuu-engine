# FyuuStudio

FyuuStudio 是 FyuuEngine 的场景和动画编辑器。用它布置相机和灯光、雕刻地形，并为场景对象和骨骼制作动画。保存的 `.fyworld` 文件可以在 Studio 中继续编辑，也可以载入使用 FyuuRuntime 的应用。

## 构建和启动

准备 Visual Studio 2026 的 C++ 桌面开发组件、.NET 10 SDK、CMake 4.2.3 或更新版本、Ninja 和 vcpkg。将 `VCPKG_ROOT` 设为 vcpkg 安装目录，在 x64 开发者 PowerShell 中进入仓库根目录。

```powershell
cmake -S . -B cmake-build/studio -G Ninja -DCMAKE_BUILD_TYPE=Release -DFYUU_BUILD_STUDIO=ON -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build cmake-build/studio --target FyuuStudio
.\cmake-build\studio\bin\FyuuStudio\FyuuStudio.exe
```

## 编辑场景

在 **World** 面板打开 `.fyworld`，或用 **New world** 选择保存位置并设置重力和环境光。通过 **＋** 添加地形、相机或灯光，编辑后用 **Save world** 写入场景文件。

- 按住右键拖动转向，同时用 `WASD` 移动、`Q` 和 `E` 升降。中键拖动平移。要从场景相机观察，在层级中右键点击相机并选 **Use camera**。
- 选择地形并启用 **Sculpt terrain**，用左键拖动笔刷雕刻。按住 `Shift` 反向抬高或压低。[地形编辑](doc/terrain.md)

## 制作动画

在 **World** 面板选择对象，打开 **Animate**。沿时间轴调整对象变换或骨骼姿态，用 **Insert key** 记录关键帧。可以在 **Dope Sheet** 整理关键帧，在 **Timing curves** 调整插值。[动画编辑](doc/animation-editor.md)

保存场景时，动作随 `.fyworld` 一起保存。用 **Save action…** 单独导出 `.animation.json`，在其他场景中通过 **Load action…** 复用动作。

[MIT 许可证](../LICENSE.txt)
