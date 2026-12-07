# 散步模拟器

这是一个第一人称散步示例。你可以沿土路穿过树林，走过草坡和风车。默认每次启动都会生成新地形。给 `--seed` 传入同一个数字，就能回到同一片地形。

## 开始散步

按[示例构建说明](../../README.zh-CN.md#构建和运行示例)配置 CMake。在单配置构建中，可执行文件位于 `bin/`。

```powershell
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuWalkingSimulator
.\cmake-build\runtime\bin\RelWithDebInfo\FyuuWalkingSimulator.exe --seed 12345
```

左键点击窗口后，移动鼠标环顾。用 WASD 或方向键行走，按住 Shift 快走。鼠标捕获时，第一次按 Esc 释放鼠标，再按一次退出。

## Android

在 SDL Android 工程中使用本示例的 [AndroidManifest.xml](android/AndroidManifest.xml)，并将仓库根目录的 CMake 工程接入 Gradle。打包 `FyuuWalkingSimulator` 生成的 `libmain.so`、SDL3 和所需的原生库。触屏左半边用于行走，右半边用于环顾。
