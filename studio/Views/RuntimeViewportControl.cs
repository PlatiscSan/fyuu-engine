using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Media;
using Avalonia.VisualTree;
using Avalonia.Input;
using FyuuStudio.Runtime;
using FyuuStudio.ViewModels;

namespace FyuuStudio.Views;

/// <summary>
/// Displays one runtime viewport.
///
/// This control no longer owns a frame loop. It registers a viewport session with
/// the Studio frontend, and the host's application tick produces frames; the session
/// announces each published frame and the control refreshes from that.
/// </summary>
internal sealed class RuntimeViewportControl : TemplatedControl
{
	public static readonly StyledProperty<string?> PreviewWorldProperty =
		AvaloniaProperty.Register<RuntimeViewportControl, string?>(nameof(PreviewWorld));
	public static readonly StyledProperty<bool> ShowWorldAxesProperty =
		AvaloniaProperty.Register<RuntimeViewportControl, bool>(nameof(ShowWorldAxes), true);

	/// @brief Controls only the world-origin axes; camera pose remains visible independently.
	public bool ShowWorldAxes { get => GetValue(ShowWorldAxesProperty); set => SetValue(ShowWorldAxesProperty, value); }

	private RuntimeViewportSession? _session;
	private RuntimeViewportSurface? _surface;
	private Border? _statusBorder;
	private TextBlock? _status;
	private FrameRateOverlay? _frameRate;
	private OriginAxesOverlay? _originAxes;
	private ViewportAxesOverlay? _viewportAxes;
	private CameraPositionOverlay? _cameraPosition;
	private BonePoseOverlay? _bonePose;
	private TerrainOverlay? _terrain;
	private IPointer? _navigationPointer;
	private Point _lastPointerPosition;
	private MouseButton _navigationButton;

	public RuntimeViewportControl() => Focusable = true;

	protected override void OnPointerPressed(PointerPressedEventArgs e)
	{
		base.OnPointerPressed(e);
		if (e.Handled) { return; }
		Focus();
		if (_session?.HasCamera != true) return;
		var buttons = e.GetCurrentPoint(this).Properties;
		if (!buttons.IsRightButtonPressed && !buttons.IsMiddleButtonPressed) return;
		_navigationButton = buttons.IsRightButtonPressed ? MouseButton.Right : MouseButton.Middle;
		_navigationPointer = e.Pointer;
		_lastPointerPosition = e.GetPosition(this);
		e.Pointer.Capture(this);
		e.Handled = true;
	}

	protected override void OnPointerMoved(PointerEventArgs e)
	{
		base.OnPointerMoved(e);
		if (_navigationPointer != e.Pointer) return;
		var position = e.GetPosition(this);
		var delta = position - _lastPointerPosition;
		_lastPointerPosition = position;
		if (_navigationButton == MouseButton.Middle)
			EditCamera(Camera => Camera.Pan((float)delta.X, (float)delta.Y, (float)Bounds.Height));
		else EditCamera(Camera => Camera.Look((float)delta.X, (float)delta.Y));
		e.Handled = true;
	}

	protected override void OnPointerReleased(PointerReleasedEventArgs e)
	{
		base.OnPointerReleased(e);
		if (e.InitialPressMouseButton == _navigationButton) { StopNavigation(); e.Handled = true; }
	}

	protected override void OnPointerCaptureLost(PointerCaptureLostEventArgs e)
	{
		base.OnPointerCaptureLost(e);
		_navigationPointer = null;
		EditCamera(camera => camera.ResetInput());
	}

	protected override void OnLostFocus(FocusChangedEventArgs e)
	{
		base.OnLostFocus(e);
		StopNavigation();
	}

	protected override void OnPointerWheelChanged(PointerWheelEventArgs e)
	{
		base.OnPointerWheelChanged(e);
		Focus();
		EditCamera(camera => camera.Dolly((float)e.Delta.Y));
		e.Handled = true;
	}

	private static bool NavigationKey(Key key) =>
		key is Key.W or Key.A or Key.S or Key.D or Key.Q or Key.E or Key.LeftShift or Key.RightShift;

