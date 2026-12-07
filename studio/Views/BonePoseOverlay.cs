using System.Globalization;
using System.Numerics;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using Avalonia.Threading;
using FyuuStudio.Runtime;
using FyuuStudio.ViewModels;

namespace FyuuStudio.Views;

/// @brief Selects solved bones and manipulates local pose offsets above the offscreen frame, without owning native resources.
internal sealed class BonePoseOverlay:Control {
    private static readonly Vector3[] Axes=[Vector3.UnitX,Vector3.UnitY,Vector3.UnitZ];
    private static readonly Pen[] Pens=[new(Brushes.IndianRed,2),new(Brushes.LimeGreen,2),new(Brushes.DodgerBlue,2)];
    private static readonly Pen BonePen=new(new SolidColorBrush(Color.FromArgb(130,170,215,207)),1);
    private readonly DispatcherTimer _timer;
    private PoseBone[] _bones=[];
    private FyuuCamera? _camera;
    private bool _reading,_translate;
    private long _target;
    private IPointer? _pointer;
    private AnimationTransform _start;
    private Vector2 _press,_screenCenter;
    private Vector3 _center,_normal,_radial,_translationAxis;
    private int _axis;
    private FyuuCamera _dragCamera;
    private EditorViewModel? _dragEditor;
    private string? _dragBone;
    private StreamGeometry? _boneLines,_jointDots;
    private Size _geometrySize;
    private bool _geometryDirty=true;
    private StreamGeometry[] _handles=[];
    private PoseBone? _handleBone;
    private bool _handleTranslate;
    private long _interactiveUntil;
    private string? _hoveredBone,_geometrySelection,_geometryHover;
    private FormattedText? _hoverLabel;
    private static readonly IBrush Backdrop=new SolidColorBrush(Color.FromArgb(190,25,30,36));
    private readonly FormattedText _moveLabel=new("Pose · Move · G move / R rotate · I key · Esc cancel",CultureInfo.InvariantCulture,FlowDirection.LeftToRight,Typeface.Default,11,Brushes.White);
    private readonly FormattedText _rotateLabel=new("Pose · Rotate · G move / R rotate · I key · Esc cancel",CultureInfo.InvariantCulture,FlowDirection.LeftToRight,Typeface.Default,11,Brushes.White);
    internal bool Translate {get=>_translate;set{if(_pointer is null){_translate=value;InvalidateVisual();}}}
    public BonePoseOverlay() {
        Focusable=true;
        _timer=new DispatcherTimer(TimeSpan.FromMilliseconds(100),DispatcherPriority.Background,async (_,_)=>{
            if(_pointer is null&&Environment.TickCount64>=_interactiveUntil){await RefreshAsync();}
        });
    }
    internal void UpdateCamera(FyuuCamera? camera){if(OriginAxesOverlay.SameCamera(_camera,camera)){return;}_camera=camera;if(camera is null){SetHover(null);}_geometryDirty=true;InvalidateVisual();}
    /// @brief Follows presented frames during input; a short tail also observes the final asynchronous simulation update after release.
    internal void FramePresented(FyuuCamera? camera) {
        UpdateCamera(camera);
        if(_pointer is not null||Environment.TickCount64<_interactiveUntil){_ = RefreshAsync();}
    }
    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs e){base.OnAttachedToVisualTree(e);_timer.Start();}
    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e){End(true);_timer.Stop();_bones=[];base.OnDetachedFromVisualTree(e);}
    /// @brief Reads at most one pose snapshot at a time and discards replies for a replaced selection.
    private async Task RefreshAsync() {
        if(_reading||!IsEffectivelyVisible){return;}
        if(DataContext is not EditorViewModel editor||!editor.AnimationVisible||!editor.HasSkeleton||editor.AnimationPlaying||editor.SelectedWorldItem is not { } item){_bones=[];_geometryDirty=true;InvalidateVisual();return;}
        _reading=true;var host=StudioApplication.Host;
        try {
            if(host is null){return;}
            var bones=await host.ReadAnimationBonesAsync(item.ID);
            if(editor.SelectedWorldItem?.ID==item.ID&&editor.AnimationVisible){
                if(_target!=item.ID||!bones.AsSpan().SequenceEqual(_bones)){_bones=bones;_geometryDirty=true;}
                _target=item.ID;InvalidateVisual();
            }
        } catch(Exception failure){_bones=[];_geometryDirty=true;editor.ReportError(failure.Message);}
        finally {_reading=false;}
    }
    private Vector2 Size=>new((float)Bounds.Width,(float)Bounds.Height);
    private bool Project(Vector3 world,out Vector2 point){point=default;return _camera is { } camera&&PoseGeometry.Project(world,camera,Size,out point);}
    private static Point Point(Vector2 value)=>new(value.X,value.Y);
    /// @brief Prefers a nearby joint, then a nearby bone segment, including bones omitted from the drawing layer.
    internal string? PickBone(Vector2 screen,float radius=8) {
        var closest=radius;string? selected=null;
        foreach(var candidate in _bones){if(Project(candidate.World.Translation,out var value)){var distance=Vector2.Distance(value,screen);if(distance<closest){closest=distance;selected=candidate.Name;}}}
        if(selected is not null){return selected;}
        foreach(var candidate in _bones){if(candidate.Parent>=0&&Project(candidate.World.Translation,out var value)&&Project(_bones[candidate.Parent].World.Translation,out var parent)){var distance=PoseGeometry.SegmentDistance(screen,parent,value);if(distance<closest){closest=distance;selected=candidate.Name;}}}
        return selected;
    }
    private PoseBone? Selected {
        get {
            if(DataContext is EditorViewModel editor&&editor.SelectedWorldItem?.ID==_target){foreach(var bone in _bones){if(bone.Name==editor.SelectedAnimationChannel?.Name){return bone;}}}
            return null;
        }
    }
    /// @brief Chooses a constant screen-size handle while preserving the actual parent/local axis direction.
    private bool Handle(PoseBone bone,int axis,out Vector3 direction,out float length) {
        direction=Vector3.TransformNormal(Axes[axis],_translate?bone.ParentWorld:bone.World);length=0;
        if(direction.LengthSquared()<1e-12f||!Project(bone.World.Translation,out var center)){return false;}
        if(_translate){if(!Project(bone.World.Translation+direction,out var end)){return false;}length=60/Math.Max(1e-4f,(end-center).Length());}
        else {
            direction=Vector3.Normalize(direction);
            if(_camera is not { } camera){return false;}
            unsafe {
                var right=Vector3.Transform(Vector3.UnitX,new Quaternion(camera.Rotation[0],camera.Rotation[1],camera.Rotation[2],camera.Rotation[3]));
                if(!Project(bone.World.Translation+right,out var end)){return false;}length=55/Math.Max(1e-4f,(end-center).Length());
            }
        }
        return true;
    }
    private static Vector3 Ring(Vector3 center,Vector3 normal,float radius,int step) {
        var u=Vector3.Normalize(Vector3.Cross(normal,MathF.Abs(normal.Z)<.9f?Vector3.UnitZ:Vector3.UnitY));
        var v=Vector3.Cross(normal,u);var angle=step*(2*MathF.PI/48);
        return center+radius*(u*MathF.Cos(angle)+v*MathF.Sin(angle));
    }
    /// @brief Batches only hovered/selected joints and their immediate connections into two retained paths.
    private void PrepareGeometry() {
        var selected=Selected;
        if(!_geometryDirty&&_geometrySize==Bounds.Size&&_geometrySelection==selected?.Name&&_geometryHover==_hoveredBone){return;}
        _geometryDirty=false;_geometrySize=Bounds.Size;
        _geometrySelection=selected?.Name;_geometryHover=_hoveredBone;
        _handleBone=null;
        var lines=new StreamGeometry();var dots=new StreamGeometry();
        var hover=Array.FindIndex(_bones,Bone=>Bone.Name==_hoveredBone);
        var selectedParent=selected?.Parent??-1;var hoverParent=hover>=0?_bones[hover].Parent:-1;
        using(var line=lines.Open())using(var dot=dots.Open()){
            dot.SetFillRule(FillRule.NonZero);
            for(var index=0;index<_bones.Length;++index){
                var bone=_bones[index];
                var active=bone.Name==_geometrySelection||bone.Name==_geometryHover;
                var parentActive=bone.Parent>=0&&(_bones[bone.Parent].Name==_geometrySelection||_bones[bone.Parent].Name==_geometryHover);
                if(!active&&!parentActive&&index!=selectedParent&&index!=hoverParent){continue;}
                if(!Project(bone.World.Translation,out var point)){continue;}
                if((active||parentActive)&&bone.Parent>=0&&Project(_bones[bone.Parent].World.Translation,out var parent)){line.BeginFigure(Point(parent),false);line.LineTo(Point(point));line.EndFigure(false);}
                dot.BeginFigure(new Point(point.X+2.5,point.Y),true);
                for(var corner=1;corner<12;++corner){var angle=corner*(Math.PI/6);dot.LineTo(new Point(point.X+Math.Cos(angle)*2.5,point.Y+Math.Sin(angle)*2.5));}
                dot.EndFigure(true);
            }
        }
        _boneLines=lines;_jointDots=dots;
    }
    /// @brief Retains one path per handle axis until its selected bone, projection or tool changes.
    private void PrepareHandles(PoseBone bone) {
        if(_handleBone==bone&&_handleTranslate==_translate){return;}
        _handleBone=bone;_handleTranslate=_translate;
        _handles=new StreamGeometry[3];
        for(var axis=0;axis<3;++axis){
            var geometry=new StreamGeometry();_handles[axis]=geometry;
            using(var path=geometry.Open()){
                if(!Handle(bone,axis,out var direction,out var length)){continue;}
                if(_translate){if(Project(bone.World.Translation,out var start)&&Project(bone.World.Translation+direction*length,out var end)){path.BeginFigure(Point(start),false);path.LineTo(Point(end));path.EndFigure(false);}}
                else {for(var step=0;step<48;++step){if(Project(Ring(bone.World.Translation,direction,length,step),out var a)&&Project(Ring(bone.World.Translation,direction,length,step+1),out var b)){path.BeginFigure(Point(a),false);path.LineTo(Point(b));path.EndFigure(false);}}}
            }
        }
    }
    public override void Render(DrawingContext context) {
        base.Render(context);
        if(DataContext is not EditorViewModel editor||!editor.AnimationVisible||editor.AnimationPlaying||editor.SelectedWorldItem?.ID!=_target){return;}
        PrepareGeometry();context.DrawGeometry(null,BonePen,_boneLines!);context.DrawGeometry(Brushes.LightSlateGray,null,_jointDots!);
        if(_hoveredBone is not null){
            var index=Array.FindIndex(_bones,Bone=>Bone.Name==_hoveredBone);
            if(index>=0&&Project(_bones[index].World.Translation,out var hovered)){
                context.DrawEllipse(Brushes.DeepSkyBlue,null,Point(hovered),4,4);
                if(_hoverLabel is not null){var origin=new Point(Math.Clamp(hovered.X+12,0,Math.Max(0,Bounds.Width-_hoverLabel.Width)),Math.Clamp(hovered.Y-18,0,Math.Max(0,Bounds.Height-_hoverLabel.Height)));context.DrawRectangle(Backdrop,null,new Rect(origin,new Size(_hoverLabel.Width+6,_hoverLabel.Height+2)),3,3);context.DrawText(_hoverLabel,origin);}
            }
        }
        if(Selected is { } selected&&Project(selected.World.Translation,out var center)){
            context.DrawEllipse(Brushes.Gold,null,Point(center),5,5);
            PrepareHandles(selected);
            for(var axis=0;axis<3;++axis){
                context.DrawGeometry(null,Pens[axis],_handles[axis]);
                if(_translate&&Handle(selected,axis,out var direction,out var length)&&Project(selected.World.Translation+direction*length,out var end)){context.DrawEllipse(Pens[axis].Brush,null,Point(end),4,4);}
            }
        }
        var label=_translate?_moveLabel:_rotateLabel;
        context.DrawRectangle(Backdrop,null,new Rect(12,Bounds.Height-33,Math.Min(label.Width+16,Math.Max(0,Bounds.Width-24)),25),4,4);
        context.DrawText(label,new Point(20,Bounds.Height-29));
    }
    protected override void OnPointerPressed(PointerPressedEventArgs e) {
        base.OnPointerPressed(e);
        if(!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed||DataContext is not EditorViewModel editor||!editor.AnimationVisible||editor.AnimationPlaying||_camera is not { } camera){return;}
        Focus();var point=e.GetPosition(this);var screen=new Vector2((float)point.X,(float)point.Y);
        if(Selected is { } bone&&Project(bone.World.Translation,out var center)){
            var best=9f;var axis=-1;
            for(var index=0;index<3;++index){
                if(!Handle(bone,index,out var direction,out var length)){continue;}
                if(_translate){if(Project(bone.World.Translation+direction*length,out var end)){var distance=PoseGeometry.SegmentDistance(screen,center,end);if(distance<best){best=distance;axis=index;}}}
                else {for(var step=0;step<48;++step){if(Project(Ring(bone.World.Translation,direction,length,step),out var a)&&Project(Ring(bone.World.Translation,direction,length,step+1),out var b)){var distance=PoseGeometry.SegmentDistance(screen,a,b);if(distance<best){best=distance;axis=index;}}}}
            }
            if(axis>=0&&Handle(bone,axis,out var vector,out _)){
                _center=bone.World.Translation;_normal=Vector3.Normalize(vector);_dragCamera=camera;
                if(_translate){if(!PoseGeometry.AxisParameter(center,camera,Size,_center,vector,out _)){return;}_translationAxis=vector;_screenCenter=center;}
                else {if(!PoseGeometry.PlanePoint(screen,camera,Size,_center,_normal,out var hit)||(hit-_center).LengthSquared()<1e-8f){return;}_radial=Vector3.Normalize(hit-_center);}
                if(editor.BeginViewportPose() is not { } start){return;}
                _start=start;_axis=axis;_press=screen;_pointer=e.Pointer;_dragEditor=editor;_dragBone=bone.Name;_interactiveUntil=Environment.TickCount64+100;e.Pointer.Capture(this);e.Handled=true;return;
            }
        }
        var selected=PickBone(screen);
        if(selected is not null){editor.SelectedAnimationChannel=editor.AnimationChannels.First(Channel=>Channel.Kind==AnimationChannelKind.Bone&&Channel.Name==selected);InvalidateVisual();e.Handled=true;}
    }
    protected override void OnPointerMoved(PointerEventArgs e) {
        base.OnPointerMoved(e);
        if(_pointer!=e.Pointer||_dragEditor is not { } editor){
            var hoverPoint=e.GetPosition(this);var buttons=e.GetCurrentPoint(this).Properties;
            SetHover(DataContext is EditorViewModel{AnimationVisible:true,AnimationPlaying:false}&&!buttons.IsRightButtonPressed&&!buttons.IsMiddleButtonPressed?PickBone(new((float)hoverPoint.X,(float)hoverPoint.Y)):null);
            return;
        }
        if(editor.SelectedAnimationChannel?.Name!=_dragBone||editor.SelectedWorldItem?.ID!=_target){End(true);return;}
        _interactiveUntil=Environment.TickCount64+100;
        var point=e.GetPosition(this);var screen=new Vector2((float)point.X,(float)point.Y);var fine=e.KeyModifiers.HasFlag(KeyModifiers.Shift)?.1f:1;
        if(_translate){if(PoseGeometry.AxisParameter(_screenCenter+(screen-_press)*fine,_dragCamera,Size,_center,_translationAxis,out var amount)){editor.PreviewViewportPose(_start with{Position=_start.Position+Axes[_axis]*amount});}}
        else if(PoseGeometry.PlanePoint(screen,_dragCamera,Size,_center,_normal,out var hit)&&(hit-_center).LengthSquared()>1e-8f){
            var angle=PoseGeometry.Angle(_radial,Vector3.Normalize(hit-_center),_normal)*fine;
            editor.PreviewViewportPose(_start with{Rotation=Quaternion.Normalize(_start.Rotation*Quaternion.CreateFromAxisAngle(Axes[_axis],angle))});
        }
        e.Handled=true;
    }
    private void End(bool cancel) {
        var pointer=_pointer;var editor=_dragEditor;_pointer=null;_dragEditor=null;_dragBone=null;pointer?.Capture(null);
        if(editor is not null){_interactiveUntil=Environment.TickCount64+100;}
        if(editor is not null){_ = editor.FinishViewportPoseAsync(cancel);}
    }
    /// @brief Highlights only the nearest hovered joint; all other joint positions remain available for picking without drawing them.
    private void SetHover(string? bone) {
        if(_hoveredBone==bone){return;}_hoveredBone=bone;
        _hoverLabel=bone is null?null:new FormattedText(bone,CultureInfo.InvariantCulture,FlowDirection.LeftToRight,Typeface.Default,11,Brushes.White);
        _geometryDirty=true;InvalidateVisual();
    }
    protected override void OnPointerExited(PointerEventArgs e){base.OnPointerExited(e);SetHover(null);}
    protected override void OnPointerReleased(PointerReleasedEventArgs e){base.OnPointerReleased(e);if(_pointer==e.Pointer){End(false);e.Handled=true;}}
    protected override void OnPointerCaptureLost(PointerCaptureLostEventArgs e){base.OnPointerCaptureLost(e);End(true);}
    protected override void OnLostFocus(FocusChangedEventArgs e){base.OnLostFocus(e);End(true);}
    protected override void OnKeyDown(KeyEventArgs e) {
        base.OnKeyDown(e);if(DataContext is not EditorViewModel editor){return;}
        if(e.Key==Key.Escape&&_pointer is not null){End(true);e.Handled=true;}
        else if(_pointer is null&&e.Key is Key.G or Key.R){Translate=e.Key==Key.G;e.Handled=true;}
        else if(_pointer is null&&e.Key==Key.I){if(editor.InsertAnimationKeyCommand.CanExecute(null)){editor.InsertAnimationKeyCommand.Execute(null);}e.Handled=true;}
    }
}
