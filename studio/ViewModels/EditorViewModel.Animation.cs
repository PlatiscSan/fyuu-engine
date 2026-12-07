using System.Collections.ObjectModel;
using System.Numerics;
using System.Windows.Input;
using FyuuStudio.Runtime;

namespace FyuuStudio.ViewModels;

internal sealed partial class EditorViewModel {
    private AnimationSnapshot? _animation;
    private long _animationTarget;
    private int _animationRevision;
    private int _animationEditRevision;
    private bool _animationVisible,_animationPolling,_animationSeeking,_animationPreviewing,_autoKey;
    private uint _animationFrame;
    private AnimationChannel? _animationChannel;
    private AnimationTransform _animationPose=AnimationTransform.Identity;
    private Vector3 _animationEuler;
    private string _animationFilter=string.Empty;
    private float _animationWeight;
    private bool _animationSwitch=true;
    private readonly Stack<AnimationDocument> _animationUndo=[],_animationRedo=[];
    private bool _viewportPoseEditing;
    private AnimationTransform _viewportPoseStart;
    private int _viewportPoseRevision;
    private string? _viewportPoseChannel;
    private int _animationEditorMode,_animationCurveComponent;
    private IReadOnlyCollection<AnimationKeySelection> _selectedAnimationKeys=[];
    private AnimationChannel[] _timelineChannels=[];
    private AnimationDocument? _timelineDocument;
    private IReadOnlyList<AnimationTimelineTrack> _timelineTracks=[];
    private AnimationDocument? _animationClipboard;
    public ObservableCollection<AnimationChannel> AnimationChannels { get; }=[];
    public string AnimationChannelFilter {get=>_animationFilter;set{if(SetProperty(ref _animationFilter,value)){RaisePropertyChanged(nameof(VisibleAnimationChannels));}}}
    public IEnumerable<AnimationChannel> VisibleAnimationChannels=>AnimationChannels.Where(Channel=>string.IsNullOrWhiteSpace(AnimationChannelFilter)||Channel.Name.Contains(AnimationChannelFilter,StringComparison.OrdinalIgnoreCase));
    public ICommand ToggleAnimationPlaybackCommand {get;private set;}=null!;
    public ICommand InsertAnimationKeyCommand {get;private set;}=null!;
    public ICommand DeleteAnimationKeyCommand {get;private set;}=null!;
    public ICommand CopyAnimationKeysCommand {get;private set;}=null!;
    public ICommand PasteAnimationKeysCommand {get;private set;}=null!;
    public ICommand DuplicateAnimationKeysCommand {get;private set;}=null!;
    public ICommand PreviousAnimationKeyCommand {get;private set;}=null!;
    public ICommand NextAnimationKeyCommand {get;private set;}=null!;
    public ICommand FirstAnimationFrameCommand {get;private set;}=null!;
    public ICommand LastAnimationFrameCommand {get;private set;}=null!;
    public ICommand LoadAnimationCommand {get;private set;}=null!;
    public ICommand SaveAnimationCommand {get;private set;}=null!;
    public ICommand RetargetAnimationCommand {get;private set;}=null!;
    public ICommand UndoAnimationCommand {get;private set;}=null!;
    public ICommand RedoAnimationCommand {get;private set;}=null!;
    public bool AnimationVisible {get=>_animationVisible;set{if(SetProperty(ref _animationVisible,value)&&value){AnimationSelectionChanged();}}}
    public bool HasAnimation=>_animation is not null;
    public bool HasSkeleton=>AnimationChannels.Count>1;
    public bool AnimationPlaying=>_animation?.Playing==true;
    public string AnimationPlayLabel=>AnimationPlaying?"Ⅱ":"▶";
    public string AnimationTargetLabel=>SelectedWorldItem?.Name??"Select an object, camera or light";
    public bool IsBoneAnimationChannel=>SelectedAnimationChannel?.Kind==AnimationChannelKind.Bone;
    public bool IsMorphAnimationChannel=>SelectedAnimationChannel?.Kind==AnimationChannelKind.Morph;
    public bool IsSwitchAnimationChannel=>SelectedAnimationChannel?.Kind is AnimationChannelKind.IK or AnimationChannelKind.Visibility;
    public bool CanEditAnimationInterpolation=>IsBoneAnimationChannel&&HasCurrentAnimationKey&&HasAnimationCurveSegment;
    public float AnimationWeight {get=>_animationWeight;set{if(!float.IsFinite(value)||value==_animationWeight){return;}_animationWeight=value;++_animationEditRevision;_ = PreviewAnimationCoalescedAsync();}}
    public bool AnimationSwitch {get=>_animationSwitch;set{if(value==_animationSwitch){return;}_animationSwitch=value;++_animationEditRevision;_ = PreviewAnimationCoalescedAsync();}}
    public bool AnimationPhysics {get=>_animation?.Physics??true;set{if(_animation is { } state&&value!=state.Physics){Run(async()=>{var revision=_animationRevision;var result=await Host.SetAnimationPhysicsAsync(_animationTarget,value);if(AcceptAnimation(result,revision)){RaiseAnimation();}});}}}
    public string AnimationPoseLabel=>SelectedAnimationChannel is not { } channel?"Transform":channel.Kind switch{
        AnimationChannelKind.Morph=>"Morph weight",AnimationChannelKind.IK=>"IK enabled",AnimationChannelKind.Visibility=>"Model visible",
        _=>channel.Name==NativePlayer.ObjectTrack?"Object transform":"Bone offset from rest pose"};
    public string AnimationHint=>!HasAnimation?"Select a World item to create or edit its action.":_animation!.Document.Metadata.ContainsKey("vmd.modelName")?
        "MMD · Bone / morph / IK / visibility channels · Jolt rig physics when enabled · Retargeting preserves source keys":HasSkeleton?
        "Object + bone tracks · I insert · X delete · Space play · Wheel zoom · MMB pan":
        "Object track · Bone channels require skinning on a dynamic geometry placement.";
    public bool AnimationAutoKey {get=>_autoKey;set=>SetProperty(ref _autoKey,value);}
    public uint AnimationFrame {get=>_animationFrame;set{
        value=Math.Min(value,AnimationEndFrame);
        if(SetProperty(ref _animationFrame,value)){_ = SeekAnimationCoalescedAsync();}
    }}
    public uint AnimationEndFrame {get=>_animation?.EndFrame??250;set{if(_animation is { } state&&value!=state.EndFrame){Run(async()=>await CommitAnimationAsync(state.Document,value));}}}
    public double AnimationFPS {get=>_animation?.Document.FrameRate??24;set{
        if(_animation is { } state&&value!=state.Document.FrameRate){Run(async()=>await CommitAnimationAsync(new(state.Document.Name,state.Document.Keys,state.Document.Metadata,value,state.Document.WeightKeys,state.Document.IKKeys,state.Document.VisibilityKeys)));}
    }}
    public bool AnimationLoop {get=>_animation?.Looping??true;set{
        if(_animation is { } state&&value!=state.Looping){Run(async()=>{var revision=_animationRevision;var result=await Host.UpdateAnimationAsync(_animationTarget,state.Document,state.EndFrame,AnimationFrame,value,false);if(AcceptAnimation(result,revision)){RaiseAnimation();}});}
    }}
    public AnimationChannel? SelectedAnimationChannel {get=>_animationChannel;set{
        if(SetProperty(ref _animationChannel,value)){_timelineDocument=null;ReadAnimationPose();RaiseAnimation();}
    }}
    public IReadOnlyCollection<AnimationKeySelection> SelectedAnimationKeys {get=>_selectedAnimationKeys;set{
        if(SetProperty(ref _selectedAnimationKeys,value)){RaisePropertyChanged(nameof(HasSelectedAnimationKeys));}
    }}
    public bool HasSelectedAnimationKeys=>SelectedAnimationKeys.Count>0;
    public bool HasCopiedAnimationKeys=>_animationClipboard is not null;
    /// @brief Reuses track data during playback polling instead of recopying all selected channel keys every frame.
    public IReadOnlyList<AnimationTimelineTrack> AnimationTimelineTracks {get{
        if(_animation is not { } state){return [];}
        if(!ReferenceEquals(_timelineDocument,state.Document)){
            _timelineDocument=state.Document;
            var channels=_timelineChannels.Length>0?_timelineChannels:_animationChannel is { } channel?[channel]:Array.Empty<AnimationChannel>();
            _timelineTracks=channels.Select(Channel=>new AnimationTimelineTrack(Channel.Name,Channel.Kind,Channel.Label,state.Document.KeyFrames(Channel.Name,Channel.Kind).Order().ToArray())).ToArray();
        }
        return _timelineTracks;
    }}
    /// @brief Selects timeline rows independently of the active pose inspector channel.
    internal void SetTimelineChannels(IEnumerable<AnimationChannel> channels){
        var selected=channels.ToArray();
        if(_timelineChannels.SequenceEqual(selected)){return;}
        _timelineChannels=selected;_timelineDocument=null;
        SelectedAnimationKeys=SelectedAnimationKeys.Where(Key=>selected.Any(Channel=>Channel.Name==Key.Name&&Channel.Kind==Key.Kind)).ToArray();
        RaisePropertyChanged(nameof(AnimationTimelineTracks));
    }
    public IReadOnlyList<uint> AnimationKeys=>_animation is { } state&&_animationChannel is { } channel?
        state.Document.KeyFrames(channel.Name,channel.Kind).Order().ToArray():[];
    public IReadOnlyList<string> AnimationInterpolations {get;}=["Linear","Ease in/out","Custom"];
    public IReadOnlyList<string> AnimationEditors {get;}=["Dope Sheet","Timing curves"];
    public IReadOnlyList<string> AnimationCurveComponents {get;}=["Position X","Position Y","Position Z","Rotation"];
    public int AnimationEditorMode {get=>_animationEditorMode;set{if(value is <0 or >1){return;}if(SetProperty(ref _animationEditorMode,value)){RaiseAnimation();}}}
    public bool AnimationCurveEditorVisible=>_animationEditorMode==1;
    public int AnimationCurveComponent {get=>_animationCurveComponent;set{if(value is <0 or >3){return;}if(SetProperty(ref _animationCurveComponent,value)){RaiseAnimation();}}}
    private AnimationKey? IncomingCurveKey=>IsBoneAnimationChannel&&_animation is { } state&&_animationChannel is { } channel?
        state.Document.Keys.FirstOrDefault(Key=>Key.Bone==channel.Name&&Key.Number>=AnimationFrame):null;
    private AnimationKey? PreviousCurveKey=>IncomingCurveKey is { } next&&_animation is { } state?
        state.Document.Keys.LastOrDefault(Key=>Key.Bone==next.Bone&&Key.Number<next.Number):null;
    public bool HasAnimationCurveSegment=>PreviousCurveKey is not null;
    public bool CanEditAnimationCurve=>HasAnimationCurveSegment&&!AnimationPlaying&&CanOperate;
    public bool CanEditAnimationTimeline=>HasAnimation&&!AnimationPlaying&&CanOperate;
    public uint AnimationCurveStartFrame=>PreviousCurveKey?.Number??AnimationFrame;
    public uint AnimationCurveEndFrame=>IncomingCurveKey?.Number??AnimationFrame;
    public double AnimationCurveProgress=>AnimationCurveEndFrame==AnimationCurveStartFrame?0:
        (AnimationFrame-AnimationCurveStartFrame)/(double)(AnimationCurveEndFrame-AnimationCurveStartFrame);
    public string AnimationCurveSegmentLabel=>HasAnimationCurveSegment?$"{AnimationCurveStartFrame} → {AnimationCurveEndFrame}":"Select a key or an interval after the first key";
    public AnimationCurve AnimationTimingCurve=>IncomingCurveKey is { } key?_animationCurveComponent switch{
        0=>key.Curves.X,1=>key.Curves.Y,2=>key.Curves.Z,_=>key.Curves.Rotation}:AnimationCurve.Linear;
    public bool HasCurrentAnimationKey=>AnimationKeys.Contains(AnimationFrame);
    public int AnimationInterpolation {get{
            if(IncomingCurveKey is not { } key){return -1;}
            var curves=key.Curves;var ease=new AnimationCurve(.42f,0,.58f,1);
            if(curves==new AnimationCurves(AnimationCurve.Linear,AnimationCurve.Linear,AnimationCurve.Linear,AnimationCurve.Linear)){return 0;}
            return curves==new AnimationCurves(ease,ease,ease,ease)?1:2;
        }
        set{if(value is <0 or >1||value==AnimationInterpolation||_animation is not { } state||_animationChannel is not { } channel||!CanEditAnimationInterpolation){return;}
            var curve=value==0?AnimationCurve.Linear:new AnimationCurve(.42f,0,.58f,1);var curves=new AnimationCurves(curve,curve,curve,curve);
            Run(async()=>await CommitAnimationAsync(state.Document.SetCurves(channel.Name,AnimationFrame,curves)));
        }}
    /// @brief Commits one finished handle gesture; dragging the graph itself never rebuilds native playback.
    internal Task EditAnimationCurveAsync(AnimationCurve curve)=>OperationAsync(async()=>{
        if(!HasAnimationCurveSegment||AnimationPlaying||_animation is not { } state||IncomingCurveKey is not { } key){return;}
        curve.Validate();
        var curves=_animationCurveComponent switch{0=>key.Curves with{X=curve},1=>key.Curves with{Y=curve},2=>key.Curves with{Z=curve},_=>key.Curves with{Rotation=curve}};
        await CommitAnimationAsync(state.Document.SetCurves(key.Bone,key.Number,curves));
    });
    /// @brief Uses double for decimal UI conversion so displaying a float does not round it to seven decimal significant digits.
    public double AnimationPositionX {get=>_animationPose.Position.X;set=>EditAnimationPose(_animationPose with{Position=_animationPose.Position with{X=(float)value}});}
    public double AnimationPositionY {get=>_animationPose.Position.Y;set=>EditAnimationPose(_animationPose with{Position=_animationPose.Position with{Y=(float)value}});}
    public double AnimationPositionZ {get=>_animationPose.Position.Z;set=>EditAnimationPose(_animationPose with{Position=_animationPose.Position with{Z=(float)value}});}
    public double AnimationRotationX {get=>_animationEuler.X;set=>EditAnimationEuler(_animationEuler with{X=(float)value});}
    public double AnimationRotationY {get=>_animationEuler.Y;set=>EditAnimationEuler(_animationEuler with{Y=(float)value});}
    public double AnimationRotationZ {get=>_animationEuler.Z;set=>EditAnimationEuler(_animationEuler with{Z=(float)value});}
    public double AnimationScaleX {get=>_animationPose.Scale.X;set=>EditAnimationPose(_animationPose with{Scale=_animationPose.Scale with{X=(float)value}});}
    public double AnimationScaleY {get=>_animationPose.Scale.Y;set=>EditAnimationPose(_animationPose with{Scale=_animationPose.Scale with{Y=(float)value}});}
    public double AnimationScaleZ {get=>_animationPose.Scale.Z;set=>EditAnimationPose(_animationPose with{Scale=_animationPose.Scale with{Z=(float)value}});}
    private static StudioHost Host=>StudioApplication.Host??throw new InvalidOperationException("Studio Runtime is unavailable.");
    private void InitializeAnimationCommands() {
        ToggleAnimationPlaybackCommand=Command(async()=>{if(!HasAnimation){return;}var revision=_animationRevision;var state=await Host.PlayAnimationAsync(_animationTarget,!AnimationPlaying);if(AcceptAnimation(state,revision)){RaiseAnimation();}});
        InsertAnimationKeyCommand=Command(InsertAnimationKeyAsync);
        CopyAnimationKeysCommand=Command(()=>{
            if(_animation is { } state&&!AnimationPlaying&&HasSelectedAnimationKeys){
                _animationClipboard=state.Document.CopyKeys(SelectedAnimationKeys);RaisePropertyChanged(nameof(HasCopiedAnimationKeys));
                Status=$"Copied {SelectedAnimationKeys.Count} animation keys within this Action.";
            }
            return Task.CompletedTask;
        });
        PasteAnimationKeysCommand=Command(async()=>{if(_animationClipboard is { } copied&&!AnimationPlaying){await PasteAnimationKeysAsync(copied,AnimationFrame);}});
        DuplicateAnimationKeysCommand=Command(async()=>{
            if(_animation is { } state&&!AnimationPlaying&&HasSelectedAnimationKeys){
                var source=state.Document.CopyKeys(SelectedAnimationKeys);
                await PasteAnimationKeysAsync(source,checked(SelectedAnimationKeys.Max(Key=>Key.Frame)+1));
            }
        });
        DeleteAnimationKeyCommand=Command(async()=>{if(_animation is { } state&&_animationChannel is { } channel){
            var frames=SelectedAnimationKeys.Count>0?SelectedAnimationKeys:AnimationKeys.Contains(AnimationFrame)?[new AnimationKeySelection(channel.Name,channel.Kind,AnimationFrame)]:Array.Empty<AnimationKeySelection>();
            if(frames.Count==0){return;}
            await CommitAnimationAsync(state.Document.EditKeys(frames,null));SelectedAnimationKeys=[];
        }});
        PreviousAnimationKeyCommand=new RelayCommand(()=>AnimationFrame=AnimationKeys.LastOrDefault(Frame=>Frame<AnimationFrame));
        NextAnimationKeyCommand=new RelayCommand(()=>AnimationFrame=AnimationKeys.FirstOrDefault(Frame=>Frame>AnimationFrame,AnimationEndFrame));
        FirstAnimationFrameCommand=new RelayCommand(()=>AnimationFrame=0);
        LastAnimationFrameCommand=new RelayCommand(()=>AnimationFrame=AnimationEndFrame);
        LoadAnimationCommand=Command(async()=>{
            if(!HasAnimation||_dialogs is null){return;}var revision=_animationRevision;var path=await _dialogs.SelectMotionAsync();if(path is null){return;}
            if(revision==_animationRevision){await LoadAnimationAsync(path);}
        });
        RetargetAnimationCommand=Command(async()=>{
            if(_animation is not { } state||_dialogs is null){return;}var revision=_animationRevision;
            var bindings=await _dialogs.ConfigureAnimationRetargetingAsync(state.Document,AnimationChannels);
            if(bindings is not null&&revision==_animationRevision){await CommitAnimationAsync(state.Document.WithRetargeting(bindings));}
        });
        SaveAnimationCommand=Command(async()=>{
            if(_animation is not { } state||_dialogs is null){return;}
            var path=await _dialogs.SelectMotionSaveAsync(state.Document.Name+AnimationFile.Extension);if(path is null){return;}
            if(Path.GetExtension(path).Equals(".vmd",StringComparison.OrdinalIgnoreCase)&&state.Document.Keys.Any(Key=>Key.Bone==NativePlayer.ObjectTrack)){
                throw new InvalidOperationException("VMD cannot represent object transform tracks; save as .animation.json.");
            }
            await Task.Run(()=>state.Document.Write(path));Status=$"Saved animation to {path}.";
        });
        UndoAnimationCommand=Command(async()=>{if(_animationUndo.TryPeek(out var document)&&_animation is { } state){var revision=_animationRevision;await CommitAnimationAsync(document,Math.Max(AnimationEndFrame,document.LastFrame),false);if(revision==_animationRevision){_animationUndo.Pop();_animationRedo.Push(state.Document);}}});
        RedoAnimationCommand=Command(async()=>{if(_animationRedo.TryPeek(out var document)&&_animation is { } state){var revision=_animationRevision;await CommitAnimationAsync(document,Math.Max(AnimationEndFrame,document.LastFrame),false);if(revision==_animationRevision){_animationRedo.Pop();RememberAnimation(state.Document);}}});
    }
    /// @brief Loads one action and resolves missing tracks before publishing playback; cancellation preserves the current action.
    internal async Task LoadAnimationAsync(string path) {
        if(!HasAnimation||_dialogs is null){return;}var revision=_animationRevision;
        var document=await Task.Run(()=>AnimationFile.Read(path));if(revision!=_animationRevision){return;}
        var sources=document.Keys.Select(Key=>(AnimationChannelKind.Bone,Key.Bone)).Concat(document.WeightKeys.Select(Key=>(AnimationChannelKind.Morph,Key.Morph))).Concat(document.IKKeys.Select(Key=>(AnimationChannelKind.IK,Key.Bone))).Distinct();
        var mapped=document.Retargeting.ToDictionary(Value=>(Value.Kind,Value.Source));
        if(sources.Any(Source=>{
            var target=mapped.TryGetValue(Source,out var map)?map.Target:Source.Item2;
            return target is not null&&!AnimationChannels.Any(Channel=>Channel.Kind==Source.Item1&&Channel.Name==target);
        })){
            var bindings=await _dialogs.ConfigureAnimationRetargetingAsync(document,AnimationChannels);if(bindings is null||revision!=_animationRevision){return;}document=document.WithRetargeting(bindings);
        }
        await CommitAnimationAsync(document,Math.Max(AnimationEndFrame,document.LastFrame));
        if(revision==_animationRevision){_animationClipboard=null;RaisePropertyChanged(nameof(HasCopiedAnimationKeys));}
    }
    private void AnimationSelectionChanged() {
        ++_animationRevision;_animationClipboard=null;RaisePropertyChanged(nameof(HasCopiedAnimationKeys));SelectedAnimationKeys=[];_timelineChannels=[];_timelineDocument=null;_timelineTracks=[];RaisePropertyChanged(nameof(AnimationTargetLabel));
        if(!HasWorld||SelectedWorldItem is null){_animation=null;AnimationChannels.Clear();_animationChannel=null;_animationUndo.Clear();_animationRedo.Clear();RaisePropertyChanged(nameof(VisibleAnimationChannels));RaiseAnimation();return;}
        if(!AnimationVisible){return;}_ = OpenSelectedAnimationAsync(_animationRevision);
    }
    private async Task OpenSelectedAnimationAsync(int revision) {
        _animation=null;AnimationChannels.Clear();_animationChannel=null;_animationUndo.Clear();_animationRedo.Clear();RaiseAnimation();
        if(SelectedWorldItem is not { } item||!HasWorld){return;}
        try{
            var state=await Host.OpenAnimationAsync(item.ID);if(revision!=_animationRevision){return;}
            _animationTarget=item.ID;_animation=state;_animationFrame=state.Frame;
            foreach(var channel in state.Channels){AnimationChannels.Add(channel);}
            RaisePropertyChanged(nameof(VisibleAnimationChannels));
            SelectedAnimationChannel=AnimationChannels[0];ReadAnimationPose();RaiseAnimation();
        }catch(Exception failure){if(revision==_animationRevision){ReportError(failure.Message);}}
    }
    /// @brief Samples Runtime-owned playback only for UI display; this timer never advances animation time.
    internal async Task PollAnimationAsync() {
        if(_animationPolling||_animationPreviewing||_animationSeeking||!CanOperate||!AnimationPlaying||!AnimationVisible){return;}_animationPolling=true;var revision=_animationRevision;
        try{
            var state=await Host.ReadAnimationAsync(_animationTarget);if(revision!=_animationRevision||state is null||_animationPreviewing||_animationSeeking||!CanOperate){return;}
            _animation=state;_animationFrame=state.Frame;ReadAnimationPose();RaiseAnimation();
        }catch(Exception failure){_animation=null;RaiseAnimation();ReportError(failure.Message);}
        finally{_animationPolling=false;}
    }
    private async Task SeekAnimationCoalescedAsync() {
        if(_animationSeeking||_animation is null){return;}_animationSeeking=true;var revision=_animationRevision;
        try{uint requested;do{
            requested=_animationFrame;var state=await Host.SeekAnimationAsync(_animationTarget,requested);
            if(revision!=_animationRevision){return;}_animation=state;
        }while(requested!=_animationFrame);ReadAnimationPose();RaiseAnimation();}
        catch(Exception failure){if(revision==_animationRevision){ReportError(failure.Message);}}finally{_animationSeeking=false;if(revision!=_animationRevision&&_animation is { } current&&AnimationFrame!=current.Frame){_ = SeekAnimationCoalescedAsync();}}
    }
    private void ReadAnimationPose() {
        if(_animation is not { } state||_animationChannel is not { } channel){return;}
        if(channel.Kind!=AnimationChannelKind.Bone){
            _animationWeight=state.Document.EvaluateWeight(channel.Name,AnimationFrame);
            _animationSwitch=channel.Kind==AnimationChannelKind.Visibility?state.Document.EvaluateVisibility(AnimationFrame):state.Document.EvaluateIK(channel.Name,AnimationFrame);return;
        }
        if(channel.Name==NativePlayer.ObjectTrack&&!state.Document.Keys.Any(Key=>Key.Bone==channel.Name)&&SelectedWorldItem is { } item){
            _animationPose=new(new(item.Position[0],item.Position[1],item.Position[2]),new(item.Rotation[0],item.Rotation[1],item.Rotation[2],item.Rotation[3]),new(item.Scale[0],item.Scale[1],item.Scale[2]));
        }else{var pose=state.Document.Evaluate(channel.Name,AnimationFrame);_animationPose=new(pose.Translation,pose.Rotation,pose.Scale);}
        var q=_animationPose.Rotation;
        _animationEuler=new(MathF.Atan2(2*(q.W*q.X+q.Y*q.Z),1-2*(q.X*q.X+q.Y*q.Y)),MathF.Asin(Math.Clamp(2*(q.W*q.Y-q.Z*q.X),-1,1)),MathF.Atan2(2*(q.W*q.Z+q.X*q.Y),1-2*(q.Y*q.Y+q.Z*q.Z)));
        _animationEuler*=180/MathF.PI;
    }
    private void EditAnimationEuler(Vector3 degrees) {
        if(degrees==_animationEuler){return;}
        var radians=degrees*(MathF.PI/180);
        EditAnimationPose(_animationPose with{Rotation=Quaternion.Normalize(Quaternion.CreateFromAxisAngle(Vector3.UnitZ,radians.Z)*Quaternion.CreateFromAxisAngle(Vector3.UnitY,radians.Y)*Quaternion.CreateFromAxisAngle(Vector3.UnitX,radians.X))});
        _animationEuler=degrees;
    }
    private void EditAnimationPose(AnimationTransform pose) {
        if(_animation is null||pose==_animationPose){return;}
        try{_ = new AnimationDocument("validation",[new("pose",0,pose.Position,pose.Rotation,pose.Scale,AnimationCurves.Linear)]);}
        catch(Exception failure){ReportError(failure.Message);return;}
        _animationPose=pose;++_animationEditRevision;_ = PreviewAnimationCoalescedAsync();
    }
    private async Task PreviewAnimationCoalescedAsync() {
        if(_animationPreviewing||_animationChannel is null){return;}_animationPreviewing=true;var revision=_animationRevision;
        var initialEdit=_animationEditRevision;
        var original=_animation?.Document;var record=AnimationAutoKey&&!_viewportPoseEditing;
        try{AnimationTransform requested;int processed;do{
            processed=_animationEditRevision;
            requested=_animationPose;var channel=_animationChannel;
            var state=channel.Kind==AnimationChannelKind.Bone?await Host.PreviewAnimationAsync(_animationTarget,channel.Name,AnimationFrame,requested,record):
                await Host.PreviewAnimationScalarAsync(_animationTarget,channel.Kind,channel.Name,AnimationFrame,channel.Kind==AnimationChannelKind.Morph?_animationWeight:_animationSwitch?1:0,record);
            if(revision!=_animationRevision){return;}_animation=state;
        }while(processed!=_animationEditRevision);if(record&&original is not null){RememberAnimation(original);_animationRedo.Clear();}RaiseAnimation();}
        catch(Exception failure){if(revision==_animationRevision){ReportError(failure.Message);}}finally{_animationPreviewing=false;if(revision!=_animationRevision&&_animation is not null&&initialEdit!=_animationEditRevision){_ = PreviewAnimationCoalescedAsync();}}
    }
    private async Task InsertAnimationKeyAsync() {
        if(_animation is not { } state||_animationChannel is not { } channel){return;}
        var changed=channel.Kind switch{
            AnimationChannelKind.Morph=>state.Document.SetWeightKey(channel.Name,AnimationFrame,_animationWeight),
            AnimationChannelKind.IK=>state.Document.SetIKKey(channel.Name,AnimationFrame,_animationSwitch),
            AnimationChannelKind.Visibility=>state.Document.SetVisibilityKey(AnimationFrame,_animationSwitch),
            _=>state.Document.SetKey(channel.Name,AnimationFrame,_animationPose.Position,_animationPose.Rotation,_animationPose.Scale)};
        await CommitAnimationAsync(changed);
    }
    /// @brief Starts one viewport gesture; automatic recording is deferred until release for a single undo step.
    internal AnimationTransform? BeginViewportPose() {
        if(_viewportPoseEditing||_animationPreviewing||_animationSeeking||!CanOperate||AnimationPlaying||!IsBoneAnimationChannel){return null;}
        _viewportPoseEditing=true;_viewportPoseStart=_animationPose;_viewportPoseRevision=_animationRevision;_viewportPoseChannel=_animationChannel!.Name;
        return _viewportPoseStart;
    }
    /// @brief Previews a captured local pose only while its original target and channel remain selected.
    internal void PreviewViewportPose(AnimationTransform pose) {
        if(_viewportPoseEditing&&_viewportPoseRevision==_animationRevision&&_viewportPoseChannel==_animationChannel?.Name){EditAnimationPose(pose);RaiseAnimation();}
    }
    /// @brief Restores the starting pose on cancellation or commits one automatic key after queued previews retire.
    internal async Task FinishViewportPoseAsync(bool cancel) {
        if(!_viewportPoseEditing){return;}
        try {
            if(_viewportPoseRevision!=_animationRevision||_viewportPoseChannel!=_animationChannel?.Name){return;}
            if(cancel){PreviewViewportPose(_viewportPoseStart);}
            while(_animationPreviewing){await Task.Delay(10);}
            if(!cancel&&AnimationAutoKey&&_viewportPoseRevision==_animationRevision&&_viewportPoseChannel==_animationChannel?.Name){await InsertAnimationKeyAsync();}
        } catch(Exception failure){ReportError(failure.Message);}
        finally {_viewportPoseEditing=false;}
    }
    /// @brief Commits a complete timeline gesture as one native rebuild and one history entry.
    internal void MoveAnimationKeys(IReadOnlyCollection<AnimationKeySelection> frames,long offset)=>Run(async()=>{
        if(_animation is not { } state||_animationChannel is not { } channel||AnimationPlaying){return;}
        var revision=_animationRevision;
        await CommitAnimationAsync(state.Document.EditKeys(frames,offset));
        if(revision==_animationRevision){SelectedAnimationKeys=frames.Select(Key=>Key with{Frame=checked((uint)(Key.Frame+offset))}).ToArray();}
    });
    /// @brief Validates the whole paste against the editing range before submitting one rebuild and one history entry.
    private async Task PasteAnimationKeysAsync(AnimationDocument copied,uint firstFrame){
        if(_animation is not { } state){return;}
        var keys=copied.KeySelections.ToArray();var offset=(long)firstFrame-keys.Min(Key=>Key.Frame);
        if(firstFrame>AnimationEndFrame||keys.Any(Key=>Key.Frame+offset>AnimationEndFrame)){
            throw new InvalidOperationException("The pasted keys exceed the animation range; extend End before pasting.");
        }
        var revision=_animationRevision;
        await CommitAnimationAsync(state.Document.PasteKeys(copied,firstFrame));
        if(revision!=_animationRevision){return;}
        SelectedAnimationKeys=keys.Select(Key=>Key with{
            Name=Key.Kind==AnimationChannelKind.Visibility?AnimationChannels.First(Channel=>Channel.Kind==AnimationChannelKind.Visibility).Name:Key.Name,
            Frame=checked((uint)(Key.Frame+offset))}).ToArray();
        Status=$"Pasted {keys.Length} animation keys on their original channels.";
    }
    private async Task CommitAnimationAsync(AnimationDocument document,uint? end=null,bool history=true) {
        if(_animation is not { } state){return;}
        var revision=_animationRevision;
        var result=await Host.UpdateAnimationAsync(_animationTarget,document,end??state.EndFrame,AnimationFrame,state.Looping,false);
        if(revision!=_animationRevision){return;}
        if(history&&!ReferenceEquals(document,state.Document)){RememberAnimation(state.Document);_animationRedo.Clear();}
        _animation=result;_animationFrame=Math.Min(_animationFrame,result.EndFrame);
        SelectedAnimationKeys=SelectedAnimationKeys.GroupBy(Key=>(Key.Name,Key.Kind)).SelectMany(Group=>{
            var frames=result.Document.KeyFrames(Group.Key.Name,Group.Key.Kind).ToHashSet();return Group.Where(Key=>frames.Contains(Key.Frame));
        }).ToArray();ReadAnimationPose();RaiseAnimation();
    }
    /// @brief Prevents an old object's asynchronous result from replacing the newly selected action.
    private bool AcceptAnimation(AnimationSnapshot state,int revision){if(revision!=_animationRevision){return false;}_animation=state;return true;}
    /// @brief Bounds retained undo documents so a long editing session cannot keep every historical action alive.
    private void RememberAnimation(AnimationDocument document){
        var keys=0;var keep=new List<AnimationDocument>();
        foreach(var item in _animationUndo.Prepend(document)){
            var count=item.Keys.Count+item.WeightKeys.Count+item.IKKeys.Count+item.VisibilityKeys.Count;
            if(keep.Count==64||count>200_000-keys){break;}keys+=count;keep.Add(item);
        }
        _animationUndo.Clear();for(var index=keep.Count-1;index>=0;--index){_animationUndo.Push(keep[index]);}
    }
    private void RaiseAnimation() {
        RaisePropertyChanged(nameof(AnimationTimelineTracks));
        RaisePropertyChanged(nameof(CanEditAnimationTimeline));
        foreach(var name in new[]{nameof(HasAnimation),nameof(HasSkeleton),nameof(AnimationHint),nameof(AnimationFrame),nameof(AnimationEndFrame),nameof(AnimationFPS),nameof(AnimationLoop),nameof(AnimationPlaying),nameof(AnimationPlayLabel),nameof(AnimationKeys),nameof(AnimationPoseLabel),nameof(HasCurrentAnimationKey),nameof(AnimationInterpolation),
            nameof(IsBoneAnimationChannel),nameof(IsMorphAnimationChannel),nameof(IsSwitchAnimationChannel),nameof(CanEditAnimationInterpolation),nameof(AnimationWeight),nameof(AnimationSwitch),nameof(AnimationPhysics),
            nameof(AnimationPositionX),nameof(AnimationPositionY),nameof(AnimationPositionZ),nameof(AnimationRotationX),nameof(AnimationRotationY),nameof(AnimationRotationZ),nameof(AnimationScaleX),nameof(AnimationScaleY),nameof(AnimationScaleZ)}){RaisePropertyChanged(name);}
        foreach(var name in new[]{nameof(AnimationCurveEditorVisible),nameof(HasAnimationCurveSegment),nameof(CanEditAnimationCurve),nameof(AnimationCurveStartFrame),nameof(AnimationCurveEndFrame),nameof(AnimationCurveSegmentLabel),nameof(AnimationTimingCurve),nameof(AnimationCurveProgress)}){RaisePropertyChanged(name);}
    }
}
