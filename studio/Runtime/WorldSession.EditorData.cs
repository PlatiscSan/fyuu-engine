using System.Runtime.InteropServices;
using System.Numerics;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace FyuuStudio.Runtime;

/// @brief Associates a native placement with its square center expressed in world coordinates.
internal sealed record TerrainChunkPlacement(float CenterX,float CenterY,float CenterZ,ulong Placement);
/// @brief Editor-owned identity and grouping, linked by persistent native IDs rather than addresses.
internal sealed record WorldEditorItem(long ID,WorldItemKind Kind,string Name,SourceAxisConvention SourceAxes,ulong[] Placements,TerrainSource? Terrain,TerrainChunkPlacement[] Chunks,[property: JsonIgnore(Condition=JsonIgnoreCondition.WhenWritingNull)] bool? TerrainVisible);
/// @brief Complete editable action and its authoring baseline, independently of compressed runtime playback.
internal sealed record WorldActionSource(long Target,AnimationFile.DocumentData Document,uint EndFrame,uint Frame,bool Looping,bool Playing,bool Physics,bool HasSkeleton,float[] Initial);
/// @brief Optional Studio source chunk embedded in the same binary World as runtime payloads.
internal sealed record WorldEditorData(string Kind,int Version,WorldEditorItem[] Items,WorldActionSource[] Actions,long ActiveCamera) {
    internal static byte[] Capture(WorldSession world,IEnumerable<KeyValuePair<long,EditorAnimation>> actions) {
        var sources=actions.Select(Pair=>Pair.Value.Capture(Pair.Key)).ToArray();
        return JsonSerializer.SerializeToUtf8Bytes(new WorldEditorData("FyuuStudioWorldSource",5,world.CaptureItems(),sources,world.ActiveCameraID));
    }
    internal static WorldEditorData Decode(byte[] bytes) {
        var value=JsonSerializer.Deserialize<WorldEditorData>(bytes)??throw new InvalidDataException("World editor source is empty.");
        if(value.Kind!="FyuuStudioWorldSource"||value.Version!=5||value.Items is null||value.Actions is null){throw new InvalidDataException("Unsupported World editor source.");}
        return value;
    }
    /// @brief Rebuilds every editable action before the host publishes the candidate World; failures retire all candidate players.
    internal static Dictionary<long,EditorAnimation> RestoreActions(WorldSession world,WorldEditorData? source) {
        var result=new Dictionary<long,EditorAnimation>();
        try {
            if(source is not null){foreach(var action in source.Actions){result.Add(action.Target,EditorAnimation.Restore(world,action));}}
            return result;
        } catch {foreach(var action in result.Values){action.Dispose();}throw;}
    }
}

internal sealed partial class WorldSession {
    private WorldEditorData? _editorSource;
    /// @brief Transfers parsed source to the host, avoiding a second resident copy after actions have been reconstructed.
    internal WorldEditorData? TakeEditorSource() {
        var source=_editorSource;_editorSource=null;return source;
    }
    private static ulong NativeID(WorldItemKind kind,nint handle) {
        ulong value=0;
        NativeCall.Check(Error=>kind switch {
            WorldItemKind.PlacedStaticGeometry=>NativeMethods.Fyuu_PlacedStaticGeometryGetID(handle,out value,Error),
            WorldItemKind.PlacedDynamicGeometry=>NativeMethods.Fyuu_PlacedDynamicGeometryGetID(handle,out value,Error),
            WorldItemKind.Camera=>NativeMethods.Fyuu_PlacedCameraGetID(handle,out value,Error),
            WorldItemKind.Light=>NativeMethods.Fyuu_PlacedLightGetID(handle,out value,Error),
            _=>throw new InvalidDataException("Unknown World item kind.")
        });
        if(value==0){throw new InvalidDataException("An inactive placement cannot be saved as editor source.");}
        return value;
    }
    /// @brief Captures every logical group so mesh ownership and action targets survive native placement reordering.
    internal WorldEditorItem[] CaptureItems()=>_entries.Select(Entry=>{
        var model=TerrainModel(Entry);
        var chunks=Entry.TerrainChunks?.Select(Chunk=>{
            var center=Vector3.Transform(new Vector3(Chunk.Key,0),model);
            return new TerrainChunkPlacement(center.X,center.Y,center.Z,NativeID(Entry.Kind,Chunk.Value));
        }).ToArray()??[];
        return new WorldEditorItem(Entry.ID,Entry.Kind,Entry.Name,Entry.SourceAxes,
            new[]{Entry.Handle}.Concat(Entry.PlacementParts).Select(Handle=>NativeID(Entry.Kind,Handle)).ToArray(),Entry.Terrain,chunks,Entry.Terrain is null?null:Entry.Visible);
    }).ToArray();

