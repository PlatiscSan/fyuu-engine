# FyuuGBC

[简体中文](README.zh-CN.md)

FyuuGBC is a desktop Game Boy and Game Boy Color emulator. It supports cartridges without a memory bank controller and cartridges using MBC1, MBC2, MBC3, or MBC5.

## Run a cartridge

Configure CMake, then build and run FyuuGBC from the repository root. [Runtime example setup](../../README.md#build-and-run-the-examples)

```sh
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuGBC
./cmake-build/runtime/bin/FyuuGBC game.gbc
```

Multi-config builds put the executable in `bin/RelWithDebInfo/`. The executable is named `FyuuGBC.exe` on Windows.

## Controls and saves

The default controls are the arrow keys, X (A), Z (B), Enter (Start), Backspace (Select), and Esc (quit). Right-click the game screen to see the current bindings.

FyuuGBC loads bindings from `fyuu-gbc.json` in the working directory and creates it with the default bindings if needed.

```sh
./cmake-build/runtime/bin/FyuuGBC --config player2.json game.gbc
```

Battery-backed RAM is saved beside the ROM, for example as `game.gbc.sav`.
