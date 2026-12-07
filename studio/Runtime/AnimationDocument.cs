using System.Numerics;
using System.Text.Json;

namespace FyuuStudio.Runtime;

/// @brief Format-independent normalized interpolation controls, not codec-specific packed bytes.
internal sealed record AnimationCurve(float X1,float Y1,float X2,float Y2)
{
    internal static AnimationCurve Linear {get;}=new(0,0,1,1);
    internal void Validate() {
        foreach(var value in new[]{X1,Y1,X2,Y2})if(!float.IsFinite(value)||value<0||value>1)throw new InvalidDataException("Invalid animation curve.");
    }
    internal float Evaluate(float time) {
        if(time<=0)return 0;if(time>=1)return 1;if(X1==Y1&&X2==Y2)return time;
        static float Cubic(float t,float a,float b){var u=1-t;return 3*u*u*t*a+3*u*t*t*b+t*t*t;}
        var low=0f;var high=1f;
        for(var i=0;i<20;++i){var middle=(low+high)*.5f;if(Cubic(middle,X1,X2)<time)low=middle;else high=middle;}
        return Cubic((low+high)*.5f,Y1,Y2);
    }
}
internal sealed record AnimationCurves(AnimationCurve X,AnimationCurve Y,AnimationCurve Z,AnimationCurve Rotation)
{
    internal static AnimationCurves Linear {get;}=new(AnimationCurve.Linear,AnimationCurve.Linear,AnimationCurve.Linear,AnimationCurve.Linear);
}
internal sealed record AnimationKey(string Bone,uint Number,Vector3 Translation,Quaternion Rotation,Vector3 Scale,AnimationCurves Curves);
internal sealed record AnimationBoneInfo(uint Node,string Name);
/// @brief Explicitly routes a source track to a target-local bone; a null target records the user's choice to ignore it.
internal enum AnimationChannelKind { Bone,Morph,IK,Visibility }
/// @brief Identifies one key unambiguously across typed animation channels.
internal readonly record struct AnimationKeySelection(string Name,AnimationChannelKind Kind,uint Frame);
/// @brief Supplies one selected channel's immutable key positions to the timeline.
internal sealed record AnimationTimelineTrack(string Name,AnimationChannelKind Kind,string Label,IReadOnlyList<uint> Frames);
internal sealed record AnimationRetargetBinding(string Source,string? Target,AnimationChannelKind Kind=AnimationChannelKind.Bone);
internal sealed record AnimationWeightKey(string Morph,uint Number,float Weight);
internal sealed record AnimationIKKey(string Bone,uint Number,bool Enabled);
internal sealed record AnimationVisibilityKey(uint Number,bool Visible);