    /// @brief Validates the complete editor association graph before replacing any candidate grouping.
    private void RestoreEditorSource() {
        nint pointer=0;NativeCall.Check(Error=>NativeMethods.Fyuu_WorldTakeEditorData(_world,out pointer,Error));
        if(pointer==0){return;}
        WorldEditorData source;
        using(var data=new NativeWorldData(pointer)) {
            nint address=0;nuint count=0;NativeCall.Check(Error=>NativeMethods.Fyuu_WorldDataGetBytes(data,out address,out count,Error));
            var bytes=new byte[checked((int)count)];Marshal.Copy(address,bytes,0,bytes.Length);source=WorldEditorData.Decode(bytes);
        }
        var native=_entries.ToDictionary(Entry=>(Entry.Kind,NativeID(Entry.Kind,Entry.Handle)));
        var used=new HashSet<(WorldItemKind,ulong)>();var IDs=new HashSet<long>();var grouped=new List<Entry>();
        foreach(var item in source.Items) {
            if(item is null||item.ID<=0||item.ID==long.MaxValue||!IDs.Add(item.ID)||string.IsNullOrWhiteSpace(item.Name)||!Enum.IsDefined(item.Kind)||!Enum.IsDefined(item.SourceAxes)||
                item.Chunks is null||item.Placements is not {Length:>0}||(item.Kind is WorldItemKind.Camera or WorldItemKind.Light&&item.Placements.Length!=1)) {
                throw new InvalidDataException("Invalid World editor item.");
            }
            var parts=new List<nint>();Entry? primary=null;
            foreach(var ID in item.Placements) {
                var key=(item.Kind,ID);
                if(!used.Add(key)||!native.TryGetValue(key,out var entry)){throw new InvalidDataException("World editor placement reference is missing or duplicated.");}
                if(primary is null){primary=entry;}else{parts.Add(entry.Handle);}
            }
            var first=primary!;
            if(item.Terrain is { } terrain){
                terrain.Validate();
                if(terrain.Size!=GetEnvironment().ChunkSize||item.TerrainVisible is null||item.Kind!=WorldItemKind.PlacedDynamicGeometry||item.Placements.Length!=item.Chunks.Length+1||item.SourceAxes!=SourceAxisConvention.ZUp){throw new InvalidDataException("Invalid terrain placement association.");}
            }
            Dictionary<Vector2,nint>? chunks=null;
            if(item.Terrain is { } field){
                if(first.Scale.Any(Value=>Value<=0)||!Matrix4x4.Invert(TerrainModel(first),out var inverse)){throw new InvalidDataException("Terrain transform must be invertible with positive scale.");}
                chunks=[];var mapped=new HashSet<ulong>();
                foreach(var chunk in item.Chunks){
                    if(chunk is null||!float.IsFinite(chunk.CenterX)||!float.IsFinite(chunk.CenterY)||!float.IsFinite(chunk.CenterZ)){throw new InvalidDataException("Invalid terrain center.");}
                    var point=Vector3.Transform(new(chunk.CenterX,chunk.CenterY,chunk.CenterZ),inverse);
                    var center=field.CenterAt(new(point.X,point.Y));var tolerance=MathF.Max(field.Size,1)*1e-4f;
                    if(MathF.Abs(point.Z)>tolerance||Vector2.Distance(new(point.X,point.Y),center)>tolerance||
                        chunk.Placement==item.Placements[0]||!item.Placements.Contains(chunk.Placement)||!mapped.Add(chunk.Placement)||
                        !native.TryGetValue((item.Kind,chunk.Placement),out var part)||!chunks.TryAdd(center,part.Handle)){
                        throw new InvalidDataException("Invalid terrain center association.");
                    }
                }
                parts.Clear();
            }else if(item.Chunks.Length!=0||item.TerrainVisible is not null){throw new InvalidDataException("Only terrain can contain chunk associations.");}
            grouped.Add(new Entry{ID=item.ID,Kind=item.Kind,Name=item.Name,SourceAxes=item.SourceAxes,Handle=first.Handle,Parts=parts,
                Position=first.Position,Rotation=first.Rotation,Scale=first.Scale,Visible=item.Terrain is null?first.Visible:item.TerrainVisible!.Value,Projection=first.Projection,FieldOfView=first.FieldOfView,
                OrthographicSize=first.OrthographicSize,NearPlane=first.NearPlane,FarPlane=first.FarPlane,Light=first.Light,Terrain=item.Terrain,TerrainChunks=chunks});
        }
        if(used.Count!=native.Count){throw new InvalidDataException("World editor source does not cover every native placement.");}
        if(source.ActiveCamera!=0&&!grouped.Any(Item=>Item.ID==source.ActiveCamera&&Item.Kind==WorldItemKind.Camera)){throw new InvalidDataException("World editor camera selection is invalid.");}
        var targets=new HashSet<long>();
        foreach(var action in source.Actions) {
            if(action is null||!IDs.Contains(action.Target)||!targets.Add(action.Target)||action.Document is null){throw new InvalidDataException("World action target is invalid or duplicated.");}
            var document=AnimationFile.Decode(action.Document);
            if(action.EndFrame is 0 or >100000||action.Frame>action.EndFrame||document.LastFrame>action.EndFrame){throw new InvalidDataException("World action range is invalid.");}
            EditorAnimation.ReadInitial(action.Initial);
        }
        _entries.Clear();_entries.AddRange(grouped);_activeCamera=source.ActiveCamera;
        foreach(var entry in _entries){if(entry.Terrain is not null){
            entry.TerrainMaterial=new NativeTerrainMaterial();
            foreach(var handle in entry.PlacementParts){NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetMaterial(handle,entry.TerrainMaterial,Error));}
        }}
        _nextID=IDs.Count==0?1:checked(IDs.Max()+1);_editorSource=source;
    }
}
