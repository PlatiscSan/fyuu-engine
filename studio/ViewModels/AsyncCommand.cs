using System.Windows.Input;

namespace FyuuStudio.ViewModels;

internal sealed class AsyncCommand(Func<Task> execute, Action<Exception>? onError = null) : ICommand
{
	private bool _isExecuting;

	public event EventHandler? CanExecuteChanged;

	public bool CanExecute(object? parameter) => !_isExecuting;

	public async void Execute(object? parameter)
	{
		if (_isExecuting)
		{
			return;
		}
		_isExecuting = true;
		CanExecuteChanged?.Invoke(this, EventArgs.Empty);
		try
		{
			await execute();
		}
		catch (Exception error)
		{
			onError?.Invoke(error);
		}
		finally
		{
			_isExecuting = false;
			CanExecuteChanged?.Invoke(this, EventArgs.Empty);
		}
	}
}
