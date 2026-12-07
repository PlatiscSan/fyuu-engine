using System.Numerics;

namespace FyuuStudio.Runtime;

/// @brief Solved joint and parent frames in World coordinates for editor picking and local pose manipulation.
internal readonly record struct PoseBone(string Name,int Parent,Matrix4x4 World,Matrix4x4 ParentWorld);

internal sealed record AnimationChannel(string Name,string Label,int Parent=-1,AnimationChannelKind Kind=AnimationChannelKind.Bone);
internal sealed record AnimationSnapshot(AnimationDocument Document,uint EndFrame,uint Frame,bool Playing,bool Looping,AnimationChannel[] Channels,bool Physics);

/// @brief Owns one placed object's reusable action, native background players and GPU skin bindings.
internal sealed class EditorAnimation : IDisposable {
    private readonly WorldSession _world;
    private readonly long _target;
    private readonly NativeRig?[] _rigs;
    private readonly nint[] _placements;
    private readonly AnimationTransform _initialTransform;
    private readonly List<(nint Placement,NativePlayer Player,NativeAnimationBinding Binding)> _layers=[];
    private NativePlayer? _clock;
    private NativeAnimationBinding? _motion;
    private AnimationDocument _document;
    private uint _endFrame=250,_frame;
    private bool _playing,_looping=true;
    private bool _previewing;
    private bool _poseOverridePreview;
    private bool _physics=true;
    private readonly AnimationChannel[] _channels;
    internal EditorAnimation(WorldSession world,long target,NativeRig?[] rigs,nint[] placements,string name,AnimationTransform? initial=null) {
        _world=world;_target=target;_rigs=rigs;_placements=placements;
        var item=world.Describe(target)??throw new InvalidOperationException("Animation target no longer exists.");
        _initialTransform=initial??new(new(item.Position[0],item.Position[1],item.Position[2]),new(item.Rotation[0],item.Rotation[1],item.Rotation[2],item.Rotation[3]),new(item.Scale[0],item.Scale[1],item.Scale[2]));
        _document=new(name,[],frameRate:24);
        var skeleton=rigs.FirstOrDefault(Rig=>Rig is not null);
        var channels=new List<AnimationChannel>{new(NativePlayer.ObjectTrack,"Object transform")};
        if(skeleton is not null){
            for(var joint=0;joint<skeleton.Joints.Length;++joint){var value=skeleton.Joints[joint];channels.Add(new(value.Name,value.Name,value.Parent));
                if(skeleton.Constraints[joint].IKTarget>=0){channels.Add(new(value.Name,$"IK · {value.Name}",Kind:AnimationChannelKind.IK));}}
            foreach(var morph in skeleton.SupportedMorphNames){channels.Add(new(morph,$"Morph · {morph}",Kind:AnimationChannelKind.Morph));}
            channels.Add(new("@visibility","Model visibility",Kind:AnimationChannelKind.Visibility));
        }
        _channels=channels.ToArray();
    }
    internal AnimationSnapshot Snapshot() {
        if(_playing&&_clock is not null){_frame=Math.Min(_endFrame,(uint)Math.Round(_clock.Time*_document.FrameRate));
            if(!_looping&&_frame>=_endFrame){_playing=false;}}
        return new(_document,_endFrame,_frame,_playing,_looping,_channels,_physics);
    }
    /// @brief Reads the same solved local pose used by skinning, composing hierarchy before the effective model transform.
    internal PoseBone[] ReadBones() {
        var rig=_rigs.FirstOrDefault(Rig=>Rig is not null);if(rig is null){return [];}
        var player=_layers.FirstOrDefault().Player;
        var pose=player?.ReadPose(rig.Joints.Length);
        var model=_world.ReadNativeTransform(_target);
        var modelMatrix=Matrix4x4.CreateScale(model.Scale)*Matrix4x4.CreateFromQuaternion(model.Rotation)*Matrix4x4.CreateTranslation(model.Position);
        var result=new PoseBone[rig.Joints.Length];
        for(var index=0;index<result.Length;++index){
            var joint=rig.Joints[index];var value=pose is null?joint.Rest:AnimationTransform.From(pose[index]);
            var parent=joint.Parent<0?modelMatrix:result[joint.Parent].World;
            var local=Matrix4x4.CreateScale(value.Scale)*Matrix4x4.CreateFromQuaternion(value.Rotation)*Matrix4x4.CreateTranslation(value.Position);
            result[index]=new(joint.Name,joint.Parent,local*parent,parent);
        }
        return result;
    }
    /// @brief Commits authoritative keyed state and captures it for the single World save operation.
    internal WorldActionSource Capture(long target) {
        var snapshot=Snapshot();
        if(_clock is null||_previewing){Update(_document,_endFrame,_frame,_looping,_playing);snapshot=Snapshot();}
        var value=_initialTransform;
        return new(target,AnimationFile.Encode(snapshot.Document),snapshot.EndFrame,snapshot.Frame,snapshot.Looping,snapshot.Playing,snapshot.Physics,_rigs.Any(Rig=>Rig is not null),
            [value.Position.X,value.Position.Y,value.Position.Z,value.Rotation.X,value.Rotation.Y,value.Rotation.Z,value.Rotation.W,value.Scale.X,value.Scale.Y,value.Scale.Z]);
    }
    /// @brief Rejects invalid source baselines before publishing a reconstructed action.
    internal static AnimationTransform ReadInitial(float[] values) {
        if(values is not {Length:10}||values.Any(Value=>!float.IsFinite(Value))){throw new InvalidDataException("World action baseline is invalid.");}
        var rotation=new System.Numerics.Quaternion(values[3],values[4],values[5],values[6]);
        if(Math.Abs(rotation.LengthSquared()-1)>.001f){throw new InvalidDataException("World action baseline rotation is not normalized.");}
        return new(new(values[0],values[1],values[2]),rotation,new(values[7],values[8],values[9]));
    }
    /// @brief Reconstructs editable channels directly from the loaded immutable skins; source files and Asset are unnecessary.
    internal static EditorAnimation Restore(WorldSession world,WorldActionSource source) {
        var item=world.Describe(source.Target)??throw new InvalidDataException("World action target is missing.");
        var placements=world.GeometryHandles(source.Target);var rigs=new List<NativeRig?>();EditorAnimation? result=null;
        try {
            if(item.Kind==WorldItemKind.PlacedDynamicGeometry){foreach(var placement in placements){rigs.Add(NativeRig.ReadPlacement(placement));}}
            if(source.HasSkeleton!=rigs.Any(Rig=>Rig is not null)){throw new InvalidDataException("World action skeleton is missing or inconsistent.");}
            result=new(world,source.Target,rigs.ToArray(),placements,source.Document.Name,ReadInitial(source.Initial));
            result._physics=source.Physics;
            result.Update(AnimationFile.Decode(source.Document),source.EndFrame,source.Frame,source.Looping,source.Playing);
            return result;
        } catch {
            if(result is not null){result.Dispose();}else{foreach(var rig in rigs){rig?.Dispose();}}
            throw;
        }
    }
    /// @brief Constructs all replacement playback before publishing any bindings, retaining old owners for rollback.
    internal void Update(AnimationDocument document,uint endFrame,uint frame,bool loop,bool playing) {
        _previewing=false;_poseOverridePreview=false;
        if(endFrame==0||endFrame>100_000||document.LastFrame>endFrame){throw new ArgumentException("Animation range must include all keys and contain 1–100000 frames.");}
        var known=_channels.Where(Channel=>Channel.Kind==AnimationChannelKind.Bone).Select(Channel=>Channel.Name).ToHashSet(StringComparer.Ordinal);
        var morphs=_channels.Where(Channel=>Channel.Kind==AnimationChannelKind.Morph).Select(Channel=>Channel.Name).ToHashSet(StringComparer.Ordinal);
        var controllers=_channels.Where(Channel=>Channel.Kind==AnimationChannelKind.IK).Select(Channel=>Channel.Name).ToHashSet(StringComparer.Ordinal);
        var bound=document.BindToRig(known,morphs,controllers);
        var target=_world.Describe(_target)??throw new InvalidOperationException("Animation target no longer exists.");
        var clock=new NativePlayer(bound,endFrame,loop,null,objectYUp:target.SourceAxes==SourceAxisConvention.YUp);
        NativeAnimationBinding? motion=null;
        var layers=new List<(nint Placement,NativePlayer Player,NativeAnimationBinding Binding)>();
        var players=new List<(NativeRig Rig,NativePlayer Player)>();
        try {
            if(bound.Keys.Any(Key=>Key.Bone==NativePlayer.ObjectTrack)){motion=new(clock);}
            if(_rigs.Any(Rig=>Rig is not null)){
                for(var mesh=0;mesh<_rigs.Length;++mesh){
                    if(_rigs[mesh] is not { } rig){continue;}
                    var player=players.Find(Value=>Value.Rig.HasSameSkeleton(rig)).Player;
                    if(player is null){player=new NativePlayer(bound,endFrame,loop,rig,_physics);players.Add((rig,player));}
                    var binding=new NativeAnimationBinding(player,rig);layers.Add((_placements[mesh],player,binding));
                }
            }
            clock.Seek((float)(frame/document.FrameRate));
            foreach(var layer in layers){layer.Player.Seek((float)(frame/document.FrameRate));}
            foreach(var layer in layers){NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetAnimation(layer.Placement,layer.Binding.DangerousGetHandle(),Error));}
            _world.SetTransformAnimation(_target,motion?.DangerousGetHandle()??0);
        }catch{
            _world.SetTransformAnimation(_target,_motion?.DangerousGetHandle()??0);motion?.Dispose();
            foreach(var layer in layers){
                var old=_layers.Find(Old=>Old.Placement==layer.Placement);
                if(old.Binding is not null){NativeMethods.Fyuu_PlacedDynamicGeometrySetAnimation(layer.Placement,old.Binding.DangerousGetHandle(),0);}
                else{NativeMethods.Fyuu_PlacedDynamicGeometryClearAnimation(layer.Placement,0);}
                layer.Binding.Dispose();layer.Player.Dispose();
            }
            foreach(var player in players){player.Player.Dispose();}
            clock.Dispose();throw;
        }
        foreach(var old in _layers){
            if(!layers.Any(New=>New.Placement==old.Placement)){NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometryClearAnimation(old.Placement,Error));}
            old.Binding.Dispose();old.Player.Dispose();
        }
        _layers.Clear();_layers.AddRange(layers);_motion?.Dispose();_motion=motion;_clock?.Dispose();_clock=clock;
        _document=document;_endFrame=endFrame;_frame=Math.Min(frame,endFrame);_looping=loop;_playing=playing;
        Seek(_frame);if(playing){SetPlaying(true);}
    }
    internal void SetPlaying(bool playing) {
        if(playing&&_previewing){Seek(_frame);}
        if(_clock is null){Update(_document,_endFrame,_frame,_looping,playing);return;}
        _playing=playing;
        if(playing){_clock.Play();foreach(var layer in _layers){layer.Player.Play();}}
        else{_clock.Pause();foreach(var layer in _layers){layer.Player.Pause();}_frame=Math.Min(_endFrame,(uint)Math.Round(_clock.Time*_document.FrameRate));}
    }
    internal void SetPhysics(bool value){
        if(value==_physics){return;}var previous=_physics;_physics=value;
        try{Update(_document,_endFrame,_frame,_looping,false);}catch{_physics=previous;throw;}
    }
    internal void PreviewScalar(AnimationChannelKind kind,string name,uint frame,float value,bool key){
        SetPlaying(false);var original=_document;
        var changed=kind switch{
            AnimationChannelKind.Morph=>original.SetWeightKey(name,frame,value),
            AnimationChannelKind.IK=>original.SetIKKey(name,frame,value!=0),
            AnimationChannelKind.Visibility=>original.SetVisibilityKey(frame,value!=0),
            _=>throw new ArgumentException("Expected a scalar animation channel.")};
        Update(changed,_endFrame,frame,_looping,false);if(!key){_document=original;_previewing=true;}
    }
    internal void Seek(uint frame) {
        if(_previewing&&!_poseOverridePreview){_previewing=false;Update(_document,_endFrame,Math.Min(frame,_endFrame),_looping,false);return;}
        if(_previewing){_previewing=false;foreach(var player in _layers.Select(Layer=>Layer.Player).Distinct()){player.ClearPoseOverride();}}
        _frame=Math.Min(frame,_endFrame);
        var seconds=(float)(_frame/_document.FrameRate);
        _clock?.Seek(seconds);foreach(var layer in _layers){layer.Player.Seek(seconds);}
        if(_motion is null){_world.ApplyAnimationTransform(_target,_initialTransform);}
    }
    /// @brief Previews an unkeyed pose while preserving the action's authoritative key data.
    internal void Preview(string channel,uint frame,AnimationTransform pose,bool key) {
        SetPlaying(false);
        if(!key&&channel!=NativePlayer.ObjectTrack&&_layers.Count>0){
            foreach(var player in _layers.Select(Layer=>Layer.Player).Distinct()){
                var layer=_layers.First(Layer=>Layer.Player==player);var rig=_rigs[Array.IndexOf(_placements,layer.Placement)]!;
                var joint=Array.FindIndex(rig.Joints,Joint=>Joint.Name==channel);if(joint<0){throw new ArgumentException("Unknown pose bone.");}
                var rest=rig.Joints[joint].Rest;
                player.SetPoseOverride((uint)joint,new(rest.Position+pose.Position,System.Numerics.Quaternion.Normalize(rest.Rotation*pose.Rotation),rest.Scale*pose.Scale));
            }
            _frame=frame;_previewing=true;_poseOverridePreview=true;return;
        }
        var original=_document;
        var changed=original.SetKey(channel,frame,pose.Position,pose.Rotation,pose.Scale);
        Update(changed,_endFrame,frame,_looping,false);
        if(!key){_document=original;_previewing=true;}
    }
    internal void Rebind() {
        if(_motion is not null){_world.SetTransformAnimation(_target,_motion.DangerousGetHandle());}
        foreach(var layer in _layers){NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetAnimation(layer.Placement,layer.Binding.DangerousGetHandle(),Error));}
    }
    public void Dispose() {
        if(_motion is not null){_world.SetTransformAnimation(_target,0);_motion.Dispose();_motion=null;}
        foreach(var layer in _layers){NativeMethods.Fyuu_PlacedDynamicGeometryClearAnimation(layer.Placement,0);layer.Binding.Dispose();layer.Player.Dispose();}
        _layers.Clear();_clock?.Dispose();_clock=null;
        foreach(var rig in _rigs){rig?.Dispose();}
    }
}
