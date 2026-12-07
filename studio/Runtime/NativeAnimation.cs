using System.Numerics;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace FyuuStudio.Runtime;

/// @brief Editable joint-local TRS, independent of native buffers and coordinate display conventions.
internal readonly record struct AnimationTransform(Vector3 Position, Quaternion Rotation, Vector3 Scale) {
    internal static AnimationTransform Identity => new(Vector3.Zero, Quaternion.Identity, Vector3.One);
    internal static unsafe AnimationTransform From(FyuuTransform value) => new(new(value.Position[0],value.Position[1],value.Position[2]),
        new(value.Rotation[0],value.Rotation[1],value.Rotation[2],value.Rotation[3]),new(value.Scale[0],value.Scale[1],value.Scale[2]));
    internal unsafe FyuuTransform Native() {
        var result = new FyuuTransform();
        result.Position[0]=Position.X;result.Position[1]=Position.Y;result.Position[2]=Position.Z;
        result.Rotation[0]=Rotation.X;result.Rotation[1]=Rotation.Y;result.Rotation[2]=Rotation.Z;result.Rotation[3]=Rotation.W;
        result.Scale[0]=Scale.X;result.Scale[1]=Scale.Y;result.Scale[2]=Scale.Z;
        return result;
    }
}
internal sealed record RigJoint(string Name, int Parent, AnimationTransform Rest, float[] InverseBind);

