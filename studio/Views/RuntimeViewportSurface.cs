using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using FyuuStudio.Runtime;
namespace FyuuStudio.Views;

/// @brief Displays offscreen RGBA8 readback through Avalonia without creating a native child window.
internal sealed class RuntimeViewportSurface : Image
{
    private RuntimeViewportSession? _session;
    private WriteableBitmap? _bitmap;
    private bool _animationQueued;
    private readonly Action<TimeSpan> Animate;
    /// @brief Uses one animation callback and lets Avalonia scale the physical-pixel bitmap.
    public RuntimeViewportSurface()
    {
        Animate = OnAnimationFrame;
        Stretch = Stretch.Fill;
        IsHitTestVisible = false;
    }
    internal RuntimeViewportSession? Session
    {
        get => _session;
        set
        {
            _session = value;
            ClearFrame();
            ScheduleAnimation();
        }
    }
    /// @brief Replaces the UI-owned bitmap only when dimensions change and copies a completed frame.
    internal void PresentFrame()
    {
        if (_session is not { } session) { return; }
        var (width, height) = session.FrameSize;
        if (width == 0 || height == 0) { return; }
        if (_bitmap is null || _bitmap.PixelSize.Width != width || _bitmap.PixelSize.Height != height)
        {
            ClearFrame();
            _bitmap = new WriteableBitmap(new PixelSize(checked((int)width), checked((int)height)), new Vector(96, 96), PixelFormat.Rgba8888, AlphaFormat.Opaque);
            Source = _bitmap;
        }
        using (var frame = _bitmap.Lock())
        {
            if (!session.CopyFrame(frame.Address, frame.RowBytes, width, height)) { return; }
        }
        InvalidateVisual();
    }
    /// @brief Releases the displayed bitmap on the UI thread after removing its Image reference.
    internal void ClearFrame()
    {
        Source = null;
        _bitmap?.Dispose();
        _bitmap = null;
    }
    /// @brief Maintains at most one UI animation callback and requests work only while visible.
    private void ScheduleAnimation()
    {
        if (_animationQueued || _session is null || !IsEffectivelyVisible) { return; }
        if (TopLevel.GetTopLevel(this) is not { } top) { return; }
        _animationQueued = true;
        top.RequestAnimationFrame(Animate);
        InvalidateVisual();
    }
    /// @brief Requests offscreen frames without passing an HWND to the engine.
    private void OnAnimationFrame(TimeSpan time)
    {
        _animationQueued = false;
        if (_session is null || !IsEffectivelyVisible) { return; }
        if (TopLevel.GetTopLevel(this) is not Window { WindowState: WindowState.Minimized })
        {
            _session.RequestFrame();
        }
        ScheduleAnimation();
    }
    protected override void OnPropertyChanged(AvaloniaPropertyChangedEventArgs change)
    {
        base.OnPropertyChanged(change);
        if (change.Property == IsVisibleProperty && IsVisible) { ScheduleAnimation(); }
    }
    protected override void OnAttachedToVisualTree(VisualTreeAttachmentEventArgs arguments)
    {
        base.OnAttachedToVisualTree(arguments);
        ScheduleAnimation();
    }
    protected override void OnDetachedFromVisualTree(VisualTreeAttachmentEventArgs arguments)
    {
        ClearFrame();
        base.OnDetachedFromVisualTree(arguments);
    }
}
