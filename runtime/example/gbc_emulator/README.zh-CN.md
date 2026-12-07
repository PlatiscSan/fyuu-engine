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

默认键位为方向键、X（A）、Z（B）、Enter（Start）、Backspace（Select）和 Esc（退出）。右键点击画面可查看当前键位。

FyuuGBC 从工作目录的 `fyuu-gbc.json` 读取键位，文件缺失时会生成默认配置。

```sh
./cmake-build/runtime/bin/FyuuGBC --config player2.json game.gbc
```

电池备份 RAM 保存在 ROM 旁边，例如 `game.gbc.sav`。
