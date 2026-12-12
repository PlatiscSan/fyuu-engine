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

The default controls are the arrow keys, X (A), Z (B), Enter (Start), Backspace (Select), and Esc (quit). Select **Help** in the menu bar to see the current bindings or **About** for emulator information.

The game pauses while a panel is open. Select **Close** or press Esc to resume.

Battery-backed RAM is saved beside the ROM, for example as `game.gbc.sav`.

## Fullscreen and configuration

Press Alt+Enter to switch between windowed mode and the selected fullscreen mode. A windowed startup defaults to exclusive fullscreen when you press Alt+Enter.

```sh
./cmake-build/runtime/bin/FyuuGBC --fullscreen_windowed game.gbc
./cmake-build/runtime/bin/FyuuGBC --fullscreen game.gbc
./cmake-build/runtime/bin/FyuuGBC --fullscreen 1280x720 game.gbc
```

`--fullscreen_windowed` uses borderless fullscreen. `--fullscreen` uses exclusive fullscreen and defaults to the display’s current resolution. The two flags are mutually exclusive and override both display settings in the YAML file.

FyuuGBC loads `fyuu-gbc.yaml` from the working directory and creates it with these defaults if needed.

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

Set `mode` to `fullscreen_windowed` or `fullscreen` to start in fullscreen. For exclusive fullscreen, set `resolution` to a supported `WIDTHxHEIGHT` value or leave it at `null` to use the current display resolution.

```sh
./cmake-build/runtime/bin/FyuuGBC --config player2.yaml game.gbc
```
