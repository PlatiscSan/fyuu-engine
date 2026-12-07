using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Markup.Xaml;
using Avalonia.Interactivity;
using FyuuStudio.ViewModels;

namespace FyuuStudio.Views;

internal sealed partial class EditorView : UserControl
{
    private double _animationHeight=280;
    /// @brief Keeps the virtualized channel list in a bounded row and preserves the user's resized panel height.
    private void AnimationPanelChanged(object? sender,RoutedEventArgs arguments){
        if(sender is ToggleButton toggle){SetAnimationPanelHeight(toggle.IsChecked==true);}
    }
    private void SetAnimationPanelHeight(bool visible){
        if(this.FindControl<Grid>("WorkspaceGrid") is not { } grid){return;}
        var row=grid.RowDefinitions[2];
        if(visible){row.MinHeight=230;row.Height=new GridLength(_animationHeight);}
        else{if(row.ActualHeight>0){_animationHeight=Math.Max(230,row.ActualHeight);}row.MinHeight=0;row.Height=new GridLength(0);}
    }
    protected override void OnAttachedToVisualTree(Avalonia.VisualTreeAttachmentEventArgs arguments){
        base.OnAttachedToVisualTree(arguments);SetAnimationPanelHeight(DataContext is EditorViewModel{AnimationVisible:true});
    }
    /// @brief Shows the World hierarchy when its sidebar toggle is selected.
    private void WorkspacePanelChanged(object? sender, RoutedEventArgs arguments)
    {
        if (sender is not ToggleButton selected ||
            this.FindControl<Border>("WorkspaceSidebar") is not { } sidebar)
        {
            return;
        }
        sidebar.IsVisible = selected.IsChecked == true;
    }

    /// @brief Activates the camera belonging to the menu regardless of prior selection.
    private void UseCamera(object? sender, RoutedEventArgs arguments)
    {
        if (DataContext is not EditorViewModel editor || !editor.CanOperate ||
            sender is not MenuItem { Tag: FyuuStudio.Runtime.WorldItemInfo { Kind: FyuuStudio.Runtime.WorldItemKind.Camera } camera })
        {
            return;
        }
        editor.SelectedWorldItem = camera;
        editor.SetActiveCameraCommand.Execute(null);
        arguments.Handled = true;
    }

    /// @brief Removes the menu's actual placement, including cameras and lights, regardless of prior selection.
    private void RemoveWorldItem(object? sender, RoutedEventArgs arguments)
    {
        if (DataContext is not EditorViewModel editor || !editor.CanOperate ||
            sender is not MenuItem { Tag: FyuuStudio.Runtime.WorldItemInfo item }) return;
        editor.SelectedWorldItem = item;
        editor.RemoveSelectedCommand.Execute(null);
        arguments.Handled = true;
    }
	public EditorView()
	{
		AvaloniaXamlLoader.Load(this);
	}

}
