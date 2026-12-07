using System.Globalization;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using FyuuStudio.Runtime;
using FyuuStudio.ViewModels;

namespace FyuuStudio.Views;

/// @brief Edits normalized incoming-segment Bezier timing; pointer movement changes only a local preview until release.
internal sealed class AnimationCurveControl:Control {
    public static readonly StyledProperty<AnimationCurve> CurveProperty=AvaloniaProperty.Register<AnimationCurveControl,AnimationCurve>(nameof(Curve),AnimationCurve.Linear);
    public static readonly StyledProperty<uint> StartFrameProperty=AvaloniaProperty.Register<AnimationCurveControl,uint>(nameof(StartFrame));
    public static readonly StyledProperty<uint> EndFrameProperty=AvaloniaProperty.Register<AnimationCurveControl,uint>(nameof(EndFrame));
    public static readonly StyledProperty<double> ProgressProperty=AvaloniaProperty.Register<AnimationCurveControl,double>(nameof(Progress));
    private static readonly Pen GridPen=new(new SolidColorBrush(Color.Parse("#343B42")),1);
    private static readonly Pen CurvePen=new(Brushes.MediumAquamarine,2);
    private static readonly Pen HandlePen=new(Brushes.SlateGray,1);
    private IPointer? _pointer;
    private AnimationCurve? _preview;
    private AnimationCurve _start=AnimationCurve.Linear;
    private Point _press;
    private int _handle;
    private bool _committing;
    private (EditorViewModel? Editor,long? Target,string? Channel,int Component,uint EndFrame) _context;
    internal Func<AnimationCurve,Task>? Commit {get;set;}
    public AnimationCurve Curve {get=>GetValue(CurveProperty);set=>SetValue(CurveProperty,value);}
    public uint StartFrame {get=>GetValue(StartFrameProperty);set=>SetValue(StartFrameProperty,value);}
    public uint EndFrame {get=>GetValue(EndFrameProperty);set=>SetValue(EndFrameProperty,value);}
    public double Progress {get=>GetValue(ProgressProperty);set=>SetValue(ProgressProperty,value);}
    internal Rect PlotBounds=>new(30,15,Math.Max(1,Bounds.Width-50),Math.Max(1,Bounds.Height-48));
    private (EditorViewModel? Editor,long? Target,string? Channel,int Component,uint EndFrame) Context=>DataContext is EditorViewModel editor?
        (editor,editor.SelectedWorldItem?.ID,editor.SelectedAnimationChannel?.Name,editor.AnimationCurveComponent,editor.AnimationCurveEndFrame):default;
    static AnimationCurveControl(){AffectsRender<AnimationCurveControl>(CurveProperty,StartFrameProperty,EndFrameProperty,ProgressProperty);}
    public AnimationCurveControl(){Focusable=true;ClipToBounds=true;MinHeight=72;}
    private Point Screen(float x,float y)=>new(PlotBounds.Left+x*PlotBounds.Width,PlotBounds.Bottom-y*PlotBounds.Height);
    private static void Label(DrawingContext context,string value,Point point,IBrush? brush=null) {
        context.DrawText(new FormattedText(value,CultureInfo.InvariantCulture,FlowDirection.LeftToRight,Typeface.Default,10,brush??Brushes.LightSlateGray),point);
    }
    public override void Render(DrawingContext context) {
        base.Render(context);var curve=_preview??Curve;var plot=PlotBounds;
        for(var step=0;step<=4;++step){var fraction=step/4f;context.DrawLine(GridPen,Screen(fraction,0),Screen(fraction,1));context.DrawLine(GridPen,Screen(0,fraction),Screen(1,fraction));}
        var first=Screen(curve.X1,curve.Y1);var second=Screen(curve.X2,curve.Y2);
        context.DrawLine(HandlePen,Screen(0,0),first);context.DrawLine(HandlePen,Screen(1,1),second);
        var geometry=new StreamGeometry();
        using(var path=geometry.Open()){path.BeginFigure(Screen(0,0),false);path.CubicBezierTo(first,second,Screen(1,1));path.EndFigure(false);}
        context.DrawGeometry(null,CurvePen,geometry);
        context.DrawLine(HandlePen,Screen((float)Math.Clamp(Progress,0,1),0),Screen((float)Math.Clamp(Progress,0,1),1));
        context.DrawEllipse(Brushes.Goldenrod,null,first,5,5);context.DrawEllipse(Brushes.DeepSkyBlue,null,second,5,5);
        context.DrawEllipse(Brushes.White,null,Screen(0,0),2,2);context.DrawEllipse(Brushes.White,null,Screen(1,1),2,2);
        Label(context,"1",new(12,plot.Top-5));Label(context,"0",new(12,plot.Bottom-8));
        Label(context,StartFrame.ToString(CultureInfo.InvariantCulture),new(plot.Left,plot.Bottom+4));
        Label(context,EndFrame.ToString(CultureInfo.InvariantCulture),new(Math.Max(plot.Left,plot.Right-25),plot.Bottom+4));
        Label(context,$"P1 {curve.X1:F2}, {curve.Y1:F2}    P2 {curve.X2:F2}, {curve.Y2:F2}",new(plot.Left,plot.Bottom+18));
    }
    protected override void OnPointerPressed(PointerPressedEventArgs e) {
        base.OnPointerPressed(e);if(_committing||!IsEffectivelyEnabled||!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed){return;}
        var point=e.GetPosition(this);var first=point-Screen(Curve.X1,Curve.Y1);var second=point-Screen(Curve.X2,Curve.Y2);
        var firstDistance=first.X*first.X+first.Y*first.Y;var secondDistance=second.X*second.X+second.Y*second.Y;
        if(Math.Min(firstDistance,secondDistance)>121){return;}
        Focus();_handle=firstDistance<=secondDistance?1:2;_start=Curve;_preview=Curve;_press=point;_context=Context;_pointer=e.Pointer;e.Pointer.Capture(this);e.Handled=true;InvalidateVisual();
    }
    protected override void OnPointerMoved(PointerEventArgs e) {
        base.OnPointerMoved(e);if(_pointer!=e.Pointer){return;}
        if(_context!=Context||!IsEffectivelyEnabled){Cancel();e.Handled=true;return;}
        var point=e.GetPosition(this);var fine=e.KeyModifiers.HasFlag(KeyModifiers.Shift)?.1:1;
        var x=(_handle==1?_start.X1:_start.X2)+(point.X-_press.X)/PlotBounds.Width*fine;
        var y=(_handle==1?_start.Y1:_start.Y2)-(point.Y-_press.Y)/PlotBounds.Height*fine;
        _preview=_handle==1?_start with{X1=(float)Math.Clamp(x,0,1),Y1=(float)Math.Clamp(y,0,1)}:
            _start with{X2=(float)Math.Clamp(x,0,1),Y2=(float)Math.Clamp(y,0,1)};
        e.Handled=true;InvalidateVisual();
    }
    protected override void OnPointerReleased(PointerReleasedEventArgs e){base.OnPointerReleased(e);if(_pointer==e.Pointer){if(_context!=Context||!IsEffectivelyEnabled){Cancel();}else{_ = CommitAsync();}e.Handled=true;}}
    /// @brief Keeps the local curve visible while the single owner-thread commit completes, and reports failure through the editor.
    private async Task CommitAsync() {
        var curve=_preview;var pointer=_pointer;_pointer=null;_context=default;_committing=true;pointer?.Capture(null);
        try {if(curve is not null&&curve!=Curve&&Commit is { } CommitCurve){await CommitCurve(curve);}}
        catch(Exception failure){if(DataContext is EditorViewModel editor){editor.ReportError(failure.Message);}}
        finally {_preview=null;_committing=false;InvalidateVisual();}
    }
    private void Cancel() {var pointer=_pointer;_pointer=null;_context=default;_preview=null;pointer?.Capture(null);InvalidateVisual();}
    protected override void OnPointerCaptureLost(PointerCaptureLostEventArgs e){base.OnPointerCaptureLost(e);if(_pointer is not null){Cancel();}}
    protected override void OnLostFocus(FocusChangedEventArgs e){base.OnLostFocus(e);if(_pointer is not null){Cancel();}}
    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e){Cancel();base.OnDetachedFromVisualTree(e);}
    protected override void OnKeyDown(KeyEventArgs e){base.OnKeyDown(e);if(e.Key==Key.Escape&&_pointer is not null){Cancel();e.Handled=true;}else if(_pointer is not null&&e.Key==Key.Z&&e.KeyModifiers.HasFlag(KeyModifiers.Control)){Cancel();}}
    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change) {
        base.OnPropertyChanged(change);
        if(change.Property==CurveProperty||change.Property==StartFrameProperty||change.Property==EndFrameProperty){if(_pointer is not null){Cancel();}else{_preview=null;}}
    }
}
