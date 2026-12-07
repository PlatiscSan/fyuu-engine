using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
namespace FyuuStudio.Runtime;

internal enum FyuuResult : uint { Success = 0, InvalidArgument = 1, LogicError = 2, BadAlloc = 5, RuntimeError = 9, OutOfRange = 10, LengthError = 11, DomainError = 12, OverflowError = 13, UnderflowError = 14, RangeError = 15, SystemError = 16, Exception = 17, UnknownError = 255 }
internal enum FyuuRenderBackend { Default, Direct3D12, Vulkan, OpenGL, WebGPU, Metal }
/// @brief Physical-device selection strategy within the requested backend.
internal enum FyuuDeviceSelectionPolicy { PreferPerformance = 0, PreferIntegrated = 1, MostDedicatedMemory = 2, MostFeatures = 3, PreferVendor = 4, RequireCapabilities = 5 }
/// @brief Optional shader stages an adapter may expose; byte matches the native C bool layout.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuDeviceCapabilities { public byte MeshShader, TaskShader, RayTracingPipeline, AccelerationStructure; }
/// @brief Native tagged device selection; only the union member selected by Policy is read.
[StructLayout(LayoutKind.Explicit, Size = 8)]
internal struct FyuuDeviceSelection
{
    [FieldOffset(0)] public FyuuDeviceSelectionPolicy Policy;
    [FieldOffset(4)] public uint VendorId;
    [FieldOffset(4)] public FyuuDeviceCapabilities RequiredCapabilities;
}
/// @brief Optional subsystem initialization bits; zero requests no optional subsystems.
[Flags]
internal enum FyuuSubsystem : uint { Log = 1u << 0, Physics = 1u << 1, Animation = 1u << 2, Script = 1u << 3, Asset = 1u << 4 }
/// @brief Language bits for the optional Script subsystem.
[Flags]
internal enum FyuuScriptLanguage : uint { Lua = 1u << 0, AngelScript = 1u << 1 }
/// @brief Concrete configuration tags, independent of subsystem enable bits.
internal enum FyuuConfigurationType : uint { Log = 1, GeometryUV = 2, GeometryColors = 3, GeometryTangents = 4, Physics = 6, Animation = 7, Script = 8 }
/// @brief Fixed log-source identifiers; they do not enable subsystems.
internal enum FyuuLogSource : uint { Log, Runtime, Rhi }
[StructLayout(LayoutKind.Sequential)]
internal readonly struct Fyuu_StringView(nint str, nuint length)
{
    public readonly nint Str = str; public readonly nuint Length = length;
    public override string ToString() => Str == 0 || Length == 0 ? string.Empty : Marshal.PtrToStringUTF8(Str, checked((int)Length)) ?? string.Empty;
}
/// @brief Native environment union; texture pointers are borrowed only for the documented call or World lifetime.
[StructLayout(LayoutKind.Explicit, Size = 56)]
internal unsafe struct FyuuEnvironment
{
    [FieldOffset(0)] public uint Kind;
    [FieldOffset(8)] public fixed float SkyRadiance[3];
    [FieldOffset(20)] public fixed float GroundRadiance[3];
    [FieldOffset(8)] public uint Width;
    [FieldOffset(12)] public uint Height;
    [FieldOffset(16)] public uint Format;
    [FieldOffset(24)] public nint Pixels;
    [FieldOffset(32)] public nuint PixelSize;
    [FieldOffset(40)] public uint MipLevels;
    [FieldOffset(48)] public float Intensity;
    [FieldOffset(52)] public float Rotation;
}
/// @brief Explicit World environment copied by native creation.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuWorldDescriptor
{
    public fixed float Gravity[3];
    public FyuuEnvironment Environment;
    public float ChunkSize;
}
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuErrorBuffer { public nint Data; public nuint Capacity, Length; }
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuVersion { public byte Variant, Major, Minor, Patch; public override string ToString() => $"{Major}.{Minor}.{Patch}"; }
/// @brief Process-wide identity and configuration; mirrors Fyuu_RuntimeDescriptor without host callbacks.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuRuntimeDescriptor
{
    public Fyuu_StringView ApplicationName; public FyuuVersion ApplicationVersion;
    public FyuuSubsystem Subsystems;
    public nint Next;
}
/// @brief Logging configuration; matches the native type/next prefix without size or subsystem fields.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuLogOptions
{
    public FyuuConfigurationType Type;
    public nint Next;
    public nint Channels;
    public nuint ChannelCount;
}
/// @brief Selects at least one language when Script is enabled directly or through Asset.
/// @note Enabled scripting defaults to Lua when this node is absent.
/// @note Lua reads its search paths when selected. Zero-length views preserve Lua defaults.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuScriptOptions
{
    public FyuuConfigurationType Type;
    public nint Next;
    public FyuuScriptLanguage Languages;
    public Fyuu_StringView LuaModuleSearchPath;
    public Fyuu_StringView LuaNativeModuleSearchPath;
}
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuCamera
{
    public fixed float Position[3]; public fixed float Rotation[4]; public int Projection;
    public float VerticalFieldOfView, OrthographicVerticalSize, NearPlane, FarPlane;
}
/// @brief Host elapsed time through native render completion; this is not a GPU timestamp.
internal struct FyuuFrameTimings { public double RenderMs; public double SubmitMs; }
/// @brief Exact native light ABI; linear RGB, intensity, range and radian cone angles.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuLightSource { public uint Type; public fixed float Color[3]; public float Intensity, Range, InnerAngle, OuterAngle; }

internal static unsafe partial class NativeMethods
{
    private const string Library = "FyuuEngine";
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldSerialize(nint world,byte* editorData,nuint editorSize,nint callback,nint context,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldSerializationGetResult(nint operation, out nint output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldSerializationDestroy(nint operation, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldDataGetBytes(NativeWorldData data, out nint bytes, out nuint size, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldDataDestroy(nint data, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldPlaceLight(nint world, float* position, float* rotation, in FyuuLightSource source, out nint output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldRemoveLight(nint light, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightSetPosition(nint light, float* position, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightSetRotation(nint light, float* rotation, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightSetLight(nint light, in FyuuLightSource source, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightSetEnabled(nint light, byte enabled, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_CreateRuntime(in FyuuRuntimeDescriptor descriptor, out nint runtime, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_DestroyRuntime(nint runtime, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RendererGetBackend(nint renderer, out FyuuRenderBackend output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RendererCreate(FyuuRenderBackend backend, in FyuuDeviceSelection selection, out nint output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RendererDestroy(nint renderer, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldCreate(in FyuuWorldDescriptor descriptor, out nint output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldGetChunkSize(nint world,out float size,nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldGetGravity(nint world, nint gravity, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldGetEnvironment(nint world, out FyuuEnvironment environment, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldSetGravity(nint world, nint gravity, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldSetEnvironment(nint world, in FyuuEnvironment environment, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldClear(nint world, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldDestroy(nint world, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldRemoveStaticGeometry(nint placement, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometrySetPosition(nint placement, float* position, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometrySetRotation(nint placement, float* rotation, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometrySetScale(nint placement, float* scale, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometrySetVisible(nint placement, byte visible, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldPlaceCamera(nint world, out nint output, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldRemoveCamera(nint camera, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraActivate(nint camera, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraDeactivate(nint camera, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraIsActive(nint camera, out byte output, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraGetID(nint camera, out ulong output, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraSetPosition(nint camera, float* position, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraSetRotation(nint camera, float* rotation, nint error);
    [LibraryImport(Library)]
    [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraSetProjection(nint camera, in FyuuCamera projection, nint error);
}