/// @brief Retains native immutable weights without keeping a second managed weight array resident.
internal sealed class NativeRig : SafeHandleZeroOrMinusOneIsInvalid {
    internal RigJoint[] Joints { get; }
    internal int VertexCount { get; }
    internal NativeJointConstraint[] Constraints { get; }
    internal NativeIKLink[][] IKLinks { get; }
    internal NativeMorph[] Morphs {get;}
    internal string[] MorphNames {get;}
    internal string[] SupportedMorphNames {get;}
    internal NativeMorphBone[][] MorphBones {get;}
    internal NativeMorphGroup[][] MorphGroups {get;}
    internal NativeRigidBody[] RigidBodies {get;}
    internal NativeRigidJoint[] RigidJoints {get;}
    private readonly int _morphVertexCount;
    private unsafe NativeRig(nint value) : base(true) {
        SetHandle(value);
        try {
            nuint count=0,vertices=0;
            NativeCall.Check(Error=>NativeMethods.Fyuu_GeometrySkinningGetCounts(handle,out count,out vertices,Error));
            VertexCount=checked((int)vertices); Joints=new RigJoint[checked((int)count)];
            Constraints=new NativeJointConstraint[Joints.Length];IKLinks=new NativeIKLink[Joints.Length][];
            for(var index=0;index<Joints.Length;++index) {
                var matrix=new float[16]; Fyuu_StringView name=default;int parent=0;FyuuTransform rest=default;
                NativeCall.Check(Error=>{fixed(float* data=matrix){return NativeMethods.Fyuu_GeometrySkinningGetJoint(handle,(nuint)index,out name,out parent,out rest,data,Error);}});
                Joints[index]=new(name.ToString(),parent,AnimationTransform.From(rest),matrix);
                NativeJointConstraint constraint=default;
                NativeCall.Check(Error=>NativeMethods.Fyuu_GeometrySkinningGetConstraint(handle,(nuint)index,out constraint,null,0,Error));
                var links=new NativeIKLink[checked((int)constraint.LinkCount)];
                if(links.Length>0){NativeCall.Check(Error=>{fixed(NativeIKLink* data=links){return NativeMethods.Fyuu_GeometrySkinningGetConstraint(handle,(nuint)index,out constraint,data,(nuint)links.Length,Error);}});}
                constraint.Links=null;
                Constraints[index]=constraint;IKLinks[index]=links;
            }
            nuint morphs=0,deltas=0,bodies=0,joints=0;
            NativeCall.Check(Error=>NativeMethods.Fyuu_GeometrySkinningGetDeformationCounts(handle,out morphs,out deltas,out bodies,out joints,Error));
            Morphs=new NativeMorph[checked((int)morphs)];MorphNames=new string[Morphs.Length];MorphBones=new NativeMorphBone[Morphs.Length][];MorphGroups=new NativeMorphGroup[Morphs.Length][];_morphVertexCount=checked((int)deltas);
            for(var index=0;index<Morphs.Length;++index){
                NativeMorph morph=default;NativeCall.Check(Error=>NativeMethods.Fyuu_GeometrySkinningGetMorph(handle,(nuint)index,out morph,null,0,null,0,Error));
                var boneOffsets=new NativeMorphBone[checked((int)morph.BoneCount)];var groupOffsets=new NativeMorphGroup[checked((int)morph.GroupCount)];
                NativeCall.Check(Error=>{fixed(NativeMorphBone* boneData=boneOffsets)fixed(NativeMorphGroup* groupData=groupOffsets){return NativeMethods.Fyuu_GeometrySkinningGetMorph(handle,(nuint)index,out morph,boneData,(nuint)boneOffsets.Length,groupData,(nuint)groupOffsets.Length,Error);}});
                morph.Bones=null;morph.Groups=null;Morphs[index]=morph;MorphNames[index]=morph.Name.ToString();MorphBones[index]=boneOffsets;MorphGroups[index]=groupOffsets;
            }
            var visited=new byte[Morphs.Length];var supported=new bool[Morphs.Length];
            bool Supported(int index){
                if(index<0||index>=Morphs.Length||visited[index]==1){throw new InvalidDataException("Morph groups contain an invalid reference or cycle.");}
                if(visited[index]==2){return supported[index];}visited[index]=1;
                var available=Morphs[index].Type is >=0 and <=3;
                foreach(var group in MorphGroups[index]){var child=Supported(checked((int)group.Morph));if(group.Weight!=0){available&=child;}}
                visited[index]=2;return supported[index]=available;
            }
            for(var index=0;index<Morphs.Length;++index){Supported(index);}
            SupportedMorphNames=MorphNames.Where((Name,Index)=>supported[Index]).ToArray();
            RigidBodies=new NativeRigidBody[checked((int)bodies)];RigidJoints=new NativeRigidJoint[checked((int)joints)];
            NativeCall.Check(Error=>{fixed(NativeRigidBody* data=RigidBodies){return NativeMethods.Fyuu_GeometrySkinningCopyRigidBodies(handle,data,(nuint)RigidBodies.Length,Error);}});
            NativeCall.Check(Error=>{fixed(NativeRigidJoint* data=RigidJoints){return NativeMethods.Fyuu_GeometrySkinningCopyRigidJoints(handle,data,(nuint)RigidJoints.Length,Error);}});
        } catch { Dispose();throw; }
    }
    /// @brief Shares the loaded World's immutable rig without keeping its original player alive.
    internal static NativeRig? ReadPlacement(nint placement) {
        nint value=0;NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometryGetSkinning(placement,out value,Error));return value==0?null:new NativeRig(value);
    }
    internal unsafe NativeSkinningInfluence[] CopyWeights() {
        var result=new NativeSkinningInfluence[VertexCount];
        NativeCall.Check(Error=>{fixed(NativeSkinningInfluence* data=result){return NativeMethods.Fyuu_GeometrySkinningCopyInfluences(handle,data,(nuint)result.Length,Error);}});
        return result;
    }
    internal unsafe NativeMorphVertex[] CopyMorphVertices(){
        var result=new NativeMorphVertex[_morphVertexCount];
        NativeCall.Check(Error=>{fixed(NativeMorphVertex* data=result){return NativeMethods.Fyuu_GeometrySkinningCopyMorphVertices(handle,data,(nuint)result.Length,Error);}});return result;
    }
    /// @brief Compares deformation inputs so meshes of one model can share one sampled palette and compressed clip.
    internal unsafe bool HasSameSkeleton(NativeRig other) {
        if(Joints.Length!=other.Joints.Length||!MorphNames.AsSpan().SequenceEqual(other.MorphNames)||
            !MemoryMarshal.AsBytes(RigidBodies.AsSpan()).SequenceEqual(MemoryMarshal.AsBytes(other.RigidBodies.AsSpan()))||!MemoryMarshal.AsBytes(RigidJoints.AsSpan()).SequenceEqual(MemoryMarshal.AsBytes(other.RigidJoints.AsSpan()))){return false;}
        for(var joint=0;joint<Joints.Length;++joint){
            var a=Joints[joint];var b=other.Joints[joint];var c=Constraints[joint];var d=other.Constraints[joint];
            if(a.Name!=b.Name||a.Parent!=b.Parent||a.Rest!=b.Rest||!a.InverseBind.AsSpan().SequenceEqual(b.InverseBind)||
                c.Order!=d.Order||c.AppendParent!=d.AppendParent||c.AppendRatio!=d.AppendRatio||c.AppendRotation!=d.AppendRotation||c.AppendTranslation!=d.AppendTranslation||c.AppendLocal!=d.AppendLocal||c.AfterPhysics!=d.AfterPhysics||
                c.FixedX!=d.FixedX||c.FixedY!=d.FixedY||c.FixedZ!=d.FixedZ||c.IKTarget!=d.IKTarget||c.Iterations!=d.Iterations||c.AngleLimit!=d.AngleLimit||
                !IKLinks[joint].AsSpan().SequenceEqual(other.IKLinks[joint])){return false;}
        }
        for(var morph=0;morph<Morphs.Length;++morph){
            if(Morphs[morph].Type!=other.Morphs[morph].Type||!MemoryMarshal.AsBytes(MorphBones[morph].AsSpan()).SequenceEqual(MemoryMarshal.AsBytes(other.MorphBones[morph].AsSpan()))||
                !MemoryMarshal.AsBytes(MorphGroups[morph].AsSpan()).SequenceEqual(MemoryMarshal.AsBytes(other.MorphGroups[morph].AsSpan()))){return false;}
        }
        return true;
    }
    protected override bool ReleaseHandle()=>NativeMethods.Fyuu_GeometrySkinningDestroy(handle,0)==FyuuResult.Success;
}

