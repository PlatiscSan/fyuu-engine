namespace FyuuStudio.Runtime;

internal sealed partial class StudioHost {
    /// @brief Creates terrain only in the current editable World, between serialization and replacement operations.
    internal Task<WorldItemInfo> AddTerrainAsync(int samples){
        if(!_previewReady||_disposed){throw new InvalidOperationException("Open a World before creating terrain.");}
        var world=_world;
        return _worker.InvokeAsync(()=>{
            if(!ReferenceEquals(world,_world)||_serializationTask is {IsCompleted:false}||_worldChangeTask is {IsCompleted:false}){throw new InvalidOperationException("Wait for the World operation before creating terrain.");}
            var item=_world.AddTerrain(samples);Wake();return item;
        });
    }
    internal Task<TerrainSource?> ReadTerrainAsync(long ID)=>_worker.InvokeAsync(()=>_world.ReadTerrain(ID));
    /// @brief Copies the resident center positions on its owner thread for residency diagnostics.
    internal Task<System.Numerics.Vector3[]> ReadTerrainChunksAsync(long ID)=>_worker.InvokeAsync(()=>_world.ReadTerrainChunks(ID));
    /// @brief Owns the queued height snapshot and rejects edits against a replaced World or an active serialization.
    internal Task UpdateTerrainAsync(long ID,TerrainSource source){
        var snapshot=source.Copy();var world=_world;
        return _worker.InvokeAsync(()=>{
            if(!ReferenceEquals(world,_world)||_serializationTask is {IsCompleted:false}||_worldChangeTask is {IsCompleted:false}){throw new InvalidOperationException("Wait for the World operation before sculpting.");}
            _world.UpdateTerrain(ID,snapshot);Wake();
        });
    }
}
