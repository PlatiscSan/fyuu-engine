using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Markup.Xaml;
using Avalonia.Threading;
using Avalonia.VisualTree;
using FyuuStudio.ViewModels;
using FyuuStudio.Runtime;

namespace FyuuStudio.Views;

/// @brief Fixed animation editor; its UI timer reads Runtime playback rather than advancing it.
internal sealed partial class AnimationEditorView:UserControl {
    private readonly DispatcherTimer _timer;
    private EditorViewModel? _selectionOwner;
    public AnimationEditorView(){
        AvaloniaXamlLoader.Load(this);
        _timer=new DispatcherTimer(TimeSpan.FromMilliseconds(100),DispatcherPriority.Background,async (_,_)=>{
            if(IsEffectivelyVisible&&DataContext is EditorViewModel editor){await editor.PollAnimationAsync();}
        });
        var timeline=this.FindControl<MotionTimelineControl>("Timeline")!;
        timeline.KeysMoved+=(Frames,Offset)=>{if(DataContext is EditorViewModel editor){editor.MoveAnimationKeys(Frames,Offset);}};
        timeline.SelectionChanged+=Frames=>{if(DataContext is EditorViewModel editor){editor.SelectedAnimationKeys=Frames;}};
        var channels=this.FindControl<ListBox>("ChannelList")!;
        channels.SelectionChanged+=(_,_)=>{if(DataContext is EditorViewModel editor){editor.SetTimelineChannels(channels.SelectedItems!.OfType<AnimationChannel>());}};
        DataContextChanged+=(_,_)=>{
            if(_selectionOwner is not null){_selectionOwner.PropertyChanged-=AnimationPropertyChanged;}
            _selectionOwner=DataContext as EditorViewModel;
            if(_selectionOwner is not null){_selectionOwner.PropertyChanged+=AnimationPropertyChanged;}
            timeline.SetSelection(_selectionOwner?.SelectedAnimationKeys??Array.Empty<AnimationKeySelection>());
        };
        this.FindControl<AnimationCurveControl>("CurveEditor")!.Commit=Curve=>DataContext is EditorViewModel editor?editor.EditAnimationCurveAsync(Curve):Task.CompletedTask;
    }
    private void AnimationPropertyChanged(object? sender,System.ComponentModel.PropertyChangedEventArgs e){
        if(e.PropertyName==nameof(EditorViewModel.SelectedAnimationKeys)){
            this.FindControl<MotionTimelineControl>("Timeline")!.SetSelection(_selectionOwner?.SelectedAnimationKeys??Array.Empty<AnimationKeySelection>());
        }
    }
    protected override void OnAttachedToVisualTree(Avalonia.VisualTreeAttachmentEventArgs e){base.OnAttachedToVisualTree(e);_timer.Start();}
    protected override void OnDetachedFromVisualTree(Avalonia.VisualTreeAttachmentEventArgs e){_timer.Stop();base.OnDetachedFromVisualTree(e);}
    protected override void OnKeyDown(KeyEventArgs e){
        base.OnKeyDown(e);
        if(e.Handled||e.Source is TextBox||DataContext is not EditorViewModel editor){return;}
        var command=e.Key switch{
            Key.Space=>editor.ToggleAnimationPlaybackCommand,
            Key.I=>editor.InsertAnimationKeyCommand,
            Key.X or Key.Delete=>editor.DeleteAnimationKeyCommand,
            Key.C when e.KeyModifiers==KeyModifiers.Control=>editor.CopyAnimationKeysCommand,
            Key.V when e.KeyModifiers==KeyModifiers.Control=>editor.PasteAnimationKeysCommand,
            Key.D when e.KeyModifiers==KeyModifiers.Shift=>editor.DuplicateAnimationKeysCommand,
            Key.Z when e.KeyModifiers.HasFlag(KeyModifiers.Control|KeyModifiers.Shift)=>editor.RedoAnimationCommand,
            Key.Z when e.KeyModifiers.HasFlag(KeyModifiers.Control)=>editor.UndoAnimationCommand,
            _=>null};
        if(command is not null&&command.CanExecute(null)){command.Execute(null);e.Handled=true;}
    }
}