/// @brief Owns copied compressed tracks across player construction.
internal sealed class NativeClip : SafeHandleZeroOrMinusOneIsInvalid {
    internal NativeClip(NativeAnimationClipDescriptor descriptor):base(true) {
        nint value=0;NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationClipCreate(in descriptor,out value,Error));SetHandle(value);
    }
    protected override bool ReleaseHandle()=>NativeMethods.Fyuu_AnimationClipDestroy(handle,0)==FyuuResult.Success;
}

/// @brief Owns Runtime background playback; source keys and pinned arrays retire after clip construction.
internal sealed class NativePlayer : SafeHandleZeroOrMinusOneIsInvalid {
    internal const string ObjectTrack="@object";
    internal unsafe NativePlayer(AnimationDocument document,uint endFrame,bool loop,NativeRig? rig,bool physics=true,bool objectYUp=false):base(true) {
        var names=rig?.Joints.Select(Joint=>Joint.Name).ToArray()??[ObjectTrack];
        var tracks=new NativeAnimationTrack[names.Length];var pins=new List<GCHandle>();
        var parents=rig?.Joints.Select(Joint=>Joint.Parent).ToArray();
        var inverse=rig?.Joints.SelectMany(Joint=>Joint.InverseBind).ToArray();
        var restPose=rig?.Joints.Select(Joint=>Joint.Rest.Native()).ToArray();
        var constraints=rig?.Constraints.ToArray();
        var morphs=rig?.Morphs.ToArray();var propertyTracks=new List<NativePropertyTrack>();
        try {
            if(rig is not null){for(var joint=0;joint<constraints!.Length;++joint){
                if(rig.IKLinks[joint].Length==0){continue;}
                var pin=GCHandle.Alloc(rig.IKLinks[joint],GCHandleType.Pinned);pins.Add(pin);constraints[joint].Links=(NativeIKLink*)pin.AddrOfPinnedObject();
            }}
            if(rig is not null){
                for(var morph=0;morph<morphs!.Length;++morph){
                    if(rig.MorphBones[morph].Length>0){var pin=GCHandle.Alloc(rig.MorphBones[morph],GCHandleType.Pinned);pins.Add(pin);morphs[morph].Bones=(NativeMorphBone*)pin.AddrOfPinnedObject();}
                    if(rig.MorphGroups[morph].Length>0){var pin=GCHandle.Alloc(rig.MorphGroups[morph],GCHandleType.Pinned);pins.Add(pin);morphs[morph].Groups=(NativeMorphGroup*)pin.AddrOfPinnedObject();}
                }
                foreach(var track in document.WeightKeys.GroupBy(Key=>Key.Morph,StringComparer.Ordinal)){
                    var target=Array.IndexOf(rig.MorphNames,track.Key);if(target<0){throw new InvalidDataException($"Unknown morph '{track.Key}'.");}
                    var keys=track.Select(Key=>new NativeScalarKey{Time=(float)(Key.Number/document.FrameRate),Value=Key.Weight}).ToArray();
                    var pin=GCHandle.Alloc(keys,GCHandleType.Pinned);pins.Add(pin);propertyTracks.Add(new(){Property=0,Target=(uint)target,Keys=(NativeScalarKey*)pin.AddrOfPinnedObject(),Count=(nuint)keys.Length});
                }
                foreach(var track in document.IKKeys.GroupBy(Key=>Key.Bone,StringComparer.Ordinal)){
                    var target=Array.IndexOf(names,track.Key);if(target<0){throw new InvalidDataException($"Unknown IK controller '{track.Key}'.");}
                    var keys=track.Select(Key=>new NativeScalarKey{Time=(float)(Key.Number/document.FrameRate),Value=Key.Enabled?1:0}).ToArray();
                    var pin=GCHandle.Alloc(keys,GCHandleType.Pinned);pins.Add(pin);propertyTracks.Add(new(){Property=1,Target=(uint)target,Keys=(NativeScalarKey*)pin.AddrOfPinnedObject(),Count=(nuint)keys.Length});
                }
            }
            if(document.VisibilityKeys.Count>0){
                var keys=document.VisibilityKeys.Select(Key=>new NativeScalarKey{Time=(float)(Key.Number/document.FrameRate),Value=Key.Visible?1:0}).ToArray();
                var pin=GCHandle.Alloc(keys,GCHandleType.Pinned);pins.Add(pin);propertyTracks.Add(new(){Property=2,Keys=(NativeScalarKey*)pin.AddrOfPinnedObject(),Count=(nuint)keys.Length});
            }
            long total=0;
            for(var joint=0;joint<names.Length;++joint) {
                var animated=document.Keys.Any(Key=>Key.Bone==names[joint]);
                var count=animated?checked((int)endFrame+1):1;
                total+=count;if(total>2_000_000){throw new InvalidOperationException("Animation exceeds the baking key budget.");}
                var keys=new NativeAnimationKey[count];
                for(var frame=0;frame<count;++frame) {
                    var pose=document.Evaluate(names[joint],frame);
                    var transform=new AnimationTransform(pose.Translation,pose.Rotation,pose.Scale);
                    if(rig is not null){var rest=rig.Joints[joint].Rest;transform=new(rest.Position+transform.Position,Quaternion.Normalize(rest.Rotation*transform.Rotation),rest.Scale*transform.Scale);}
                    else if(objectYUp){transform=new(transform.Position,Quaternion.Normalize(transform.Rotation*new Quaternion(.5f,.5f,.5f,.5f)),new(transform.Scale.Y,transform.Scale.Z,transform.Scale.X));}
                    keys[frame]=new(){Time=(float)(frame/document.FrameRate),Transform=transform.Native()};
                }
                var pin=GCHandle.Alloc(keys,GCHandleType.Pinned);pins.Add(pin);
                tracks[joint]=new(){Keys=(NativeAnimationKey*)pin.AddrOfPinnedObject(),Count=(nuint)count};
            }
            var properties=propertyTracks.ToArray();
            fixed(NativeAnimationTrack* data=tracks)fixed(int* parentData=parents)fixed(float* inverseData=inverse)fixed(FyuuTransform* restData=restPose)fixed(NativeJointConstraint* constraintData=constraints)
            fixed(NativePropertyTrack* propertyData=properties)fixed(NativeMorph* morphData=morphs)fixed(NativeRigidBody* bodies=rig?.RigidBodies)fixed(NativeRigidJoint* joints=rig?.RigidJoints){
                var descriptor=new NativeAnimationClipDescriptor{Duration=(float)(Math.Max(1u,endFrame)/document.FrameRate),Tracks=data,Count=(nuint)tracks.Length,Parents=parentData,InverseBind=inverseData,RestPose=restData,Constraints=constraintData,
                    Properties=propertyData,PropertyCount=(nuint)properties.Length,Morphs=morphData,MorphCount=(nuint)(morphs?.Length??0),RigidBodies=bodies,RigidBodyCount=(nuint)(rig?.RigidBodies.Length??0),RigidJoints=joints,RigidJointCount=(nuint)(rig?.RigidJoints.Length??0)};
                using var clip=new NativeClip(descriptor);
                var options=new NativeAnimationPlayback{Speed=1,Loop=(byte)(loop?1:0),Playing=0,Physics=(byte)(physics?1:0)};nint value=0;
                NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerCreate(clip.DangerousGetHandle(),in options,out value,Error));SetHandle(value);
            }
        } finally { foreach(var pin in pins){pin.Free();} }
    }
    internal float Time {get{float value=0;NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerGetTime(handle,out value,Error));return value;}}
    internal void Seek(float seconds)=>NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerSeek(handle,seconds,Error));
    internal void Play()=>NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerPlay(handle,Error));
    internal void Pause()=>NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerPause(handle,Error));
    internal void SetPoseOverride(uint joint,AnimationTransform transform){var value=transform.Native();NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerSetPoseOverride(handle,joint,in value,Error));}
    internal void ClearPoseOverride()=>NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerClearPoseOverride(handle,Error));
    /// @brief Copies one coherent solved local pose; the temporary native snapshot never escapes this call.
    internal unsafe FyuuTransform[] ReadPose(int count) {
        nint pose=0;NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationPlayerGetPose(handle,out pose,Error));
        try {
            var result=new FyuuTransform[count];
            NativeCall.Check(Error=>{fixed(FyuuTransform* output=result){return NativeMethods.Fyuu_AnimationPoseCopyJoints(pose,output,(nuint)result.Length,Error);}});
            return result;
        } finally {NativeMethods.Fyuu_AnimationPoseDestroy(pose,0);}
    }
    protected override bool ReleaseHandle()=>NativeMethods.Fyuu_AnimationPlayerDestroy(handle,0)==FyuuResult.Success;
}

/// @brief Owns the temporary C binding; the placement retains its native shared definition.
internal sealed class NativeAnimationBinding : SafeHandleZeroOrMinusOneIsInvalid {
    /// @brief Takes a binding handle returned by a native getter.
    internal NativeAnimationBinding(nint value):base(true){SetHandle(value);}
    internal NativeAnimationBinding(NativePlayer player):base(true) {
        nint value=0;NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationTransformBindingCreate(player.DangerousGetHandle(),0,out value,Error));SetHandle(value);
    }
    internal NativeAnimationBinding(NativePlayer player,NativeRig rig):base(true) {
        nint value=0;NativeCall.Check(Error=>NativeMethods.Fyuu_AnimationBindingCreate(player.DangerousGetHandle(),rig.DangerousGetHandle(),out value,Error));SetHandle(value);
    }
    protected override bool ReleaseHandle()=>NativeMethods.Fyuu_AnimationBindingDestroy(handle,0)==FyuuResult.Success;
}
