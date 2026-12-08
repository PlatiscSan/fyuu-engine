# Walking Simulator

[简体中文](README.zh-CN.md)

Explore an endless meadow and forest on foot. The terrain, vegetation, and collision geometry stream in around you. Use the same seed to revisit the same landscape.

## Start walking

Configure CMake, then build and run from the repository root. [Runtime example setup](../../README.md#build-and-run-the-examples)

```sh
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuWalkingSimulator
./cmake-build/runtime/bin/FyuuWalkingSimulator --seed 12345
```

Multi-config builds put the executable in `bin/RelWithDebInfo/`. The executable is named `FyuuWalkingSimulator.exe` on Windows.

Left-click the window to look around with the mouse. Walk with WASD or the arrow keys and hold Shift to walk faster. Esc releases mouse capture while active and exits when the mouse is free.

## Android

Point the SDL Android project's Gradle build at the repository's root CMake project. Package the `libmain.so` built by `FyuuWalkingSimulator`, SDL3, and the required native libraries. [Android manifest](android/AndroidManifest.xml)

Use the left half of the touchscreen to walk and the right half to look around.
