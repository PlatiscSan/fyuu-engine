using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

namespace FyuuStudio.Runtime;

/// @brief Owns the temporary material handle; the terrain placement retains the immutable GPU-normal shading definition.
internal sealed class NativeTerrainMaterial:SafeHandleZeroOrMinusOneIsInvalid {
    private const string Shader="""
        struct Input { float3 position : POSITION; float3 normal : NORMAL; float4 color : COLOR0; };
        struct Constants { float4x4 model_view_projection; float4 model_rows[3]; };
        [[vk::push_constant]] ConstantBuffer<Constants> transforms;
        struct Output { float4 position : SV_Position; float3 normal : TEXCOORD0; float4 color : COLOR0; };
        [shader("vertex")]
        Output vertex_main(Input input) {
            Output result;
            result.position=mul(transforms.model_view_projection,float4(input.position,1.0));
            float3 a=float3(transforms.model_rows[0].x,transforms.model_rows[1].x,transforms.model_rows[2].x);
            float3 b=float3(transforms.model_rows[0].y,transforms.model_rows[1].y,transforms.model_rows[2].y);
            float3 c=float3(transforms.model_rows[0].z,transforms.model_rows[1].z,transforms.model_rows[2].z);
            float determinant=dot(a,cross(b,c));
            result.normal=determinant!=0.0?(cross(b,c)*input.normal.x+cross(c,a)*input.normal.y+cross(a,b)*input.normal.z)/determinant:float3(0.0);
            result.color=input.color;
            return result;
        }
        [shader("fragment")]
        float4 fragment_main(Output input) : SV_Target0 {
            float magnitude=dot(input.normal,input.normal);
            float3 normal=magnitude>0.0?input.normal*rsqrt(magnitude):float3(0.0,0.0,1.0);
            float light=0.25+0.75*max(0.0,dot(normal,normalize(float3(-0.4,-0.6,1.0))));
            return float4(input.color.rgb*light,input.color.a);
        }
        """;
    internal unsafe NativeTerrainMaterial():base(true){
        var source=Encoding.UTF8.GetBytes(Shader);var vertex=Encoding.UTF8.GetBytes("vertex_main");var fragment=Encoding.UTF8.GetBytes("fragment_main");
        fixed(byte* code=source,vs=vertex,fs=fragment){
            uint* attributes=stackalloc uint[]{0,1,3};
            var descriptor=new FyuuMaterialDescriptor{Source=new((nint)code,(nuint)source.Length),Geometry=new(){Vertex=new((nint)vs,(nuint)vertex.Length)},Fragment=new((nint)fs,(nuint)fragment.Length),Attributes=(nint)attributes,AttributeCount=3};
            nint material=0;NativeCall.Check(Error=>NativeMethods.Fyuu_MaterialCreate(in descriptor,out material,Error));SetHandle(material);
        }
    }
    protected override bool ReleaseHandle()=>NativeMethods.Fyuu_MaterialDestroy(handle,0)==FyuuResult.Success;
}

/// @brief Matches the public C material descriptor; textures are absent in the initial terrain material.
[StructLayout(LayoutKind.Sequential)]
internal struct FyuuMaterialDescriptor {
    public Fyuu_StringView Source,Fragment;
    public nint Attributes;
    public nuint AttributeCount;
    public nint Textures;
    public nuint TextureCount;
    public uint CullMode;
    public uint StageKind;
    public FyuuMaterialGeometryStage Geometry;
}
/// @brief Discriminated native Vertex/Mesh union; Vertex is the default stage kind.
[StructLayout(LayoutKind.Explicit)]
internal struct FyuuMaterialGeometryStage {
    [FieldOffset(0)] public Fyuu_StringView Vertex;
    [FieldOffset(0)] public Fyuu_StringView Mesh;
    [FieldOffset(16)] public Fyuu_StringView Task;
    [FieldOffset(32)] public uint TrianglesPerGroup;
}
internal static partial class NativeMethods {
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs=[typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_MaterialCreate(in FyuuMaterialDescriptor descriptor,out nint material,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs=[typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetMaterial(nint placement,NativeTerrainMaterial material,nint error);
}