	protected override void OnKeyDown(KeyEventArgs e)
	{
		base.OnKeyDown(e);
		if (e.Key == Key.Escape) { StopNavigation(); e.Handled = true; }
		else if (_navigationPointer is not null && _navigationButton == MouseButton.Right && NavigationKey(e.Key))
		{
			EditCamera(camera => camera.SetKey(e.Key, true));
			e.Handled = true;
		}
	}

	protected override void OnKeyUp(KeyEventArgs e)
	{
		base.OnKeyUp(e);
		if (!NavigationKey(e.Key)) return;
		EditCamera(camera => camera.SetKey(e.Key, false));
		if (_navigationPointer is not null) e.Handled = true;
	}

	private void StopNavigation()
	{
		var pointer = _navigationPointer;
		_navigationPointer = null;
		pointer?.Capture(null);
		EditCamera(camera => camera.ResetInput());
	}

	private void EditCamera(Action<EditorCameraController> Edit)
	{
		if (_session is not { } session) return;
		lock (session.CameraController.SyncRoot) Edit(session.CameraController);
	}

	public string? PreviewWorld
	{
		get => GetValue(PreviewWorldProperty);
		set => SetValue(PreviewWorldProperty, value);
	}

	protected override void OnApplyTemplate(TemplateAppliedEventArgs eventArguments)
	{
		base.OnApplyTemplate(eventArguments);
		_surface = eventArguments.NameScope.Find<RuntimeViewportSurface>("PART_Surface");
		if (_surface is not null) { _surface.Session = _session; }
		_statusBorder = eventArguments.NameScope.Find<Border>("PART_StatusBorder");
		_status = eventArguments.NameScope.Find<TextBlock>("PART_Status");
		_frameRate = eventArguments.NameScope.Find<FrameRateOverlay>("PART_FrameRate");
		_originAxes = eventArguments.NameScope.Find<OriginAxesOverlay>("PART_OriginAxes");
		_viewportAxes = eventArguments.NameScope.Find<ViewportAxesOverlay>("PART_ViewportAxes");
		_cameraPosition = eventArguments.NameScope.Find<CameraPositionOverlay>("PART_CameraPosition");
		_bonePose = eventArguments.NameScope.Find<BonePoseOverlay>("PART_BonePose");
		_terrain = eventArguments.NameScope.Find<TerrainOverlay>("PART_Terrain");
		if (_frameRate is not null) _frameRate.ProducedFrames = () => _session?.ProducedFrames ?? 0;
	}

	protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs eventArguments)
	{
		base.OnAttachedToVisualTree(eventArguments);
		if (Design.IsDesignMode)
		{
			SetStatus("Runtime viewport");
			return;
		}
		var host = StudioApplication.Host;
		if (host is null)
		{
			SetStatus(StudioApplication.StartupError ?? "Runtime host is not available");
			return;
		}
		try
		{
			host.PreviewFailed += OnPreviewFailed;
			_session = new RuntimeViewportSession(host);
			_session.FramePublished += OnFramePublished;
			_session.CameraAvailabilityChanged += OnCameraAvailabilityChanged;
			_session.Disposing += ClearImage;
			host.AddViewport(_session);
			if (_surface is not null) { _surface.Session = _session; }
			ResizeTarget();
			SetStatus(_session.HasCamera ? "Waiting for the first frame…" : "Add a camera to render the world", _session.HasCamera);
		}
		catch (Exception error)
		{
			host.PreviewFailed -= OnPreviewFailed;
			SetStatus(error.Message);
			if (DataContext is EditorViewModel editor) { editor.ReportError(error.Message); }
		}
	}

	protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs eventArguments)
	{
		StopNavigation();
		if (Design.IsDesignMode)
		{
			base.OnDetachedFromVisualTree(eventArguments);
			return;
		}
		// Detach from the host before releasing the session: the host must not call
		// into a viewport that is being torn down.
		if (StudioApplication.Host is { } host) host.PreviewFailed -= OnPreviewFailed;
		if (_session is not null)
		{
			ClearImage();
			_session.FramePublished -= OnFramePublished;
			_session.CameraAvailabilityChanged -= OnCameraAvailabilityChanged;
			_session.Disposing -= ClearImage;
			_session.Dispose();
			_session = null;
			if (_surface is not null) { _surface.Session = null; }
		}
		base.OnDetachedFromVisualTree(eventArguments);
	}

	private void ClearImage()
	{
		_surface?.ClearFrame();
		_originAxes?.Update(null, default);
		_viewportAxes?.Update(null);
		_cameraPosition?.Update(null);
		_bonePose?.UpdateCamera(null);
		_terrain?.UpdateCamera(null);
		if (_surface is not null) { _surface.IsVisible = false; }
	}

	/// @brief Shows the native failure even when no frame was ever published.
	private void OnPreviewFailed(string message) => SetStatus(message);

	private void OnFramePublished()
	{
		_surface?.PresentFrame();
		if (_session is not null) _frameRate?.RecordFrame(_session.FrameTimings);
		if (_session is { } session) {
			lock (session.CameraController.SyncRoot) {
				FyuuCamera? camera = session.CameraController.Initialized ? session.CameraController.Camera : null;
				_originAxes?.Update(camera, Bounds.Size);
				_viewportAxes?.Update(camera);
				_cameraPosition?.Update(camera);
				_bonePose?.FramePresented(camera);
				_terrain?.UpdateCamera(camera);
			}
		}
		SetStatus(null);
	}

	/// <summary>
	/// Explains an empty viewport: the world renders nothing until it carries a camera.
	/// The session raises this on the UI thread whenever that changes.
	/// </summary>
	private void OnCameraAvailabilityChanged()
	{
		if (_session?.HasCamera == true)
		{
			SetStatus(null);
			return;
		}
		_originAxes?.Update(null, default);
		_viewportAxes?.Update(null);
		_cameraPosition?.Update(null);
		SetStatus("Add a camera to render the world");
	}

	protected override Size ArrangeOverride(Size finalSize)
	{
		var result = base.ArrangeOverride(finalSize);
		// Bounds still describes the previous arrangement while ArrangeOverride is
		// running. On the first editor layout it is commonly 0 x 0, which used to
		// postpone view creation until the window was manually resized.
		ResizeTarget(finalSize);
		return result;
	}

	protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
	{
		base.OnPropertyChanged(change);
		/// @brief Refreshes viewport presentation when the current World document changes.
		if (change.Property == PreviewWorldProperty) { ClearImage(); RefreshStatus(); }
	}

	/// <summary>
	/// Reports the project's state in the viewport. The engine publishes the first frame
	/// on its own, so a view only has to say whether a world is open and renderable.
	/// </summary>
	private void RefreshStatus()
	{
		if (StudioApplication.Host is null)
		{
			SetStatus("Studio host unavailable");
			return;
		}
		if (PreviewWorld is null)
		{
			SetStatus("Open or create a world");
			return;
		}
		SetStatus(_session?.HasCamera == true ? "Waiting for the first frame…" : "Add a camera to render the world", _session?.HasCamera == true);
	}

	private void ResizeTarget(Size? arrangedSize = null)
	{
		var size = arrangedSize ?? Bounds.Size;
		if (_session is null || size.Width <= 0 || size.Height <= 0)
		{
			return;
		}
		var scaling = TopLevel.GetTopLevel(this)?.RenderScaling ?? 1.0;
		var width = (uint)Math.Clamp(Math.Ceiling(size.Width * scaling), 1, 4096);
		var height = (uint)Math.Clamp(Math.Ceiling(size.Height * scaling), 1, 4096);
		_session.Resize(width, height);
	}

	private void SetStatus(string? message, bool showSurface = false)
	{
		if (_surface is not null) { _surface.IsVisible = _session?.HasCamera == true && (message is null || showSurface); }
		if (_status is null)
		{
			return;
		}
		_status.Text = message;
		if (_statusBorder is not null)
		{
			_statusBorder.IsVisible = !string.IsNullOrWhiteSpace(message);
		}
	}
}
