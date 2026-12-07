using Microsoft.Win32.SafeHandles;
using System.Runtime.InteropServices;
using System.Runtime.CompilerServices;

namespace FyuuStudio.Runtime;

/// @brief Owns the native serialized byte buffer while Studio writes it to its chosen destination.
internal sealed class NativeWorldData : SafeHandleZeroOrMinusOneIsInvalid
{
    internal NativeWorldData(nint value) : base(true) { SetHandle(value); }
    /// @brief Awaits native notification while retaining the native operation until its bytes are transferred.
    internal static unsafe Task<NativeWorldData> SerializeAsync(nint world,byte[]? editorData=null) => NativeAwait.Start(
        (Callback, Context, Error) => { fixed(byte* data=editorData){return NativeMethods.Fyuu_WorldSerialize(world,data,(nuint)(editorData?.Length??0),Callback,Context,Error);}},
        static Operation => {
            nint data = 0;
            NativeCall.Check(Error => NativeMethods.Fyuu_WorldSerializationGetResult(Operation, out data, Error));
            return new NativeWorldData(data);
        },
        static Operation => NativeCall.Check(Operation, static (Value, Error) => NativeMethods.Fyuu_WorldSerializationDestroy(Value, Error)));
    protected override bool ReleaseHandle() => NativeMethods.Fyuu_WorldDataDestroy(handle, 0) == FyuuResult.Success;
}

/// @brief Native placement transfer with matching typed handles and copied inspection fields.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuLoadedPlacement {
    public uint Kind;
    public nint Object, DynamicObject, Camera, Light;
    public FyuuTransform Transform;
    public FyuuCamera CameraData;
    public FyuuLightSource LightData;
    public byte Visible, Active;
}

/// @brief Borrowed initial geometry and fixed capacities copied by native dynamic placement creation.
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct FyuuDynamicGeometryDescriptor {
    public FyuuGeometry Geometry;
    public uint* Indices;
    public nuint IndexCount, VertexCapacity, IndexCapacity;
}

internal static unsafe partial class NativeMethods {
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetGeometry(nint placement,in FyuuDynamicGeometryDescriptor descriptor,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryUpdateVertices(nint placement,uint attribute,void* data,nuint bytes,nuint first,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometryGetID(nint placement,out ulong ID,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryGetID(nint placement,out ulong ID,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightGetID(nint placement,out ulong ID,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryRestoreInitialGeometry(nint placement, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldPlaceDynamicGeometry(nint world, in FyuuDynamicGeometryDescriptor descriptor, in FyuuTransform transform, out nint output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetMaterial(nint placement, nint material, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldDeserialize(byte* bytes,nuint size,byte readEditorData,out nint world,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldTakeEditorData(nint world,out nint data,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldTakeLoadedPlacement(nint world, out FyuuLoadedPlacement output, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_WorldRemoveDynamicGeometry(nint placement, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetPosition(nint placement, float* position, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetRotation(nint placement, float* rotation, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetScale(nint placement, float* scale, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetVisible(nint placement, byte visible, nint error);
}
