using System.Diagnostics;
using Avalonia.Controls;
using Avalonia.Threading;
using FyuuStudio.Runtime;

namespace FyuuStudio.Views;

/// <summary>Viewport diagnostic: counts newly published Runtime frames, not ticks.</summary>
internal sealed class FrameRateOverlay : TextBlock
{
	private readonly DispatcherTimer _timer;
	private long _started;
	private int _frames;
	private FyuuFrameTimings _totals;
	private long _producedAtStart;
	public Func<long>? ProducedFrames { get; set; }

	public FrameRateOverlay()
	{
		Text = "FPS —";
		_timer = new DispatcherTimer(TimeSpan.FromSeconds(1), DispatcherPriority.Background, Update);
	}

	public void RecordFrame(FyuuFrameTimings timings)
	{
		++_frames;
		_totals.RenderMs += timings.RenderMs;
	}

	protected override void OnAttachedToVisualTree(Avalonia.VisualTreeAttachmentEventArgs e)
	{
		base.OnAttachedToVisualTree(e);
		_frames = 0;
		_totals = default;
		_started = Stopwatch.GetTimestamp();
		_producedAtStart = ProducedFrames?.Invoke() ?? 0;
		_timer.Start();
	}

	protected override void OnDetachedFromVisualTree(Avalonia.VisualTreeAttachmentEventArgs e)
	{
		_timer.Stop();
		base.OnDetachedFromVisualTree(e);
	}

	private void Update(object? sender, EventArgs e)
	{
		var now = Stopwatch.GetTimestamp();
		var seconds = Stopwatch.GetElapsedTime(_started, now).TotalSeconds;
		var fps = _frames / seconds;
		var produced = ProducedFrames?.Invoke() ?? 0;
		var runtimeFps = Math.Max(0, produced - _producedAtStart) / seconds;
		_producedAtStart = produced;
		Text = $"Runtime {runtimeFps:F1} FPS\nUI {fps:F1} FPS";
		if (_frames > 0)
		{
			Text += $"\nFrame {_totals.RenderMs / _frames:F2} ms";
		}
		_frames = 0;
		_totals = default;
		_started = now;
	}
}
