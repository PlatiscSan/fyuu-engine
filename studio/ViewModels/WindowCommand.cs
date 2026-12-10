#nullable enable

using System.Windows.Input;

namespace FyuuStudio.ViewModels;

/// @brief Exposes an asynchronous window action to menu items through ICommand.
internal sealed class WindowCommand(Func<object?, Task> ExecuteAsync, Func<bool>? IsAvailable = null) : ICommand
{
    private bool _enabled = true;

    public event EventHandler? CanExecuteChanged;

    public bool CanExecute(object? parameter) => _enabled && (IsAvailable?.Invoke() ?? true);

    public async void Execute(object? parameter)
    {
        if (CanExecute(parameter))
        {
            await ExecuteAsync(parameter);
        }
    }

    /// @brief Refreshes menu availability when a window action starts or finishes.
    internal void SetEnabled(bool value)
    {
        _enabled = value;
        CanExecuteChanged?.Invoke(this, EventArgs.Empty);
    }
}
