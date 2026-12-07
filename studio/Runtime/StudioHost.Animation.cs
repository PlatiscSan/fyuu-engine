namespace FyuuStudio.Runtime;

internal sealed partial class StudioHost {
    private Dictionary<long,EditorAnimation> _animations=[];
    /// @brief Commits source actions and grouped placement ownership together after complete candidate validation.
    private void RestoreEditableWorld(byte[] bytes) {
        var candidate=new WorldSession();Dictionary<long,EditorAnimation>? actions=null;bool committed=false;
        try {
            candidate.Load(bytes);actions=WorldEditorData.RestoreActions(candidate,candidate.TakeEditorSource());
            ClearAnimations();_world.Destroy();_world=candidate;
            _animations=actions;
            committed=true;
        } finally {
            if(!committed){if(actions is not null){foreach(var action in actions.Values){action.Dispose();}}candidate.Destroy();}
        }
    }
    /// @brief Opens an action for one object and reads its rig from placed dynamic geometry.
    internal Task<AnimationSnapshot> OpenAnimationAsync(long target)=>_worker.InvokeAsync(()=>{
        if(!_animations.TryGetValue(target,out var action)){
            var item=_world.Describe(target)??throw new InvalidOperationException("Select an existing World object.");
            var rigs=new List<NativeRig?>();
            try{
                if(item.Kind==WorldItemKind.PlacedDynamicGeometry){
                    foreach(var placement in _world.GeometryHandles(target)){rigs.Add(NativeRig.ReadPlacement(placement));}
                }
                var placements=_world.GeometryHandles(target);
                if(rigs.Count!=0&&rigs.Count!=placements.Length){throw new InvalidDataException("Rig mesh count does not match this placement.");}
                var first=rigs.FirstOrDefault(Rig=>Rig is not null);
                if(first is not null){
                    foreach(var rig in rigs.Where(Rig=>Rig is not null)){
                        if(!rig!.Joints.Select(Joint=>(Joint.Name,Joint.Parent)).SequenceEqual(first.Joints.Select(Joint=>(Joint.Name,Joint.Parent)))){
                            throw new InvalidDataException("Meshes do not share a common joint hierarchy.");
                        }
                    }
                }
                action=new(_world,target,rigs.ToArray(),placements,item.Name);_animations.Add(target,action);
            }catch{foreach(var rig in rigs){rig?.Dispose();}throw;}
        }
        return action.Snapshot();
    });
    internal Task<AnimationSnapshot> UpdateAnimationAsync(long target,AnimationDocument document,uint end,uint frame,bool loop,bool playing)=>_worker.InvokeAsync(()=>{
        var action=_animations[target];action.Update(document,end,frame,loop,playing);Wake();return action.Snapshot();
    });
    internal Task<AnimationSnapshot> SeekAnimationAsync(long target,uint frame)=>_worker.InvokeAsync(()=>{foreach(var entry in _animations.Values){entry.SetPlaying(false);entry.Seek(frame);}Wake();return _animations[target].Snapshot();});
    internal Task<AnimationSnapshot> PlayAnimationAsync(long target,bool playing)=>_worker.InvokeAsync(()=>{foreach(var action in _animations.Values){action.SetPlaying(playing);}Wake();return _animations[target].Snapshot();});
    internal Task<AnimationSnapshot> PreviewAnimationAsync(long target,string channel,uint frame,AnimationTransform pose,bool key)=>_worker.InvokeAsync(()=>{var action=_animations[target];action.Preview(channel,frame,pose,key);Wake();return action.Snapshot();});
    internal Task<AnimationSnapshot> PreviewAnimationScalarAsync(long target,AnimationChannelKind kind,string channel,uint frame,float value,bool key)=>_worker.InvokeAsync(()=>{var action=_animations[target];action.PreviewScalar(kind,channel,frame,value,key);Wake();return action.Snapshot();});
    internal Task<AnimationSnapshot> SetAnimationPhysicsAsync(long target,bool enabled)=>_worker.InvokeAsync(()=>{var action=_animations[target];action.SetPhysics(enabled);Wake();return action.Snapshot();});
    internal Task<AnimationSnapshot?> ReadAnimationAsync(long target)=>_worker.InvokeAsync(()=>_animations.TryGetValue(target,out var action)?action.Snapshot():null);
    /// @brief Copies solved joint frames on the owner thread; viewport controls never borrow players or native handles.
    internal Task<PoseBone[]> ReadAnimationBonesAsync(long target)=>_worker.InvokeAsync(()=>_animations.TryGetValue(target,out var action)?action.ReadBones():[]);
    private void ClearAnimations(){foreach(var action in _animations.Values){action.Dispose();}_animations.Clear();}
}
