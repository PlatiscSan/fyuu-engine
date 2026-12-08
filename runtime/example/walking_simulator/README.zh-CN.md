# 散步模拟器

[English](README.md)

在没有固定边界的草地和树林里散步。地形、植被和碰撞会随你移动而加载。使用相同的种子可以回到同一片地形。

## 开始散步

配置 CMake 后，在仓库根目录构建并运行。[Runtime 示例构建说明](../../README.zh-CN.md#构建和运行示例)

```sh
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuWalkingSimulator
./cmake-build/runtime/bin/FyuuWalkingSimulator --seed 12345
```

多配置构建的可执行文件位于 `bin/RelWithDebInfo/`。Windows 上的文件名为 `FyuuWalkingSimulator.exe`。

左键点击窗口后，移动鼠标环顾。用 WASD 或方向键行走，按住 Shift 快走。鼠标被捕获时按 Esc 释放鼠标，鼠标自由时按 Esc 退出。

## Android

在 SDL Android 工程的 Gradle 构建中接入仓库根目录的 CMake 工程。打包 `FyuuWalkingSimulator` 生成的 `libmain.so`、SDL3 和所需的原生库。[Android 清单](android/AndroidManifest.xml)

触屏左半边用于行走，右半边用于环顾。
