using System.Numerics;

namespace FyuuStudio.Runtime;

internal sealed partial class WorldSession {
    /// @brief Creates one logical terrain with a stable invisible anchor; only resident chunk meshes own renderable payloads.
    internal unsafe WorldItemInfo AddTerrain(int samples){
        var size=GetEnvironment().ChunkSize;
        var source=new TerrainSource(samples,size,[]);source.Validate();
        var entry=new Entry{ID=_nextID++,Kind=WorldItemKind.PlacedDynamicGeometry,Name="Terrain",SourceAxes=SourceAxisConvention.ZUp,Terrain=source,TerrainChunks=[]};
        try{
            entry.TerrainMaterial=new NativeTerrainMaterial();
            float* vertices=stackalloc float[9];new Span<float>(vertices,9).Clear();
            var descriptor=new FyuuDynamicGeometryDescriptor{Geometry=new(){Positions=vertices,VertexCount=3},VertexCapacity=3};
            var transform=new FyuuTransform();transform.Rotation[3]=1;transform.Scale[0]=transform.Scale[1]=transform.Scale[2]=1;var configured=transform;
            NativeCall.Check(Error=>NativeMethods.Fyuu_WorldPlaceDynamicGeometry(_world,in descriptor,in configured,out entry.Handle,Error));
            NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetVisible(entry.Handle,0,Error));
            for(var y=-1;y<=0;++y){for(var x=-1;x<=0;++x){EnsureTerrainChunk(entry,source.CenterAt(new(x*size,y*size)));}}
            _entries.Add(entry);
        }catch{
            foreach(var handle in entry.PlacementParts){NativeMethods.Fyuu_WorldRemoveDynamicGeometry(handle,0);}
            NativeMethods.Fyuu_WorldRemoveDynamicGeometry(entry.Handle,0);entry.TerrainMaterial?.Dispose();throw;
        }
        if(_activeCamera!=0){
            Frame(_activeCamera,Vector3.Zero,size*.65f);
            var rotation=Quaternion.Normalize(RotationInput.InitialRotation(true)*Quaternion.CreateFromAxisAngle(Vector3.UnitX,-MathF.PI/4));
            var position=-Vector3.Transform(Vector3.UnitZ,rotation)*(size*1.6f);
            SetPosition(_activeCamera,position.X,position.Y,position.Z);SetRotation(_activeCamera,rotation.X,rotation.Y,rotation.Z,rotation.W);
        }
        return Describe(entry);
    }
    /// @brief Materializes one tile using global model-space positions; replacement preserves its native placement identity.
    private unsafe nint BuildTerrain(TerrainSource source,Vector2 center,nint placement){
        var samples=source.Samples;var positions=source.Positions(center);var uv=new float[samples*samples*2];var colors=new float[samples*samples*4];var indices=new uint[(samples-1)*(samples-1)*6];
        for(var y=0;y<samples;++y){for(var x=0;x<samples;++x){var vertex=y*samples+x;uv[vertex*2]=positions[vertex*3]/source.Size;uv[vertex*2+1]=positions[vertex*3+1]/source.Size;colors[vertex*4]=.16f;colors[vertex*4+1]=.35f;colors[vertex*4+2]=.12f;colors[vertex*4+3]=1;}}
        var corner=0;for(var y=0;y<samples-1;++y){for(var x=0;x<samples-1;++x){var a=(uint)(y*samples+x);indices[corner++]=a;indices[corner++]=a+1;indices[corner++]=a+(uint)samples+1;indices[corner++]=a;indices[corner++]=a+(uint)samples+1;indices[corner++]=a+(uint)samples;}}
        fixed(float* vertices=positions,texture=uv,tint=colors){fixed(uint* order=indices){
            var texcoords=new FyuuGeometryAttribute{Type=FyuuConfigurationType.GeometryUV,Values=texture};
            var color=new FyuuGeometryColors{Type=FyuuConfigurationType.GeometryColors,Colors=tint,Next=(nint)(&texcoords)};
            var descriptor=new FyuuDynamicGeometryDescriptor{Geometry=new(){Positions=vertices,VertexCount=(nuint)(samples*samples),Next=(nint)(&color)},Indices=order,IndexCount=(nuint)indices.Length,VertexCapacity=(nuint)(samples*samples),IndexCapacity=(nuint)indices.Length};
            var transform=new FyuuTransform();transform.Rotation[3]=1;transform.Scale[0]=transform.Scale[1]=transform.Scale[2]=1;var configured=transform;
            if(placement==0){NativeCall.Check(Error=>NativeMethods.Fyuu_WorldPlaceDynamicGeometry(_world,in descriptor,in configured,out placement,Error));}
            else{NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetGeometry(placement,in descriptor,Error));}
        }}
        return placement;
    }
    /// @brief Creates and configures a chunk transactionally; the dictionary becomes its sole native owner after successful insertion.
    private unsafe void EnsureTerrainChunk(Entry entry,Vector2 center){
        if(entry.TerrainChunks!.ContainsKey(center)){return;}
        var handle=BuildTerrain(entry.Terrain!,center,0);
        try{
            NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetMaterial(handle,entry.TerrainMaterial!,Error));
            var position=stackalloc float[4];var rotation=stackalloc float[4];var scale=stackalloc float[3];
            CopyTo(entry.Position,position,4);CopyTo(entry.Rotation,rotation,4);CopyTo(entry.Scale,scale,3);
            NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetPosition(handle,position,Error));
            NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetRotation(handle,rotation,Error));
            NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetScale(handle,scale,Error));
            NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetVisible(handle,entry.Visible?(byte)1:(byte)0,Error));
            nint binding=0;NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometryGetTransformAnimation(entry.Handle,out binding,Error));
            using(var owner=new NativeAnimationBinding(binding)){NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometrySetTransformAnimation(handle,owner.DangerousGetHandle(),Error));}
            entry.TerrainChunks.Add(center,handle);
        }catch{NativeMethods.Fyuu_WorldRemoveDynamicGeometry(handle,0);throw;}
    }
    /// @brief Maps the current camera through the completed native terrain transform, so rotation, scale and animation affect residency correctly.
    private unsafe Vector2? TerrainCameraCenter(Entry entry){
        if(!TryGetActiveCamera(out var camera)){return null;}
        var model=ReadTerrainTransform(entry);
        if(!Matrix4x4.Invert(model,out var inverse)){return null;}
        var point=Vector3.Transform(new(camera.Position[0],camera.Position[1],camera.Position[2]),inverse);
        return entry.Terrain!.CenterAt(new(point.X,point.Y));
    }
    /// @brief Converts stored placement values to the authoring-to-world transform used by archive metadata.
    private static Matrix4x4 TerrainModel(Entry entry)=>Matrix4x4.CreateScale(entry.Scale[0],entry.Scale[1],entry.Scale[2])*Matrix4x4.CreateFromQuaternion(new(entry.Rotation[0],entry.Rotation[1],entry.Rotation[2],entry.Rotation[3]))*Matrix4x4.CreateTranslation(entry.Position[0],entry.Position[1],entry.Position[2]);
    /// @brief Reads the completed native transform, including animation, before mapping current world centers.
    private unsafe Matrix4x4 ReadTerrainTransform(Entry entry){
        FyuuTransform transform=default;NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometryGetTransform(entry.Handle,out transform,Error));
        var pose=transform;
        return Matrix4x4.CreateScale(pose.Scale[0],pose.Scale[1],pose.Scale[2])*Matrix4x4.CreateFromQuaternion(new(pose.Rotation[0],pose.Rotation[1],pose.Rotation[2],pose.Rotation[3]))*Matrix4x4.CreateTranslation(pose.Position[0],pose.Position[1],pose.Position[2]);
    }
    /// @brief Retires distant native geometry and admits at most one nearest missing chunk per terrain per frame.
    internal void StreamTerrainChunks(){
        foreach(var entry in _entries){if(entry.Terrain is null){continue;}
            if(!entry.Visible){
                foreach(var handle in entry.TerrainChunks!.Values){NativeCall.Check(Error=>NativeMethods.Fyuu_WorldRemoveDynamicGeometry(handle,Error));}
                entry.TerrainChunks.Clear();entry.TerrainCenter=null;continue;
            }
            if(TerrainCameraCenter(entry) is not { } center){continue;}
            if(entry.TerrainCenter!=center){
                var extent=new Vector2(TerrainSource.LoadRadius*entry.Terrain.Size);
                var minimum=entry.Terrain.CenterAt(center-extent);var maximum=entry.Terrain.CenterAt(center+extent);
                foreach(var chunk in entry.TerrainChunks!.Keys.Where(Center=>Center.X<minimum.X||Center.X>maximum.X||Center.Y<minimum.Y||Center.Y>maximum.Y).ToArray()){
                    var handle=entry.TerrainChunks[chunk];NativeCall.Check(Error=>NativeMethods.Fyuu_WorldRemoveDynamicGeometry(handle,Error));entry.TerrainChunks.Remove(chunk);
                }
                entry.TerrainCenter=center;
            }
            for(var radius=0;radius<=TerrainSource.LoadRadius;++radius){var found=false;
                for(var y=-radius;y<=radius&&!found;++y){for(var x=-radius;x<=radius;++x){
                    if(Math.Max(Math.Abs(x),Math.Abs(y))!=radius){continue;}var chunk=entry.Terrain.CenterAt(center+new Vector2(x*entry.Terrain.Size,y*entry.Terrain.Size));
                    if(!entry.TerrainChunks!.ContainsKey(chunk)){EnsureTerrainChunk(entry,chunk);found=true;break;}
                }}if(found){break;}
            }
        }
    }
    /// @brief Bakes all authored chunks as well as the resident neighborhood into self-contained native payloads.
    internal void CommitTerrainSources(){
        foreach(var entry in _entries){if(entry.Terrain is not { } source){continue;}
            foreach(var chunk in source.Heights.Keys.SelectMany(source.SampleChunks).Distinct()){EnsureTerrainChunk(entry,chunk);}
            foreach(var chunk in entry.TerrainChunks!.ToArray()){BuildTerrain(source,chunk.Key,chunk.Value);}
            entry.TerrainCenter=null;
        }
    }
    internal Vector3[] ReadTerrainChunks(long ID){
        var entry=Require(ID);if(entry.TerrainChunks is null){return [];}
        var model=ReadTerrainTransform(entry);return entry.TerrainChunks.Keys.Select(Center=>Vector3.Transform(new Vector3(Center,0),model)).ToArray();
    }
    internal TerrainSource? ReadTerrain(long ID)=>FindEntry(ID)?.Terrain?.Copy();
    /// @brief Uploads only resident chunks affected by changed samples, updating every shared edge owner.
    internal void UpdateTerrain(long ID,TerrainSource source){
        source.Validate();var entry=Require(ID);
        if(entry.Terrain is not { } previous||previous.Samples!=source.Samples||previous.Size!=source.Size){throw new InvalidOperationException("Terrain topology cannot change during sculpting.");}
        var changed=previous.Heights.Keys.Concat(source.Heights.Keys).Distinct().Where(Key=>previous.Heights.GetValueOrDefault(Key)!=source.Heights.GetValueOrDefault(Key)).SelectMany(source.SampleChunks).Distinct().ToArray();
        entry.Terrain=source;
        try{UploadTerrainChunks(entry,changed);}catch{entry.Terrain=previous;UploadTerrainChunks(entry,changed);throw;}
    }
    private unsafe void UploadTerrainChunks(Entry entry,IEnumerable<Vector2> chunks){
        foreach(var chunk in chunks){if(!entry.TerrainChunks!.TryGetValue(chunk,out var handle)){continue;}
            var positions=entry.Terrain!.Positions(chunk);fixed(float* values=positions){var address=(nint)values;NativeCall.Check(Error=>NativeMethods.Fyuu_PlacedDynamicGeometryUpdateVertices(handle,0,(void*)address,(nuint)(positions.Length*sizeof(float)),0,Error));}
        }
    }
}
