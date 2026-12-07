using System.Numerics;
using System.Windows.Input;
using FyuuStudio.Runtime;

namespace FyuuStudio.ViewModels;

internal sealed partial class EditorViewModel {
    private sealed record TerrainEdit(long[] Indices,float[] Before,float[] After);
    private TerrainSource? _terrain;
    private Dictionary<long,float>? _terrainBefore;
    private long _terrainTarget;
    private int _terrainRevision,_terrainUploadVersion;
    private Task _terrainUpload=Task.CompletedTask;
    private Task _terrainEnd=Task.CompletedTask;
    private readonly Stack<TerrainEdit> _terrainUndo=[],_terrainRedo=[];
    private bool _terrainEnabled=true;
    private double _terrainRadius=2.5,_terrainStrength=.3;
    private int _terrainMode;
    public ICommand AddTerrainCommand {get;private set;}=null!;
    public ICommand UndoTerrainCommand {get;private set;}=null!;
    public ICommand RedoTerrainCommand {get;private set;}=null!;
    public bool IsTerrainSelected=>SelectedWorldItem?.IsTerrain==true;
    public bool TerrainEnabled {get=>_terrainEnabled;set=>SetProperty(ref _terrainEnabled,value);}
    public double TerrainRadius {get=>_terrainRadius;set{if(double.IsFinite(value)&&value is >=.1 and <=128){SetProperty(ref _terrainRadius,value);}}}
    public double TerrainStrength {get=>_terrainStrength;set{if(double.IsFinite(value)&&value is >=.001 and <=8){SetProperty(ref _terrainStrength,value);}}}
    public int TerrainMode {get=>_terrainMode;set{if(value is >=0 and <=2){SetProperty(ref _terrainMode,value);}}}
    public IReadOnlyList<string> TerrainModes {get;}=["Raise","Lower","Smooth"];
    internal TerrainSource? Terrain=>_terrain;
    private void InitializeTerrainCommands(){
        AddTerrainCommand=Command(async()=>{
            if(!HasWorld){throw new InvalidOperationException("Create or open a World first.");}
            var item=await Host.AddTerrainAsync(65);RefreshWorld(item.ID);TerrainEnabled=true;
        });
        UndoTerrainCommand=Command(()=>RestoreTerrainEditAsync(false));
        RedoTerrainCommand=Command(()=>RestoreTerrainEditAsync(true));
    }
    /// @brief Keeps the selected authoring copy on the UI thread; stale worker replies never replace a new selection.
    private async void TerrainSelectionChanged(){
        var revision=++_terrainRevision;var item=SelectedWorldItem;
        var pending=EndTerrainStrokeAsync(true);_terrain=null;_terrainUndo.Clear();_terrainRedo.Clear();
        RaisePropertyChanged(nameof(IsTerrainSelected));
        try{
            await pending;if(revision!=_terrainRevision||item is not {IsTerrain:true}){return;}
            var source=await Host.ReadTerrainAsync(item.ID);
            if(revision==_terrainRevision&&SelectedWorldItem?.ID==item.ID){_terrain=source;_terrainTarget=item.ID;}
        }catch(Exception failure){ReportError(failure.Message);}
    }
    internal bool BeginTerrainStroke(){
        if(!_terrainEnd.IsCompleted||!CanOperate||!TerrainEnabled||_terrain is null||_terrainBefore is not null||SelectedWorldItem?.ID!=_terrainTarget){return false;}
        _terrainBefore=new(_terrain.Heights);return true;
    }
    internal void StampTerrain(Vector2 point,bool invert){
        if(_terrainBefore is null||_terrain is not { } source){return;}
        var amount=(float)TerrainStrength*(TerrainMode==1?-1:1)*(invert?-1:1);
        source.Stamp(point,(float)TerrainRadius,amount,TerrainMode==2);++_terrainUploadVersion;
        if(_terrainUpload.IsCompleted&&!_terrainUpload.IsFaulted){_terrainUpload=UploadTerrainPreviewAsync(source,_terrainTarget,_terrainRevision);}
    }
    /// @brief Coalesces rapid pointer updates into at most one queued native upload plus the latest UI height state.
    private async Task UploadTerrainPreviewAsync(TerrainSource source,long target,int revision){
        var version=-1;
        while(version!=_terrainUploadVersion&&revision==_terrainRevision){version=_terrainUploadVersion;await Host.UpdateTerrainAsync(target,source);}
    }
    internal Task EndTerrainStrokeAsync(bool cancel){
        if(!_terrainEnd.IsCompleted){return _terrainEnd;}
        return _terrainEnd=FinishTerrainStrokeAsync(cancel);
    }
    private async Task FinishTerrainStrokeAsync(bool cancel){
        if(_terrainBefore is not { } before||_terrain is not { } source){return;}
        _terrainBefore=null;var target=_terrainTarget;var revision=_terrainRevision;
        if(cancel){source.Heights.Clear();foreach(var sample in before){source.Heights.Add(sample.Key,sample.Value);}++_terrainUploadVersion;}
        try{
            await _terrainUpload;
            await Host.UpdateTerrainAsync(target,source);
            if(cancel){return;}
            if(revision!=_terrainRevision){return;}
            var indices=before.Keys.Concat(source.Heights.Keys).Distinct().Where(Index=>before.GetValueOrDefault(Index)!=source.Heights.GetValueOrDefault(Index)).ToArray();
            if(indices.Length==0){return;}
            _terrainUndo.Push(new(indices,indices.Select(Index=>before.GetValueOrDefault(Index)).ToArray(),indices.Select(Index=>source.Heights.GetValueOrDefault(Index)).ToArray()));_terrainRedo.Clear();
            var keep=_terrainUndo.Take(32).ToList();var count=0;keep=keep.TakeWhile(Edit=>{count+=Edit.Indices.Length;return count<=262144;}).ToList();
            _terrainUndo.Clear();for(var i=keep.Count-1;i>=0;--i){_terrainUndo.Push(keep[i]);}
        }catch(Exception failure){
            source.Heights.Clear();foreach(var sample in before){source.Heights.Add(sample.Key,sample.Value);}
            try{await Host.UpdateTerrainAsync(target,source);}catch{/** @brief The original upload failure remains the user-facing diagnosis if the World has already retired. */}
            ReportError(failure.Message);
        }finally{_terrainUpload=Task.CompletedTask;}
    }
    private async Task RestoreTerrainEditAsync(bool redo){
        if(!_terrainEnd.IsCompleted||_terrainBefore is not null||_terrain is not { } source){return;}
        var revision=_terrainRevision;
        var from=redo?_terrainRedo:_terrainUndo;var to=redo?_terrainUndo:_terrainRedo;
        if(!from.TryPeek(out var edit)){return;}var values=redo?edit.After:edit.Before;var previous=redo?edit.Before:edit.After;
        for(var i=0;i<edit.Indices.Length;++i){source.SetHeight(edit.Indices[i],values[i]);}
        try{await Host.UpdateTerrainAsync(_terrainTarget,source);if(revision==_terrainRevision){from.Pop();to.Push(edit);}}
        catch{for(var i=0;i<edit.Indices.Length;++i){source.SetHeight(edit.Indices[i],previous[i]);}throw;}
    }
}
