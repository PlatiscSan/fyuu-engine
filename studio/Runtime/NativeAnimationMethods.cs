using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace FyuuStudio.Runtime;

/// @brief Current animation C ABI layouts; arrays are borrowed only during native construction.
[StructLayout(LayoutKind.Sequential)]
internal struct NativeAnimationKey { public float Time; public FyuuTransform Transform; }
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeAnimationTrack { public NativeAnimationKey* Keys; public nuint Count; }
[StructLayout(LayoutKind.Sequential)]
internal struct NativeIKLink {
    public uint Joint; public byte Limited;
    public float MinimumX,MinimumY,MinimumZ,MaximumX,MaximumY,MaximumZ;
}
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeJointConstraint {
    public int Order,AppendParent; public float AppendRatio; public byte AppendRotation,AppendTranslation,AppendLocal,AfterPhysics;
    public float FixedX,FixedY,FixedZ; public int IKTarget; public uint Iterations; public float AngleLimit;
    public NativeIKLink* Links; public nuint LinkCount;
}
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeAnimationClipDescriptor {
    public float Duration; public NativeAnimationTrack* Tracks; public nuint Count;
    public int* Parents; public float* InverseBind;
    public FyuuTransform* RestPose; public NativeJointConstraint* Constraints;
    public NativePropertyTrack* Properties; public nuint PropertyCount;
    public NativeMorph* Morphs; public nuint MorphCount;
    public NativeRigidBody* RigidBodies; public nuint RigidBodyCount;
    public NativeRigidJoint* RigidJoints; public nuint RigidJointCount;
    public float* Gravity;
}
[StructLayout(LayoutKind.Sequential)]
internal struct NativeAnimationPlayback { public float Speed; public byte Loop, Playing,Physics; }
[StructLayout(LayoutKind.Sequential)]
internal struct NativeScalarKey { public float Time,Value; }
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativePropertyTrack { public int Property; public uint Target; public NativeScalarKey* Keys; public nuint Count; }
[StructLayout(LayoutKind.Sequential)]
internal struct NativeMorphBone { public uint Joint; public float X,Y,Z,QX,QY,QZ,QW; }
[StructLayout(LayoutKind.Sequential)]
internal struct NativeMorphGroup { public uint Morph; public float Weight; }
[StructLayout(LayoutKind.Sequential)]
internal struct NativeMorphVertex { public uint Morph,Vertex; public float X,Y,Z,U,V; }
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeMorph {
    public Fyuu_StringView Name; public int Type;
    public NativeMorphBone* Bones; public nuint BoneCount;
    public NativeMorphGroup* Groups; public nuint GroupCount;
}
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeRigidBody {
    public int Joint; public uint Group,Mask,Shape,Motion;
    public fixed float Size[3]; public FyuuTransform Bind;
    public float Mass,LinearDamping,AngularDamping,Restitution,Friction;
}
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeRigidJoint {
    public uint First,Second; public FyuuTransform Frame;
    public fixed float TranslationMin[3],TranslationMax[3],RotationMin[3],RotationMax[3],LinearSpring[3],AngularSpring[3];
}
[StructLayout(LayoutKind.Sequential)]
internal unsafe struct NativeSkinningInfluence { public fixed uint Joints[4]; public fixed float Weights[4]; }

internal static unsafe partial class NativeMethods {
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationClipCreate(in NativeAnimationClipDescriptor descriptor, out nint clip, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationClipDestroy(nint clip, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerCreate(nint clip, in NativeAnimationPlayback options, out nint player, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerDestroy(nint player, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerPlay(nint player, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerPause(nint player, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerSeek(nint player, float seconds, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerGetTime(nint player, out float seconds, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerGetMorphWeight(nint player,uint morph,out float weight,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerGetPose(nint player, out nint pose, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerSetPoseOverride(nint player,uint joint,in FyuuTransform transform,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPlayerClearPoseOverride(nint player,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPoseGetJoint(nint pose, nuint index, out FyuuTransform transform, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static unsafe partial FyuuResult Fyuu_AnimationPoseCopyJoints(nint pose,FyuuTransform* transforms,nuint count,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationPoseDestroy(nint pose, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationBindingCreate(nint player,nint skinning,out nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryGetSkinning(nint placement,out nint skinning,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationBindingDestroy(nint binding, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometryGetTransformAnimation(nint placement,out nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryGetTransformAnimation(nint placement,out nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraGetTransformAnimation(nint placement,out nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightGetTransformAnimation(nint placement,out nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryGetAnimation(nint placement,out nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationBindingGetPlayer(nint binding,out nint player,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometrySetTransformAnimation(nint placement,nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedStaticGeometryGetTransform(nint placement,out FyuuTransform transform,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetTransformAnimation(nint placement,nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryGetTransform(nint placement,out FyuuTransform transform,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraSetTransformAnimation(nint placement,nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedCameraGetTransform(nint placement,out FyuuTransform transform,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightSetTransformAnimation(nint placement,nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedLightGetTransform(nint placement,out FyuuTransform transform,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_AnimationTransformBindingCreate(nint player,uint track,out nint binding,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometrySetAnimation(nint placement, nint binding, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_PlacedDynamicGeometryClearAnimation(nint placement, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningGetCounts(nint skinning, out nuint joints, out nuint vertices, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningGetJoint(nint skinning, nuint index, out Fyuu_StringView name, out int parent, out FyuuTransform rest, float* inverseBind, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningGetConstraint(nint skinning, nuint index, out NativeJointConstraint constraint, NativeIKLink* links, nuint count, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningGetDeformationCounts(nint skinning,out nuint morphs,out nuint vertices,out nuint bodies,out nuint joints,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningGetMorph(nint skinning,nuint index,out NativeMorph morph,NativeMorphBone* bones,nuint boneCount,NativeMorphGroup* groups,nuint groupCount,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningCopyMorphVertices(nint skinning,NativeMorphVertex* vertices,nuint count,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningCopyRigidBodies(nint skinning,NativeRigidBody* bodies,nuint count,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningCopyRigidJoints(nint skinning,NativeRigidJoint* joints,nuint count,nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningCopyInfluences(nint skinning, NativeSkinningInfluence* output, nuint count, nint error);
    [LibraryImport(Library)] [UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])]
    internal static partial FyuuResult Fyuu_GeometrySkinningDestroy(nint skinning, nint error);
}
