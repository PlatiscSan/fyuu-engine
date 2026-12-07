using System.Numerics;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Media;
using FyuuStudio.Runtime;
using FyuuStudio.ViewModels;

namespace FyuuStudio.Views;

/// @brief Applies captured sculpt strokes to the selected terrain; other mouse buttons remain viewport navigation.
internal sealed class TerrainOverlay:Control {
    private FyuuCamera? _camera;
    private IPointer? _pointer;
    private EditorViewModel? _editor;
    private Vector3? _hover;
    private Vector2? _previous;
    private long _target;
    private bool _finishing;
    private static readonly Pen BrushPen=new(Brushes.Turquoise,2);
    public TerrainOverlay(){Focusable=true;}
    internal void UpdateCamera(FyuuCamera? camera){_camera=camera;InvalidateVisual();}
    private Matrix4x4 Model(EditorViewModel editor){var item=editor.SelectedWorldItem!;return Matrix4x4.CreateScale(item.Scale[0],item.Scale[1],item.Scale[2])*Matrix4x4.CreateFromQuaternion(new(item.Rotation[0],item.Rotation[1],item.Rotation[2],item.Rotation[3]))*Matrix4x4.CreateTranslation(item.Position[0],item.Position[1],item.Position[2]);}
    private unsafe bool Hit(Point point,EditorViewModel editor,out Vector3 local){
        local=default;
        if(!editor.TerrainEnabled||editor.Terrain is not { } source||_camera is not { } camera||!Matrix4x4.Invert(Model(editor),out var inverse)||!PoseGeometry.CameraRay(new((float)point.X,(float)point.Y),camera,new((float)Bounds.Width,(float)Bounds.Height),out var origin,out var direction)){return false;}
        var localCamera=Vector3.Transform(new(camera.Position[0],camera.Position[1],camera.Position[2]),inverse);
        return source.Hit(Vector3.Transform(origin,inverse),Vector3.TransformNormal(direction,inverse),new(localCamera.X,localCamera.Y),out local);
    }
    public override void Render(DrawingContext context){
        base.Render(context);
        if(DataContext is not EditorViewModel editor||!editor.IsTerrainSelected||!editor.TerrainEnabled){return;}
        context.DrawRectangle(Brushes.Transparent,null,Bounds.WithX(0).WithY(0));
        if(_hover is not { } center||_camera is not { } camera){return;}
        var geometry=new StreamGeometry();using(var path=geometry.Open()){
            var started=false;for(var i=0;i<=48;++i){var angle=i*MathF.Tau/48;var local=center+new Vector3(MathF.Cos(angle),MathF.Sin(angle),0)*(float)editor.TerrainRadius;
                if(editor.Terrain is not { } field){continue;}local.Z=field.HeightAt(new(local.X,local.Y));
                if(!PoseGeometry.Project(Vector3.Transform(local,Model(editor)),camera,new((float)Bounds.Width,(float)Bounds.Height),out var screen)){continue;}
                var point=new Point(screen.X,screen.Y);if(!started){path.BeginFigure(point,false);started=true;}else{path.LineTo(point);}}
            if(started){path.EndFigure(false);}
        }context.DrawGeometry(null,BrushPen,geometry);
    }
    protected override void OnPointerPressed(PointerPressedEventArgs e){
        base.OnPointerPressed(e);
        if(_finishing||!e.GetCurrentPoint(this).Properties.IsLeftButtonPressed||DataContext is not EditorViewModel editor||!editor.IsTerrainSelected||!Hit(e.GetPosition(this),editor,out var point)||!editor.BeginTerrainStroke()){return;}
        _editor=editor;_target=editor.SelectedWorldItem!.ID;_pointer=e.Pointer;e.Pointer.Capture(this);Focus();_previous=new(point.X,point.Y);_hover=point;editor.StampTerrain(_previous.Value,e.KeyModifiers.HasFlag(KeyModifiers.Shift));e.Handled=true;InvalidateVisual();
    }
    protected override void OnPointerMoved(PointerEventArgs e){
        base.OnPointerMoved(e);
        if(DataContext is not EditorViewModel editor||!editor.IsTerrainSelected){return;}
        if(_pointer is not null&&editor.SelectedWorldItem?.ID!=_target){End(true);return;}
        if(Hit(e.GetPosition(this),editor,out var point)){
            _hover=point;var current=new Vector2(point.X,point.Y);
            if(_pointer is not null&&_previous is { } previous){var distance=Vector2.Distance(previous,current);var spacing=Math.Max(.05f,(float)editor.TerrainRadius*.2f);var steps=Math.Min(64,(int)(distance/spacing));for(var i=1;i<=steps;++i){editor.StampTerrain(Vector2.Lerp(previous,current,i/(float)steps),e.KeyModifiers.HasFlag(KeyModifiers.Shift));}if(steps>0){_previous=current;}e.Handled=true;}
        }else{_hover=null;}InvalidateVisual();
    }
    protected override void OnPointerReleased(PointerReleasedEventArgs e){base.OnPointerReleased(e);if(_pointer is not null&&e.InitialPressMouseButton==MouseButton.Left){End(false);e.Handled=true;}}
    protected override void OnLostFocus(FocusChangedEventArgs e){base.OnLostFocus(e);End(true);}
    protected override void OnPointerCaptureLost(PointerCaptureLostEventArgs e){base.OnPointerCaptureLost(e);End(true);}
    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs e){End(true);base.OnDetachedFromVisualTree(e);}
    protected override void OnKeyDown(KeyEventArgs e){base.OnKeyDown(e);if(e.Key==Key.Escape&&_pointer is not null){End(true);e.Handled=true;}else if(e.Key==Key.Z&&e.KeyModifiers.HasFlag(KeyModifiers.Control)&&DataContext is EditorViewModel editor){var command=e.KeyModifiers.HasFlag(KeyModifiers.Shift)?editor.RedoTerrainCommand:editor.UndoTerrainCommand;command.Execute(null);e.Handled=true;}}
    private async void End(bool cancel){if(_pointer is not { } pointer||_editor is not { } editor){return;}_pointer=null;_editor=null;_previous=null;_finishing=true;pointer.Capture(null);try{await editor.EndTerrainStrokeAsync(cancel);}finally{_finishing=false;InvalidateVisual();}}
}
