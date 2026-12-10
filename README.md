# FyuuEngine

[简体中文](README.zh-CN.md) · [API reference](https://platiscsan.github.io/fyuu-engine/)

FyuuEngine is a C++23 engine for graphics and simulation. Applications can create scenes, render camera views, simulate rigid bodies, and play skeletal animations.

## Components

- Add scenes, rendering, simulation, and asset packages to an application. [FyuuRuntime](runtime/README.md)
- Create, open, and save `.fyworld` files in the desktop application. [FyuuStudio](studio)
- Write Slang shaders and submit GPU work through a command graph. [FyuuRHI](lib/fyuu_rhi/README.md)

## Regenerate the C# bindings

Use the .NET 11 SDK and run these commands from the repository root in an x64 Developer PowerShell.

```powershell
dotnet tool restore
dotnet tool run ClangSharpPInvokeGenerator "@studio/generate-bindings.rsp" --output studio/Interop/FyuuNative.g.cs
```

## Build and run the examples

Use a C++23 compiler with module support, CMake 4.2.3 or later, and vcpkg. Run these commands from the repository root.

```sh
git submodule update --init --recursive
cmake -S . -B cmake-build/runtime -DCMAKE_TOOLCHAIN_FILE=path/to/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFYUU_BUILD_EXAMPLES=ON
cmake --build cmake-build/runtime --config RelWithDebInfo --target FyuuRuntimeExamples
```

- Explore procedurally generated terrain with a first-person camera. [Walking simulator](runtime/example/walking_simulator/README.md)
- Run GB and GBC cartridges on the desktop. [FyuuGBC](runtime/example/gbc_emulator/README.md)

[License](LICENSE.txt)
