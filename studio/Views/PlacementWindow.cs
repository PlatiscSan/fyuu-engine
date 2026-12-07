using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using FyuuStudio.ViewModels;
using FyuuStudio.Services;

namespace FyuuStudio.Views;

internal sealed partial class PlacementWindow : Window
{
    internal IProjectDialogService? Dialogs { get; init; }
    public PlacementWindow() => AvaloniaXamlLoader.Load(this);
    private void CancelPlacement(object? sender, RoutedEventArgs arguments) => Close(null);
    private void ConfirmPlacement(object? sender, RoutedEventArgs arguments)
    {
        if (DataContext is not PlacementSettings settings) return;
        try { settings.Validate(); Close(settings); }
        catch (ArgumentException failure) {
            this.FindControl<TextBlock>("ValidationMessage")!.Text = failure.Message;
            if (Dialogs is not null) { _ = Dialogs.ShowErrorAsync(failure.Message); }
        }
    }
}