/// @brief Immutable skeletal bind-offset tracks; no file encoding, model format or bone-name byte limit is assumed.
internal sealed class AnimationDocument
{
    private readonly AnimationKey[] _keys;
    private readonly Dictionary<string,AnimationKey[]> _tracks;
    private readonly IReadOnlyDictionary<string,string> _metadata;
    private readonly AnimationWeightKey[] _weightKeys;
    private readonly AnimationIKKey[] _ikKeys;
    private readonly AnimationVisibilityKey[] _visibility;
    private readonly Dictionary<string,AnimationWeightKey[]> _weightTracks;
    internal string Name {get;}
    internal double FrameRate {get;}
    internal IReadOnlyList<AnimationKey> Keys=>_keys;
    internal IReadOnlyDictionary<string,string> Metadata=>_metadata;
    internal IReadOnlyList<AnimationWeightKey> WeightKeys=>_weightKeys;
    internal IReadOnlyList<AnimationIKKey> IKKeys=>_ikKeys;
    internal IReadOnlyList<AnimationVisibilityKey> VisibilityKeys=>_visibility;
    internal uint LastFrame=>Math.Max(Math.Max(_keys.Length==0?0:_keys.Max(Key=>Key.Number),_weightKeys.Length==0?0:_weightKeys.Max(Key=>Key.Number)),
        Math.Max(_ikKeys.Length==0?0:_ikKeys.Max(Key=>Key.Number),_visibility.Length==0?0:_visibility[^1].Number));
    internal AnimationRetargetBinding[] Retargeting=>_metadata.TryGetValue("animation.retargeting",out var text)?
        JsonSerializer.Deserialize<AnimationRetargetBinding[]>(text)??throw new InvalidDataException("Invalid retargeting map."):[];
    /// @brief Preserves all original keys and stores explicit source-to-target decisions with the action.
    internal AnimationDocument WithRetargeting(IEnumerable<AnimationRetargetBinding> bindings) {
        var values=bindings.ToArray();var seen=new HashSet<(AnimationChannelKind,string)>();
        foreach(var value in values){
            var exists=value.Kind switch {AnimationChannelKind.Bone=>_tracks.ContainsKey(value.Source),AnimationChannelKind.Morph=>_weightTracks.ContainsKey(value.Source),AnimationChannelKind.IK=>_ikKeys.Any(Key=>Key.Bone==value.Source),_=>false};
            if(!seen.Add((value.Kind,value.Source))||!exists||value.Target is {Length:0}){throw new InvalidDataException("Invalid or duplicate retargeting source.");}
        }
        var metadata=new Dictionary<string,string>(_metadata){["animation.retargeting"]=JsonSerializer.Serialize(values)};
        return new(Name,_keys,metadata,FrameRate,_weightKeys,_ikKeys,_visibility);
    }
    /// @brief Bakes explicitly mapped offsets into target-local tracks; helper rotations precede the target's own keyed rotation.
    /// @note This is local-offset composition, not automatic anatomical retargeting. Different rest axes require an authored conversion.
    internal AnimationDocument BindToRig(IReadOnlySet<string> targets,IReadOnlySet<string> morphs,IReadOnlySet<string> controllers) {
        var allMappings=Retargeting;
        var mappings=allMappings.Where(Map=>Map.Kind==AnimationChannelKind.Bone).ToArray();var decisions=mappings.ToDictionary(Value=>Value.Source,StringComparer.Ordinal);
        foreach(var mapping in mappings){
            if(!_tracks.ContainsKey(mapping.Source)||mapping.Target is { } target&&!targets.Contains(target)){throw new InvalidDataException($"Invalid retargeting target for '{mapping.Source}'.");}
        }
        var missing=_tracks.Keys.Where(Name=>!targets.Contains(Name)&&!decisions.ContainsKey(Name)).ToArray();
        if(missing.Length>0){throw new InvalidDataException($"Explicit retargeting is required for {missing.Length} tracks: {string.Join(", ",missing.Take(12))}.");}
        var groups=mappings.Where(Value=>Value.Target is not null).GroupBy(Value=>Value.Target!,StringComparer.Ordinal).ToArray();
        var lastFrame=LastFrame;
        if((ulong)groups.Length*((ulong)lastFrame+1)+(ulong)_keys.Length>1_000_000){throw new InvalidDataException("Retargeted animation exceeds the key budget.");}
        var changed=groups.Select(Group=>Group.Key).ToHashSet(StringComparer.Ordinal);
        var keys=_keys.Where(Key=>targets.Contains(Key.Bone)&&!decisions.ContainsKey(Key.Bone)&&!changed.Contains(Key.Bone)).ToList();
        foreach(var group in groups){
            for(uint frame=0;frame<=lastFrame;++frame){
                var sample=decisions.ContainsKey(group.Key)?(Vector3.Zero,Quaternion.Identity,Vector3.One):Evaluate(group.Key,frame);
                var position=sample.Item1;var rotation=sample.Item2;var scale=sample.Item3;
                foreach(var mapping in group.Reverse()){
                    var offset=Evaluate(mapping.Source,frame);position+=offset.Translation;rotation=Quaternion.Normalize(offset.Rotation*rotation);scale*=offset.Scale;
                }
                keys.Add(new(group.Key,frame,position,rotation,scale,AnimationCurves.Linear));
            }
        }
        var weightMaps=allMappings.Where(Map=>Map.Kind==AnimationChannelKind.Morph).ToDictionary(Map=>Map.Source,StringComparer.Ordinal);
        var weightTargets=new Dictionary<string,List<string>>(StringComparer.Ordinal);
        foreach(var source in _weightTracks.Keys){
            var target=weightMaps.TryGetValue(source,out var map)?map.Target:source;
            if(target is null){continue;}
            if(!morphs.Contains(target)){throw new InvalidDataException($"Explicit morph retargeting is required for '{source}'.");}
            if(!weightTargets.TryGetValue(target,out var sources)){sources=[];weightTargets.Add(target,sources);}sources.Add(source);
        }
        var weightKeys=new List<AnimationWeightKey>();
        foreach(var target in weightTargets){
            if(target.Value.Count==1){weightKeys.AddRange(_weightTracks[target.Value[0]].Select(Key=>Key with{Morph=target.Key}));}
            else{for(uint frame=0;frame<=lastFrame;++frame){weightKeys.Add(new(target.Key,frame,target.Value.Sum(Source=>EvaluateWeight(Source,frame))));}}
        }
        var ikMaps=allMappings.Where(Map=>Map.Kind==AnimationChannelKind.IK).ToDictionary(Map=>Map.Source,StringComparer.Ordinal);
        var ikKeys=new List<AnimationIKKey>();var ikTargets=new HashSet<(string,uint)>();
        foreach(var key in _ikKeys){
            var target=ikMaps.TryGetValue(key.Bone,out var map)?map.Target:key.Bone;
            if(target is null){continue;}
            if(!controllers.Contains(target)){throw new InvalidDataException($"Explicit IK retargeting is required for '{key.Bone}'.");}
            if(!ikTargets.Add((target,key.Number))){throw new InvalidDataException($"Retargeting creates conflicting IK switches for '{target}'.");}
            ikKeys.Add(key with{Bone=target});
        }
        return new(Name,keys,_metadata,FrameRate,weightKeys,ikKeys,_visibility);
    }
    internal AnimationDocument(string name,IEnumerable<AnimationKey> keys,IReadOnlyDictionary<string,string>? metadata=null,double frameRate=30,
        IEnumerable<AnimationWeightKey>? weights=null,IEnumerable<AnimationIKKey>? ik=null,IEnumerable<AnimationVisibilityKey>? visibility=null)
    {
        if(!double.IsFinite(frameRate)||frameRate<1||frameRate>1000)throw new InvalidDataException("Animation frame rate must be between 1 and 1000.");
        Name=name;FrameRate=frameRate;_metadata=metadata is null?new Dictionary<string,string>():new Dictionary<string,string>(metadata);
        _keys=keys.OrderBy(Key=>Key.Bone,StringComparer.Ordinal).ThenBy(Key=>Key.Number).ToArray();
        if(_keys.Length>1_000_000)throw new InvalidDataException("Too many animation keys.");
        var unique=new HashSet<(string,uint)>();
        for(var i=0;i<_keys.Length;++i) {
            var key=_keys[i];
            if(string.IsNullOrWhiteSpace(key.Bone)||!unique.Add((key.Bone,key.Number)))throw new InvalidDataException("Empty bone name or duplicate animation key.");
            if(!Finite(key.Translation)||!Finite(key.Scale)||key.Scale.X==0||key.Scale.Y==0||key.Scale.Z==0)throw new InvalidDataException("Invalid animation transform.");
            /// @brief Preserve already-unit source values so repeated edits and saves do not accumulate normalization rounding.
            var q=MathF.Abs(key.Rotation.LengthSquared()-1)<=1e-6f?key.Rotation:
                RotationInput.Normalize(key.Rotation.X,key.Rotation.Y,key.Rotation.Z,key.Rotation.W);
            if(q!=key.Rotation){_keys[i]=key with {Rotation=q};}
            if(key.Curves is null)throw new InvalidDataException("Missing animation curves.");
            foreach(var curve in new[]{key.Curves.X,key.Curves.Y,key.Curves.Z,key.Curves.Rotation}) {
                if(curve is null)throw new InvalidDataException("Missing animation curve.");
                curve.Validate();
            }
        }
        _tracks=_keys.GroupBy(Key=>Key.Bone,StringComparer.Ordinal).ToDictionary(Group=>Group.Key,Group=>Group.ToArray(),StringComparer.Ordinal);
        _weightKeys=(weights??[]).OrderBy(Key=>Key.Morph,StringComparer.Ordinal).ThenBy(Key=>Key.Number).ToArray();
        _ikKeys=(ik??[]).OrderBy(Key=>Key.Bone,StringComparer.Ordinal).ThenBy(Key=>Key.Number).ToArray();
        _visibility=(visibility??[]).OrderBy(Key=>Key.Number).ToArray();
        if((long)_keys.Length+_weightKeys.Length+_ikKeys.Length+_visibility.Length>1_000_000){throw new InvalidDataException("Too many animation keys.");}
        var scalarUnique=new HashSet<(string,uint)>();
        foreach(var key in _weightKeys){if(string.IsNullOrWhiteSpace(key.Morph)||!float.IsFinite(key.Weight)||!scalarUnique.Add((key.Morph,key.Number))){throw new InvalidDataException("Invalid or duplicate morph key.");}}
        scalarUnique.Clear();foreach(var key in _ikKeys){if(string.IsNullOrWhiteSpace(key.Bone)||!scalarUnique.Add((key.Bone,key.Number))){throw new InvalidDataException("Invalid or duplicate IK switch.");}}
        if(_visibility.Select(Key=>Key.Number).Distinct().Count()!=_visibility.Length){throw new InvalidDataException("Duplicate visibility switch.");}
        _weightTracks=_weightKeys.GroupBy(Key=>Key.Morph,StringComparer.Ordinal).ToDictionary(Group=>Group.Key,Group=>Group.ToArray(),StringComparer.Ordinal);
    }
    internal float EvaluateWeight(string morph,double frame) {
        if(!_weightTracks.TryGetValue(morph,out var keys)){return 0;}
        var low=0;var high=keys.Length;while(low<high){var middle=(low+high)/2;if(keys[middle].Number<=frame){low=middle+1;}else{high=middle;}}
        var a=keys[Math.Max(0,low-1)];var b=keys[Math.Min(low,keys.Length-1)];
        return a.Number==b.Number?a.Weight:float.Lerp(a.Weight,b.Weight,Math.Clamp((float)((frame-a.Number)/(b.Number-a.Number)),0,1));
    }
    internal bool EvaluateIK(string bone,uint frame)=>_ikKeys.LastOrDefault(Key=>Key.Bone==bone&&Key.Number<=frame)?.Enabled??true;
    internal bool EvaluateVisibility(uint frame)=>_visibility.LastOrDefault(Key=>Key.Number<=frame)?.Visible??true;
    internal AnimationDocument SetWeightKey(string morph,uint frame,float weight)=>new(Name,_keys,_metadata,FrameRate,_weightKeys.Where(Key=>Key.Morph!=morph||Key.Number!=frame).Append(new(morph,frame,weight)),_ikKeys,_visibility);
    internal AnimationDocument SetIKKey(string bone,uint frame,bool enabled)=>new(Name,_keys,_metadata,FrameRate,_weightKeys,_ikKeys.Where(Key=>Key.Bone!=bone||Key.Number!=frame).Append(new(bone,frame,enabled)),_visibility);
    internal AnimationDocument SetVisibilityKey(uint frame,bool visible)=>new(Name,_keys,_metadata,FrameRate,_weightKeys,_ikKeys,_visibility.Where(Key=>Key.Number!=frame).Append(new(frame,visible)));
    private static bool Finite(Vector3 value)=>float.IsFinite(value.X)&&float.IsFinite(value.Y)&&float.IsFinite(value.Z);
    internal (Vector3 Translation,Quaternion Rotation,Vector3 Scale) Evaluate(string bone,double frame)
        =>_tracks.TryGetValue(bone,out var keys)?Sample(keys,frame):(Vector3.Zero,Quaternion.Identity,Vector3.One);
    internal static (Vector3 Translation,Quaternion Rotation,Vector3 Scale) Sample(AnimationKey[] keys,double frame) {
        var low=0;var high=keys.Length;
        while(low<high){var middle=(low+high)/2;if(keys[middle].Number<=frame)low=middle+1;else high=middle;}
        var a=keys[Math.Max(0,low-1)];var b=keys[Math.Min(low,keys.Length-1)];
        var t=a.Number==b.Number?0:Math.Clamp((float)((frame-a.Number)/(b.Number-a.Number)),0,1);
        if(t<=0)return(a.Translation,a.Rotation,a.Scale);if(t>=1)return(b.Translation,b.Rotation,b.Scale);
        var p=new Vector3(float.Lerp(a.Translation.X,b.Translation.X,b.Curves.X.Evaluate(t)),
            float.Lerp(a.Translation.Y,b.Translation.Y,b.Curves.Y.Evaluate(t)),float.Lerp(a.Translation.Z,b.Translation.Z,b.Curves.Z.Evaluate(t)));
        return(p,Quaternion.Normalize(Quaternion.Slerp(a.Rotation,b.Rotation,b.Curves.Rotation.Evaluate(t))),Vector3.Lerp(a.Scale,b.Scale,t));
    }
    internal AnimationDocument SetKey(string bone,uint frame,Vector3 position,Quaternion rotation,Vector3? scale=null) {
        var old=_keys.FirstOrDefault(Key=>Key.Bone==bone&&Key.Number==frame);
        var key=new AnimationKey(bone,frame,position,rotation,scale??old?.Scale??Evaluate(bone,frame).Scale,old?.Curves??AnimationCurves.Linear);
        return new(Name,_keys.Where(Key=>Key.Bone!=bone||Key.Number!=frame).Append(key),_metadata,FrameRate,_weightKeys,_ikKeys,_visibility);
    }
    /// @brief Replaces only an existing key's incoming timing curves, preserving values, mappings and scalar channels.
    internal AnimationDocument SetCurves(string bone,uint frame,AnimationCurves curves) {
        var key=_keys.FirstOrDefault(Key=>Key.Bone==bone&&Key.Number==frame)??throw new InvalidOperationException("Select an existing animation key.");
        if(key.Curves==curves){return this;}
        return new(Name,_keys.Select(Key=>ReferenceEquals(Key,key)?Key with{Curves=curves}:Key),_metadata,FrameRate,_weightKeys,_ikKeys,_visibility);
    }
    internal IEnumerable<uint> KeyFrames(string name,AnimationChannelKind kind)=>kind switch{
        AnimationChannelKind.Bone=>_keys.Where(Key=>Key.Bone==name).Select(Key=>Key.Number),
        AnimationChannelKind.Morph=>_weightKeys.Where(Key=>Key.Morph==name).Select(Key=>Key.Number),
        AnimationChannelKind.IK=>_ikKeys.Where(Key=>Key.Bone==name).Select(Key=>Key.Number),
        AnimationChannelKind.Visibility=>_visibility.Select(Key=>Key.Number),_=>throw new ArgumentOutOfRangeException(nameof(kind))};
    /// @brief Enumerates typed key identities without retaining an additional index.
    internal IEnumerable<AnimationKeySelection> KeySelections=>
        _keys.Select(Key=>new AnimationKeySelection(Key.Bone,AnimationChannelKind.Bone,Key.Number))
        .Concat(_weightKeys.Select(Key=>new AnimationKeySelection(Key.Morph,AnimationChannelKind.Morph,Key.Number)))
        .Concat(_ikKeys.Select(Key=>new AnimationKeySelection(Key.Bone,AnimationChannelKind.IK,Key.Number)))
        .Concat(_visibility.Select(Key=>new AnimationKeySelection(string.Empty,AnimationChannelKind.Visibility,Key.Number)));
    /// @brief Copies only selected immutable keys and their mappings; the complete source Action is not retained.
    internal AnimationDocument CopyKeys(IReadOnlyCollection<AnimationKeySelection> keys){
        var selected=keys.Select(Key=>Key.Kind==AnimationChannelKind.Visibility?Key with{Name=string.Empty}:Key).ToHashSet();
        if(selected.Count==0||selected.Count>200_000){throw new InvalidOperationException("Copy between 1 and 200000 animation keys.");}
        foreach(var group in selected.GroupBy(Key=>(Key.Name,Key.Kind))){
            var frames=KeyFrames(group.Key.Name,group.Key.Kind).ToHashSet();
            if(group.Any(Key=>!frames.Contains(Key.Frame))){throw new InvalidOperationException("The key selection is no longer present.");}
        }
        var metadata=new Dictionary<string,string>(_metadata);
        var channels=selected.Select(Key=>(Key.Name,Key.Kind)).ToHashSet();
        metadata["animation.retargeting"]=JsonSerializer.Serialize(Retargeting.Where(Map=>channels.Contains((Map.Source,Map.Kind))).ToArray());
        return new(Name,_keys.Where(Key=>selected.Contains(new(Key.Bone,AnimationChannelKind.Bone,Key.Number))),metadata,FrameRate,
            _weightKeys.Where(Key=>selected.Contains(new(Key.Morph,AnimationChannelKind.Morph,Key.Number))),
            _ikKeys.Where(Key=>selected.Contains(new(Key.Bone,AnimationChannelKind.IK,Key.Number))),
            _visibility.Where(Key=>selected.Contains(new(string.Empty,AnimationChannelKind.Visibility,Key.Number))));
    }
    /// @brief Pastes a copied selection onto its original typed channels with the earliest key aligned to frame.
    /// @note Values, relative frame spacing and incoming curves are preserved. Any collision rejects the complete paste.
    internal AnimationDocument PasteKeys(AnimationDocument source,uint frame){
        var keys=source.KeySelections.ToArray();
        if(keys.Length==0){return this;}
        if(source.FrameRate!=FrameRate){throw new InvalidOperationException("The copied keys use a different frame rate; copy them again after changing FPS.");}
        var offset=(long)frame-keys.Min(Key=>Key.Frame);
        var sourceMaps=source.Retargeting.ToDictionary(Map=>(Map.Source,Map.Kind));
        var targetMaps=Retargeting.ToDictionary(Map=>(Map.Source,Map.Kind));
        var restoredMapping=false;
        foreach(var group in keys.GroupBy(Key=>(Key.Name,Key.Kind))){
            sourceMaps.TryGetValue(group.Key,out var sourceMap);targetMaps.TryGetValue(group.Key,out var targetMap);
            var existing=KeyFrames(group.Key.Name,group.Key.Kind).ToHashSet();
            if(sourceMap!=targetMap){
                if(existing.Count!=0||targetMap is not null){throw new InvalidOperationException("The copied channel's retargeting changed; copy the keys again.");}
                if(sourceMap is not null){targetMaps.Add(group.Key,sourceMap);restoredMapping=true;}
            }
            foreach(var key in group){
                var destination=key.Frame+offset;
                if(destination<0||destination>uint.MaxValue){throw new ArgumentOutOfRangeException(nameof(frame));}
                if(existing.Contains((uint)destination)){throw new InvalidOperationException("The paste destination already contains a key.");}
            }
        }
        uint Number(uint value)=>checked((uint)(value+offset));
        var metadata=restoredMapping?new Dictionary<string,string>(_metadata){["animation.retargeting"]=JsonSerializer.Serialize(targetMaps.Values.ToArray())}:_metadata;
        return new(Name,_keys.Concat(source._keys.Select(Key=>Key with{Number=Number(Key.Number)})),metadata,FrameRate,
            _weightKeys.Concat(source._weightKeys.Select(Key=>Key with{Number=Number(Key.Number)})),
            _ikKeys.Concat(source._ikKeys.Select(Key=>Key with{Number=Number(Key.Number)})),
            _visibility.Concat(source._visibility.Select(Key=>Key with{Number=Number(Key.Number)})));
    }
    /// @brief Applies a whole channel selection atomically; overlapping unselected keys are never overwritten.
    /// @param offset Signed frame displacement, or null to delete the selection.
    internal AnimationDocument EditKeys(IReadOnlyCollection<AnimationKeySelection> keys,long? offset) {
        var selected=keys.Select(Key=>Key.Kind==AnimationChannelKind.Visibility?Key with{Name=string.Empty}:Key).ToHashSet();
        if(selected.Count==0){return this;}
        foreach(var group in selected.GroupBy(Key=>(Key.Name,Key.Kind))){
            var existing=KeyFrames(group.Key.Name,group.Key.Kind).ToHashSet();
            foreach(var key in group){
                if(!existing.Contains(key.Frame)){throw new InvalidOperationException("The key selection is no longer present.");}
                if(offset is not { } delta){continue;}
                var destination=key.Frame+delta;
                if(destination<0||destination>uint.MaxValue){throw new ArgumentOutOfRangeException(nameof(offset));}
                var target=key with{Frame=(uint)destination};
                if(existing.Contains(target.Frame)&&!selected.Contains(target)){throw new InvalidOperationException("The destination already contains an unselected key.");}
            }
        }
        if(offset==0){return this;}
        bool Keep(string name,AnimationChannelKind kind,uint frame)=>offset.HasValue||!selected.Contains(new(name,kind,frame));
        uint Number(string name,AnimationChannelKind kind,uint frame)=>selected.Contains(new(name,kind,frame))&&offset is { } delta?checked((uint)(frame+delta)):frame;
        var result=new AnimationDocument(Name,
            _keys.Where(Key=>Keep(Key.Bone,AnimationChannelKind.Bone,Key.Number)).Select(Key=>{var number=Number(Key.Bone,AnimationChannelKind.Bone,Key.Number);return number==Key.Number?Key:Key with{Number=number};}),
            _metadata,FrameRate,
            _weightKeys.Where(Key=>Keep(Key.Morph,AnimationChannelKind.Morph,Key.Number)).Select(Key=>{var number=Number(Key.Morph,AnimationChannelKind.Morph,Key.Number);return number==Key.Number?Key:Key with{Number=number};}),
            _ikKeys.Where(Key=>Keep(Key.Bone,AnimationChannelKind.IK,Key.Number)).Select(Key=>{var number=Number(Key.Bone,AnimationChannelKind.IK,Key.Number);return number==Key.Number?Key:Key with{Number=number};}),
            _visibility.Where(Key=>Keep(string.Empty,AnimationChannelKind.Visibility,Key.Number)).Select(Key=>{var number=Number(string.Empty,AnimationChannelKind.Visibility,Key.Number);return number==Key.Number?Key:Key with{Number=number};}));
        var mappings=result.Retargeting;
        var retained=mappings.Where(Map=>result.KeyFrames(Map.Source,Map.Kind).Any()).ToArray();
        return retained.Length==mappings.Length?result:result.WithRetargeting(retained);
    }
    internal void Write(string path)=>AnimationFile.Write(this,path);
}
