using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
namespace FyuuStudio.Runtime;

/// @brief Dimensions, null presentation window and linear clear color for an offscreen output guard.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuRenderOutputDescriptor {
    public uint Width, Height;
    public nint Window;
    public fixed float Clear[4];
    public uint ColorFormat;
}
/// @brief One active native camera rendered into a pixel viewport.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuRenderView {
    public ulong CameraID;
    public nint Output;
    public float X, Y, Width, Height;
    public nint Readback;
    public nuint ReadbackSize;
}
/// @brief Native completed view and output counts.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuRenderResult { public nuint Views, Outputs; }
/// @brief Borrowed model-space attribute streams copied during placement.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuGeometry {
    public float* Positions;
    public float* Normals;
    public nuint VertexCount;
    public uint Topology;
    public nint Next;
}
/// @brief Optional linear vertex color stream with the configuration chain prefix.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuGeometryColors {
    public FyuuConfigurationType Type;
    public nint Next;
    public float* Colors;
}
/// @brief Native model transform with a unit XYZW quaternion.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuTransform {
    public fixed float Position[3];
    public fixed float Rotation[4];
    public fixed float Scale[3];
}
/// @brief Optional UV or color stream with the native configuration prefix.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuGeometryAttribute { public FyuuConfigurationType Type; public nint Next; public float* Values; }
internal static unsafe partial class NativeMethods {
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_MaterialDestroy(nint material, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometrySetMaterial(nint geometry, nint material, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RendererCreateOutput(nint renderer, in FyuuRenderOutputDescriptor descriptor, out nint output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RenderOutputDestroy(nint output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RendererRender(nint renderer, nint world, FyuuRenderView* views, nuint count, nint callback, nint context, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RenderOperationGetResult(nint operation, out FyuuRenderResult output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_RenderOperationDestroy(nint operation, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldPlaceStaticGeometry(nint world, in FyuuGeometry geometry, in FyuuTransform transform, out nint output, nint error);
}
