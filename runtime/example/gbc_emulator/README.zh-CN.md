# FyuuGBC

[English](README.md)

FyuuGBC 是桌面 Game Boy 和 Game Boy Color 模拟器，支持无 MBC 的卡带以及 MBC1、MBC2、MBC3 和 MBC5 卡带。

## 运行卡带

配置 CMake 后，在仓库根目录构建并运行 FyuuGBC。[Runtime 示例构建说明](../../README.zh-CN.md#构建和运行示例)

```sh
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuGBC
./cmake-build/runtime/bin/FyuuGBC game.gbc
```

多配置构建的可执行文件位于 `bin/RelWithDebInfo/`。Windows 上的文件名为 `FyuuGBC.exe`。

## 键位和存档

默认键位为方向键、X（A）、Z（B）、Enter（Start）、Backspace（Select）和 Esc（退出）。点击菜单栏的 **Help** 可查看当前键位，点击 **About** 可查看模拟器信息。

面板打开时游戏暂停。点击 **Close** 或按 Esc 恢复游戏。

电池备份 RAM 保存在 ROM 旁边，例如 `game.gbc.sav`。

## 全屏和配置

按 Alt+Enter 可在窗口和选定的全屏模式之间切换。以窗口模式启动时，Alt+Enter 默认进入独占全屏。

```sh
./cmake-build/runtime/bin/FyuuGBC --fullscreen_windowed game.gbc
./cmake-build/runtime/bin/FyuuGBC --fullscreen game.gbc
./cmake-build/runtime/bin/FyuuGBC --fullscreen 1280x720 game.gbc
```

`--fullscreen_windowed` 启动无边框全屏。`--fullscreen` 启动独占全屏，默认使用显示器当前分辨率。两个启动参数互斥，且会覆盖 YAML 文件中的显示模式和分辨率。

FyuuGBC 从工作目录读取 `fyuu-gbc.yaml`，文件缺失时会生成以下默认配置。

```yaml
display:
  mode: windowed
  resolution: null
keys:
  up: Up
  down: Down
  left: Left
  right: Right
  a: X
  b: Z
  start: Return
  select: Backspace
  quit: Escape
```

将 `mode` 设为 `fullscreen_windowed` 或 `fullscreen` 即可全屏启动。独占全屏时，可将 `resolution` 设为显示器支持的 `宽x高`，或保留 `null` 以使用当前分辨率。

```sh
./cmake-build/runtime/bin/FyuuGBC --config player2.yaml game.gbc
```
