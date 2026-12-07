# FyuuGBC

用 FyuuGBC 在桌面上运行 GB 和 GBC 卡带。支持无银行控制器的卡带和 MBC1、MBC2、MBC3、MBC5。右键点击画面查看键位，按 Esc 退出。

## 启动

按[示例构建说明](../../README.zh-CN.md#构建和运行示例)配置 CMake。将 `demo.gbc` 换成卡带 ROM 的路径。

```powershell
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuGBC
.\cmake-build\runtime\bin\RelWithDebInfo\FyuuGBC.exe demo.gbc
```

在 Linux 和 macOS 上，可执行文件位于构建目录的 `bin/FyuuGBC`。

## 键位和存档

首次启动时，FyuuGBC 在工作目录生成 `fyuu-gbc.json`。直接编辑这份配置即可自定义键位，也可通过 `--config player2.json` 选用另一份配置。

带电池的卡带会把 RAM 保存到 ROM 旁边，例如 `demo.gbc.sav`。

[Pan Docs](https://github.com/gbdev/pandocs) · [SM83 指令表](https://gbdev.io/gb-opcodes/optables/)
