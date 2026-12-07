using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Markup.Xaml;

namespace FyuuStudio.Views;

/// @brief Presents selectable error text in an owned modal message box; Enter and Escape acknowledge it.
internal sealed partial class ErrorMessageBox : Window
{
    internal ErrorMessageBox(string message) {
        AvaloniaXamlLoader.Load(this); DataContext = message;
    }
    private void Acknowledge(object? sender, RoutedEventArgs arguments) => Close();
}
