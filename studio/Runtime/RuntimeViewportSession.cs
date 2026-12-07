using System.Diagnostics;
using System.Runtime.InteropServices;
using Avalonia.Threading;
namespace FyuuStudio.Runtime;

/// @brief Owns an offscreen output and bounded latest-frame exchange with the Avalonia UI.
internal sealed class RuntimeViewportSession : IDisposable {
    private readonly StudioHost _host;
    private readonly object _requests = new();
    private uint _requestedWidth, _requestedHeight;
    private nint _output;
    private byte[] _renderPixels = [], _publishedPixels = [];
    private uint _publishedWidth, _publishedHeight;
    private uint _width, _height;
    private long _producedFrames, _presentedFrames;
    private long _lastTick;
    private int _frameRequested;
    private volatile bool _disposed;
    private bool _hadCamera;
    private Task<FyuuRenderResult>? _pending;
    private GCHandle _pixelPin;
    private long _submissionStarted;
    private double _submitMilliseconds;
    /// @brief Reports the last UI bitmap copy duration, excluding GPU readback.
    internal double CopyMilliseconds { get; private set; }
    public RuntimeViewportSession(StudioHost host) => _host = host;
    public EditorCameraController CameraController { get; } = new();
    public FyuuFrameTimings FrameTimings { get; private set; }
    public long ProducedFrames => Interlocked.Read(ref _producedFrames);
    /// @brief Reports worker-owned output dimensions for integration validation.
    internal (uint Width, uint Height) OutputSize => (_width, _height);
    public bool HasCamera => _host.WorldSession.ActiveCameraID != 0;
    internal bool IsDisposed => _disposed;
    internal bool CanRetire => _pending is null || _pending.IsCompleted;
    internal Task Pending => (Task?)_pending ?? Task.CompletedTask;
    public event Action? FramePublished;
    public event Action? CameraAvailabilityChanged;
    public event Action? Disposing;
    /// @brief Supplies physical pixel dimensions without touching native resources on the UI thread.
    public void Resize(uint width, uint height) {
        lock (_requests) { _requestedWidth = width; _requestedHeight = height; }
        _host.Wake();
    }
    /// @brief Coalesces UI animation ticks into a single pending worker submission.
    internal void RequestFrame() {
        Interlocked.Exchange(ref _frameRequested, 1);
        _host.Wake();
    }
    /// @brief Admits one asynchronous frame; the worker remains available until native notification.
    internal unsafe bool Render(nint renderer, WorldSession world) {
        if (_pending is not null)
        {
            if (!_pending.IsCompleted) { return false; }
            if (!CompletePending()) { return false; }
        }
        if (_disposed) { return false; }
        uint width, height;
        lock (_requests) { width = _requestedWidth; height = _requestedHeight;  }
        var hasCamera = world.ActiveCameraID != 0;
        if (_hadCamera != hasCamera) {
            _hadCamera = hasCamera;
            Dispatcher.UIThread.Post(() => { if (!_disposed) CameraAvailabilityChanged?.Invoke(); });
        }
        if (width == 0 || height == 0 || !hasCamera) {
            ReleaseNative();
            return false;
        }
        if (Interlocked.Exchange(ref _frameRequested, 0) == 0) { return false; }
        if (_output == 0 || _width != width || _height != height) {
            ReleaseNative();
            /** @brief Avalonia's RGBA bitmap consumes display-encoded sRGB pixels. */
            var descriptor = new FyuuRenderOutputDescriptor { Width = width, Height = height, ColorFormat = 1 };
            descriptor.Clear[0] = .04f; descriptor.Clear[1] = .06f; descriptor.Clear[2] = .09f; descriptor.Clear[3] = 1;
            var configured = descriptor;
            NativeCall.Check(error => NativeMethods.Fyuu_RendererCreateOutput(renderer, in configured, out _output, error));
            _width = width; _height = height;
        }
        var now = Stopwatch.GetTimestamp();
        lock (CameraController.SyncRoot) {
            if (!CameraController.Dirty && world.TryGetActiveCamera(out var camera)) { CameraController.Synchronize(camera); }
            CameraController.Update(_lastTick == 0 ? 0 : (float)Stopwatch.GetElapsedTime(_lastTick, now).TotalSeconds);
            if (CameraController.Dirty) {
                world.ApplyActiveCamera(CameraController.Camera);
                CameraController.Submitted();
            }
        }
        world.StreamTerrainChunks();
        _lastTick = now;
        int size = checked((int)((ulong)width * height * 4));
        if (_renderPixels.Length != size) { _renderPixels = new byte[size]; }
        _pixelPin = GCHandle.Alloc(_renderPixels, GCHandleType.Pinned);
        _submissionStarted = now;
        try
        {
            var view = new FyuuRenderView { CameraID = world.ActiveNativeCameraID, Output = _output, Width = width, Height = height, Readback = _pixelPin.AddrOfPinnedObject(), ReadbackSize = (nuint)size };
            var pointer = (nint)(&view);
            _pending = NativeAwait.Start((Callback, Context, Error) => NativeMethods.Fyuu_RendererRender(renderer, world.Handle, (FyuuRenderView*)pointer, 1, Callback, Context, Error),
                static Operation => {
                    FyuuRenderResult result = default;
                    NativeCall.Check(Error => NativeMethods.Fyuu_RenderOperationGetResult(Operation, out result, Error));
                    return result;
                },
                static Operation => NativeCall.Check(Operation, static (Value, Error) => NativeMethods.Fyuu_RenderOperationDestroy(Value, Error)), _host.Wake);
            _submitMilliseconds = Stopwatch.GetElapsedTime(now).TotalMilliseconds;
        }
        catch
        {
            _pixelPin.Free();
            throw;
        }
        return false;
    }
    /// @brief Consumes an already-completed result on the owner worker and releases its pinned readback storage.
    internal bool CompletePending()
    {
        if (_pending is null) { return true; }
        if (!_pending.IsCompleted) { throw new InvalidOperationException("An in-flight frame must be drained asynchronously."); }
        var pending = _pending;
        _pending = null;
        try
        {
            var result = pending.GetAwaiter().GetResult();
            if (result.Views != 1 || result.Outputs != 1) { throw new InvalidOperationException("Native submission returned unexpected view/output counts"); }
            if (_disposed) { return true; }
            lock (_requests)
            {
                (_renderPixels, _publishedPixels) = (_publishedPixels, _renderPixels);
                _publishedWidth = _width; _publishedHeight = _height;
            }
            FrameTimings = new FyuuFrameTimings { RenderMs = Stopwatch.GetElapsedTime(_submissionStarted).TotalMilliseconds, SubmitMs = _submitMilliseconds };
            Interlocked.Increment(ref _producedFrames);
            _host.NotifyFrameReady();
            return true;
        }
        catch (Exception error) { _host.ReportWorkerFailure(error); return false; }
        finally { if (_pixelPin.IsAllocated) { _pixelPin.Free(); } }
    }
    /// @brief Copies the latest complete frame into UI-owned bitmap storage while excluding buffer reuse.
    internal bool CopyFrame(nint address, int stride, uint width, uint height)
    {
        var started = Stopwatch.GetTimestamp();
        lock (_requests)
        {
            if (_publishedWidth != width || _publishedHeight != height || _publishedPixels.Length == 0) { return false; }
            int rowBytes = checked((int)width * 4);
            for (int row = 0; row < height; ++row)
            {
                Marshal.Copy(_publishedPixels, row * rowBytes, address + row * stride, rowBytes);
            }
            CopyMilliseconds = Stopwatch.GetElapsedTime(started).TotalMilliseconds;
            return true;
        }
    }
    /// @brief Reports the latest complete frame dimensions to the UI.
    internal (uint Width, uint Height) FrameSize
    {
        get { lock (_requests) { return (_publishedWidth, _publishedHeight); } }
    }
    /// @brief Counts pixels differing from the corner background for real-GPU integration checks.
    internal int CountFramePixels()
    {
        lock (_requests)
        {
            int count = 0;
            for (int offset = 4; offset < _publishedPixels.Length; offset += 4)
            {
                if (_publishedPixels[offset] != _publishedPixels[0] || _publishedPixels[offset + 1] != _publishedPixels[1] || _publishedPixels[offset + 2] != _publishedPixels[2])
                {
                    ++count;
                }
            }
            return count;
        }
    }
    /// @brief Reports a corner sample when integration pixel validation fails.
    internal string DescribeFrame()
    {
        lock (_requests)
        {
            return $"{_publishedWidth}x{_publishedHeight}, bytes={_publishedPixels.Length}, corner={string.Join(',', _publishedPixels.Take(4))}";
        }
    }
    /// @brief Coalesces completed native frames into one UI notification after pixel readback.
    internal void PresentLatest() {
        if (_disposed) { return; }
        var produced = ProducedFrames;
        if (produced == _presentedFrames) { return; }
        _presentedFrames = produced;
        FramePublished?.Invoke();
    }
    internal void ReleaseNative() {
        CompletePending();
        if (_output != 0) {
            var output = _output; _output = 0;
            NativeCall.Check(error => NativeMethods.Fyuu_RenderOutputDestroy(output, error));
        }
        _lastTick = 0;
    }
    internal void DetachRuntime() {
        lock (CameraController.SyncRoot) { CameraController.Clear(); }
        _hadCamera = false;
        lock (_requests) { _publishedWidth = 0; _publishedHeight = 0; _publishedPixels = []; }
        CameraAvailabilityChanged?.Invoke();
    }
    public void Dispose() {
        if (_disposed) { return; }
        _disposed = true;
        _host.RemoveViewport(this);
        Disposing?.Invoke();
        Disposing = null; FramePublished = null; CameraAvailabilityChanged = null;
    }
}
