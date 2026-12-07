using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;
using FyuuStudio.ViewModels;
using FyuuStudio.Services;

namespace FyuuStudio.Views;

/// @brief Confirms world parameters before any native world is replaced.
internal sealed partial class CreateWorldWindow : Window
{
    internal IProjectDialogService? Dialogs { get; init; }
    public CreateWorldWindow() => AvaloniaXamlLoader.Load(this);
    private void CancelCreation(object? sender, RoutedEventArgs arguments) => Close(null);
    private void ConfirmCreation(object? sender, RoutedEventArgs arguments)
    {
        if (DataContext is not WorldCreationSettings settings) return;
        try { Close(settings.Confirm()); }
        catch (ArgumentException failure) {
            this.FindControl<TextBlock>("ValidationMessage")!.Text = failure.Message;
            if (Dialogs is not null) { _ = Dialogs.ShowErrorAsync(failure.Message); }
        }
    }
}
