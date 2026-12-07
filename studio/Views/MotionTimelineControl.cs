using System.Globalization;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using FyuuStudio.Runtime;

namespace FyuuStudio.Views;

/// @brief Edits selected channels together and draws only visible rows; document edits commit on release.
internal sealed class MotionTimelineControl : Control
{
    public static readonly StyledProperty<uint> FrameProperty=AvaloniaProperty.Register<MotionTimelineControl,uint>(nameof(Frame));
    public static readonly StyledProperty<uint> EndFrameProperty=AvaloniaProperty.Register<MotionTimelineControl,uint>(nameof(EndFrame),180);
    public static readonly StyledProperty<IReadOnlyList<AnimationTimelineTrack>> TracksProperty=AvaloniaProperty.Register<MotionTimelineControl,IReadOnlyList<AnimationTimelineTrack>>(nameof(Tracks),Array.Empty<AnimationTimelineTrack>());
    public static readonly StyledProperty<bool> CanEditKeysProperty=AvaloniaProperty.Register<MotionTimelineControl,bool>(nameof(CanEditKeys),true);
    private bool _scrubbing;
    private bool _panning;
    private AnimationKeySelection? _movingKey;
    private readonly HashSet<AnimationKeySelection> _selected=[];
    private const double LabelWidth=112,RowHeight=26,RulerHeight=28;
    private int _firstRow;
    private Point? _boxStart;
    private Point _boxEnd;
    private long _offset;
    private double _viewStart,_viewSpan,_panX,_panStart;
    /// @brief Requests an immutable document edit after a key drag has finished.
    internal event Action<IReadOnlyCollection<AnimationKeySelection>,long>? KeysMoved;
    internal event Action<IReadOnlyCollection<AnimationKeySelection>>? SelectionChanged;
    public uint Frame {get=>GetValue(FrameProperty);set=>SetValue(FrameProperty,value);}
    public uint EndFrame {get=>GetValue(EndFrameProperty);set=>SetValue(EndFrameProperty,value);}
    public IReadOnlyList<AnimationTimelineTrack> Tracks {get=>GetValue(TracksProperty);set=>SetValue(TracksProperty,value);}
    public bool CanEditKeys {get=>GetValue(CanEditKeysProperty);set=>SetValue(CanEditKeysProperty,value);}
    static MotionTimelineControl(){AffectsRender<MotionTimelineControl>(FrameProperty,EndFrameProperty,TracksProperty);}
    public MotionTimelineControl(){Focusable=true;MinHeight=62;ClipToBounds=true;ToolTip.SetTip(this,"Shift drag: box select · Wheel: rows · Ctrl wheel: time zoom · MMB: time pan");}
    private double Span=>_viewSpan<=0?Math.Max(1u,EndFrame):Math.Clamp(_viewSpan,1,Math.Max(1u,EndFrame));
    private double PlotWidth=>Math.Max(1,Bounds.Width-LabelWidth-16);
    private int VisibleRows=>Math.Max(1,(int)Math.Ceiling((Bounds.Height-RulerHeight)/RowHeight));
    private double X(uint frame)=>LabelWidth+PlotWidth*(frame-_viewStart)/Span;
    private double Y(int row)=>RulerHeight+(row-_firstRow+.5)*RowHeight;
    private IEnumerable<AnimationKeySelection> AllKeys()=>Tracks.SelectMany(Track=>Track.Frames.Select(Frame=>new AnimationKeySelection(Track.Name,Track.Kind,Frame)));
    public override void Render(DrawingContext context)
    {
        context.FillRectangle(new SolidColorBrush(Color.Parse("#181A1E")),Bounds.WithX(0).WithY(0));
        _firstRow=Math.Clamp(_firstRow,0,Math.Max(0,Tracks.Count-VisibleRows));
        var step=Math.Max(1u,(uint)Math.Ceiling(Span/Math.Max(1,PlotWidth/64)));
        using(context.PushClip(new Rect(LabelWidth,0,PlotWidth+1,Bounds.Height))){
            for(var frame=(uint)Math.Max(0,Math.Floor(_viewStart/step)*step);frame<=EndFrame&&frame<=_viewStart+Span;frame+=step) {
                var x=X(frame);context.DrawLine(new Pen(Brushes.DimGray,.5),new(x,23),new(x,Bounds.Height));
                var text=new FormattedText(frame.ToString(CultureInfo.InvariantCulture),CultureInfo.InvariantCulture,FlowDirection.LeftToRight,Typeface.Default,10,Brushes.Gray);
                context.DrawText(text,new(x-text.Width/2,3));
                if(EndFrame-frame<step){break;}
            }
        }
        for(var row=_firstRow;row<Math.Min(Tracks.Count,_firstRow+VisibleRows);++row){
            var track=Tracks[row];var y=Y(row);
            if((row&1)!=0){context.FillRectangle(new SolidColorBrush(Color.FromArgb(15,255,255,255)),new Rect(0,y-RowHeight/2,Bounds.Width,RowHeight));}
            using(context.PushClip(new Rect(4,y-RowHeight/2,LabelWidth-12,RowHeight))){context.DrawText(new FormattedText(track.Label,CultureInfo.InvariantCulture,FlowDirection.LeftToRight,Typeface.Default,10,Brushes.LightGray),new(7,y-7));}
            using(context.PushClip(new Rect(LabelWidth,RulerHeight,PlotWidth+1,Math.Max(0,Bounds.Height-RulerHeight)))){
                foreach(var source in track.Frames) {
                    var key=new AnimationKeySelection(track.Name,track.Kind,source);
                    var frame=_selected.Contains(key)?(uint)(source+_offset):source;
                    if(frame>EndFrame||frame<_viewStart||frame>_viewStart+Span){continue;}var x=X(frame);var diamond=new StreamGeometry();
                    using(var shape=diamond.Open()){shape.BeginFigure(new(x,y-6),true);shape.LineTo(new(x+5,y));shape.LineTo(new(x,y+6));shape.LineTo(new(x-5,y));shape.EndFigure(true);}
                    context.DrawGeometry(_selected.Contains(key)?Brushes.Gold:Brushes.MediumAquamarine,null,diamond);
                }
            }
        }
        context.DrawLine(new Pen(Brushes.DimGray,.5),new(LabelWidth,0),new(LabelWidth,Bounds.Height));
        using(context.PushClip(new Rect(LabelWidth,0,PlotWidth+1,Bounds.Height))){
            if(_boxStart is { } start){context.DrawRectangle(new SolidColorBrush(Color.FromArgb(35,120,200,190)),new Pen(Brushes.MediumAquamarine,1),new Rect(start,_boxEnd).Normalize());}
            context.DrawLine(new Pen(Brushes.Orange,1.5),new(X(Frame),20),new(X(Frame),Bounds.Height));
        }
        if(Tracks.Count>VisibleRows){var height=Math.Max(8,(Bounds.Height-RulerHeight)*VisibleRows/Tracks.Count);context.FillRectangle(Brushes.DimGray,new Rect(Bounds.Width-5,RulerHeight+(Bounds.Height-RulerHeight-height)*_firstRow/Math.Max(1,Tracks.Count-VisibleRows),3,height));}
    }
    private void Scrub(Point point)
    {
        var frame=(uint)Math.Round(Math.Clamp(_viewStart+Math.Clamp((point.X-LabelWidth)/PlotWidth,0,1)*Span,0,EndFrame));
        SetCurrentValue(FrameProperty,frame);
    }
    protected override void OnPointerPressed(PointerPressedEventArgs e) {
        base.OnPointerPressed(e);
        if(e.GetCurrentPoint(this).Properties.IsMiddleButtonPressed){_panning=true;_panX=e.GetPosition(this).X;_panStart=_viewStart;e.Pointer.Capture(this);e.Handled=true;return;}
        if(!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed){return;}
        var point=e.GetPosition(this);
        if(point.X<LabelWidth){return;}
        Focus();
        _selected.IntersectWith(AllKeys());
        var row=_firstRow+(int)Math.Floor((point.Y-RulerHeight)/RowHeight);
        if(CanEditKeys&&point.Y>=RulerHeight&&row>=0&&row<Tracks.Count&&Tracks[row].Frames.Count>0){var track=Tracks[row];var frame=track.Frames.MinBy(Frame=>Math.Abs(X(Frame)-point.X));var key=new AnimationKeySelection(track.Name,track.Kind,frame);if(Math.Abs(point.Y-Y(row))<=10&&frame<=EndFrame&&Math.Abs(X(frame)-point.X)<8){
            if(e.KeyModifiers.HasFlag(KeyModifiers.Shift)){
                if(!_selected.Add(key)){_selected.Remove(key);}PublishSelection();e.Handled=true;return;
            }
            if(!_selected.Contains(key)){_selected.Clear();_selected.Add(key);}PublishSelection();_movingKey=key;
        }}
        if(CanEditKeys&&_movingKey is null&&e.KeyModifiers.HasFlag(KeyModifiers.Shift)&&point.Y>=RulerHeight){
            _boxStart=point;_boxEnd=point;Focus();e.Pointer.Capture(this);e.Handled=true;return;
        }
        if(_movingKey is null){_selected.Clear();PublishSelection();}
        Focus();_scrubbing=true;e.Pointer.Capture(this);Scrub(e.GetPosition(this));e.Handled=true;
    }
    protected override void OnPointerMoved(PointerEventArgs e){base.OnPointerMoved(e);
        if(_boxStart is not null){_boxEnd=e.GetPosition(this);InvalidateVisual();return;}
        if(_movingKey is { } key){
            var frame=(long)Math.Round(_viewStart+(e.GetPosition(this).X-LabelWidth)/PlotWidth*Span);
            _offset=Math.Clamp(frame-key.Frame,-(long)_selected.Min(Key=>Key.Frame),(long)EndFrame-_selected.Max(Key=>Key.Frame));InvalidateVisual();
        }else if(_scrubbing){Scrub(e.GetPosition(this));}
        if(_panning){_viewStart=Math.Clamp(_panStart-(e.GetPosition(this).X-_panX)/PlotWidth*Span,0,Math.Max(0,EndFrame-Span));InvalidateVisual();}}
    protected override void OnPointerReleased(PointerReleasedEventArgs e){base.OnPointerReleased(e);
        var frames=_selected.ToArray();var offset=_offset;var moving=_movingKey is not null;
        if(_boxStart is { } start){var box=new Rect(start,_boxEnd).Normalize();for(var row=_firstRow;row<Math.Min(Tracks.Count,_firstRow+VisibleRows);++row){var track=Tracks[row];foreach(var frame in track.Frames){if(frame<=EndFrame&&box.Contains(new Point(X(frame),Y(row)))){_selected.Add(new(track.Name,track.Kind,frame));}}}PublishSelection();}
        CancelGesture();e.Pointer.Capture(null);
        if(moving&&offset!=0){KeysMoved?.Invoke(frames,offset);}
    }
    private void PublishSelection(){SelectionChanged?.Invoke(_selected.ToArray());InvalidateVisual();}
    private void CancelGesture(){_scrubbing=false;_panning=false;_movingKey=null;_boxStart=null;_offset=0;InvalidateVisual();}
    /// @brief Reconciles selection with the active channel after document edits and channel changes.
    internal void SetSelection(IReadOnlyCollection<AnimationKeySelection> frames){CancelGesture();_selected.Clear();_selected.UnionWith(frames);InvalidateVisual();}
    protected override void OnPointerCaptureLost(PointerCaptureLostEventArgs e){base.OnPointerCaptureLost(e);CancelGesture();}
    protected override void OnLostFocus(FocusChangedEventArgs e){base.OnLostFocus(e);CancelGesture();}
    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change){base.OnPropertyChanged(change);if(change.Property==TracksProperty){CancelGesture();_firstRow=0;}}
    protected override void OnPointerWheelChanged(PointerWheelEventArgs e){
        base.OnPointerWheelChanged(e);CancelGesture();
        if(!e.KeyModifiers.HasFlag(KeyModifiers.Control)){_firstRow=Math.Clamp(_firstRow-(int)Math.Round(e.Delta.Y*3),0,Math.Max(0,Tracks.Count-VisibleRows));InvalidateVisual();e.Handled=true;return;}
        var anchor=Math.Clamp((e.GetPosition(this).X-LabelWidth)/PlotWidth,0,1);
        var frame=_viewStart+anchor*Span;_viewSpan=Math.Clamp(Span*Math.Pow(.8,e.Delta.Y),Math.Min(5u,Math.Max(1u,EndFrame)),Math.Max(1u,EndFrame));
        _viewStart=Math.Clamp(frame-anchor*Span,0,Math.Max(0,EndFrame-Span));InvalidateVisual();e.Handled=true;
    }
    protected override void OnKeyDown(KeyEventArgs e){base.OnKeyDown(e);
        if(e.Key==Key.Escape){CancelGesture();e.Handled=true;}
        else if(e.Key==Key.A&&e.KeyModifiers.HasFlag(KeyModifiers.Control)){_selected.Clear();_selected.UnionWith(AllKeys().Where(Key=>Key.Frame<=EndFrame));PublishSelection();e.Handled=true;}
        else if(e.Key==Key.Left){SetCurrentValue(FrameProperty,Frame==0?0:Frame-1);e.Handled=true;}else if(e.Key==Key.Right){SetCurrentValue(FrameProperty,Math.Min(EndFrame,Frame+1));e.Handled=true;}}
}
