using System.Collections.Concurrent;

namespace FyuuStudio.Runtime;

/// <summary>One thread owns all native Runtime calls, including creation and disposal.</summary>
internal sealed class RuntimeWorker : IDisposable
{
	private readonly BlockingCollection<Action> _commands = new();
	private readonly AutoResetEvent _wake = new(false);
	private readonly Thread _thread;
	private readonly Func<bool> _pump;
	private readonly Action<Exception> _onError;

	public RuntimeWorker(Func<bool> pump, Action<Exception> onError)
	{
		_pump = pump;
		_onError = onError;
		_thread = new Thread(Run) { IsBackground = true, Name = "Fyuu Studio Runtime" };
		_thread.Start();
	}

	public T Invoke<T>(Func<T> operation)
	{
		if (Thread.CurrentThread == _thread) return operation();
		var completion = new TaskCompletionSource<T>(TaskCreationOptions.RunContinuationsAsynchronously);
		_commands.Add(() =>
		{
			try { completion.SetResult(operation()); }
			catch (Exception error) { completion.SetException(error); }
		});
		_wake.Set();
		return completion.Task.GetAwaiter().GetResult();
	}

	public void Invoke(Action operation) => Invoke(() => { operation(); return true; });

	public Task InvokeAsync(Action operation)
	{
		var completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
		_commands.Add(() => {
			try { operation(); completion.SetResult(); }
			catch (Exception error) { completion.SetException(error); }
		});
		_wake.Set(); return completion.Task;
	}

	/// @brief Awaits a worker-owned result without synchronously blocking the UI thread.
	public Task<T> InvokeAsync<T>(Func<T> Operation)
	{
		var completion = new TaskCompletionSource<T>(TaskCreationOptions.RunContinuationsAsynchronously);
		_commands.Add(() => {
			try { completion.SetResult(Operation()); }
			catch (Exception error) { completion.SetException(error); }
		});
		_wake.Set(); return completion.Task;
	}

	/// @brief Wakes rendering after a surface, size or input request.
	public void Wake() => _wake.Set();

	private void Run()
	{
		while (!_commands.IsCompleted)
		{
			while (_commands.TryTake(out var command)) command();
			if (_commands.IsCompleted) break;
			var active = false;
			try { active = _pump(); }
			catch (Exception error) { active = false; _onError(error); }
			if (!active) _wake.WaitOne();
			/// @brief The pump consumes coalesced UI frame requests; idle workers sleep until signalled.
		}
	}

	public void Dispose()
	{
		_commands.CompleteAdding();
		_wake.Set();
		if (Thread.CurrentThread != _thread) _thread.Join();
		_commands.Dispose();
		_wake.Dispose();
	}
}
