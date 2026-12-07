using System.Diagnostics;
using Avalonia.Threading;
using FyuuStudio.Project;

namespace FyuuStudio.Runtime;

/// @brief Owns offscreen World rendering on one worker and publishes pixels to Avalonia.
internal sealed partial class StudioHost : IAsyncDisposable
{
    /** @brief Studio keeps the default adapter ranking; the selector remains available to native callers. */
    private static readonly FyuuDeviceSelection DefaultDeviceSelection = new() { Policy = FyuuDeviceSelectionPolicy.PreferPerformance };
    private readonly List<RuntimeViewportSession> _viewports = [];
    private readonly List<RuntimeViewportSession> _nativeViewports = [];
    private readonly RuntimeWorker _worker;
    private bool _paused;
    private volatile bool _previewReady;
    private volatile bool _workerFailed;

    private FyuuRenderBackend _nativeBackend;
    private nint _renderer;
    private bool _initializationFailed;
    private bool _engineAcquired;
    private nint _runtime;
    private WorldSession _world = new();

    /// <summary>Worker-owned world session backing the editor's world panel.</summary>
    internal WorldSession WorldSession => _world;
    private int _presentationQueued;
    private volatile bool _presentationEnabled;
    private volatile bool _disposed;
    private Task? _serializationTask;
    private Task? _worldChangeTask;
    public async Task StopPreviewAsync()
    {
        if (_serializationTask is { IsCompleted: false } serialization)
        {
            try { await serialization; }
            catch (Exception error) { Debug.WriteLine($"[Fyuu] World serialization failed while stopping preview: {error}"); }
        }
        await RetirePresentedFramesAsync();
        _presentationEnabled = false;
        await _worker.InvokeAsync(() => ReleasePreview(false));
        DetachViewports(false);
    }

    public StudioHost()
    {
        _worker = new RuntimeWorker(PumpFrames, ReportWorkerFailure);
    }

    public string LastError { get; private set; } = string.Empty;
    /// @brief Reports a failed preview on the UI thread instead of leaving a silent empty viewport.
    internal event Action<string>? PreviewFailed;

    /// @brief Retains the original failure and schedules its presentation without retrying native work.
    private void ReportPreviewFailure(string message)
    {
        LastError = message;
        Dispatcher.UIThread.Post(() => { if (!_disposed) PreviewFailed?.Invoke(message); });
    }
    /// @brief Reports asynchronous frame failures on the same path as worker-pump failures.
    internal void ReportWorkerFailure(Exception error)
    {
        _workerFailed = true;
        ReportPreviewFailure(error.Message);
        Debug.WriteLine($"[Fyuu] Runtime worker failed: {error}");
    }
    public FyuuRenderBackend Backend { get; private set; } = FyuuRenderBackend.Default;

    /// <summary>The backend the engine actually selected, which may resolve Automatic.</summary>
    public FyuuRenderBackend SelectedBackend { get; private set; } = FyuuRenderBackend.Default;

    internal bool HasPreview => _previewReady;
    /// @brief Counts real GPU submissions observed by the UI-owned viewport sessions.
    internal long ProducedFrames => _viewports.Sum(viewport => viewport.ProducedFrames);

    /// @brief Initializes the engine once, then owns only preview resources and a log subscription.
    private void StartPreview(FyuuRenderBackend backend, WorldEnvironment? environment = null)
    {
        var name = "Fyuu Studio"u8;
        unsafe
        {
            fixed (byte* namePointer = name)
            {
                try
                {
                    if (!_engineAcquired)
                    {
                        var descriptor = new FyuuRuntimeDescriptor
                        {
                            Subsystems = FyuuSubsystem.Log | FyuuSubsystem.Animation | FyuuSubsystem.Physics,
                            ApplicationName = new Fyuu_StringView((nint)namePointer, (nuint)name.Length),
                            ApplicationVersion = new FyuuVersion { Major = 0, Minor = 1 }
                        };
                        _initializationFailed = true;
                        NativeCall.Check(error => NativeMethods.Fyuu_CreateRuntime(in descriptor, out _runtime, error));
                        _engineAcquired = true;
                        _initializationFailed = false;
                    }
                    if (_renderer == 0)
                    {
                        NativeCall.Check(error => NativeMethods.Fyuu_RendererCreate(backend, in DefaultDeviceSelection, out _renderer, error));
                    }
                    NativeCall.Check(error => NativeMethods.Fyuu_RendererGetBackend(_renderer, out _nativeBackend, error));
                    SelectedBackend = _nativeBackend;
                    _world.Create(environment);
                    _previewReady = true;
                    VerifyNativeRuntimePath();
                }
                catch
                {
                    if (_previewReady)
                    {
                        _world.Destroy();
                        _previewReady = false;
                    }
                    throw;
                }
            }
        }
    }

    private static void VerifyNativeRuntimePath()
    {
        if (!OperatingSystem.IsWindows())
        {
            return;
        }
        var expected = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "FyuuEngine.dll"));
        var loaded = Process.GetCurrentProcess().Modules
            .Cast<ProcessModule>()
            .FirstOrDefault(module =>
                string.Equals(module.ModuleName, "FyuuEngine.dll", StringComparison.OrdinalIgnoreCase)
            )?.FileName;
        if (string.IsNullOrWhiteSpace(loaded))
        {
            throw new InvalidOperationException("The loaded FyuuEngine.dll could not be located.");
        }
        loaded = Path.GetFullPath(loaded);
        Debug.WriteLine($"[Fyuu] [Studio] Loaded native Runtime: {loaded}");
        if (!string.Equals(expected, loaded, StringComparison.OrdinalIgnoreCase))
        {
            throw new InvalidOperationException(
                $"Studio loaded FyuuEngine.dll from '{loaded}', expected '{expected}'."
            );
        }
    }

    public void AddViewport(RuntimeViewportSession viewport)
    {
        if (!_viewports.Contains(viewport))
        {
            _viewports.Add(viewport);
            _worker.Invoke(() => _nativeViewports.Add(viewport));
        }
    }

    public void RemoveViewport(RuntimeViewportSession viewport)
    {
        _viewports.Remove(viewport);
        Wake();
    }

    /// @brief Opens an empty World or restores its self-contained bytes.
    public Task OpenWorldAsync(FyuuRenderBackend backend, FyuuStudio.Project.WorldEnvironment? environment = null, byte[]? data = null)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (_worldChangeTask is { IsCompleted: false }) { throw new InvalidOperationException("A World replacement is already running."); }
        _worldChangeTask = OpenWorldCoreAsync(backend, environment, data);
        return _worldChangeTask;
    }
    /// @brief Replaces only rendering resources while retaining the live World and its editor placement identities.
    internal Task SwitchBackendAsync(FyuuRenderBackend backend)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (!_previewReady) { throw new InvalidOperationException("Open a World before switching its backend."); }
        if (_worldChangeTask is { IsCompleted: false } || _serializationTask is { IsCompleted: false }) {
            throw new InvalidOperationException("Wait for the current World operation.");
        }
        if (Backend == backend) { return Task.CompletedTask; }
        _worldChangeTask = SwitchBackendCoreAsync(backend);
        return _worldChangeTask;
    }

    /// @brief Validates a candidate before draining frames; output guards retire before the old Renderer.
    private async Task SwitchBackendCoreAsync(FyuuRenderBackend backend)
    {
        nint candidate = 0;
        var paused = false;
        try {
            var selected = await _worker.InvokeAsync(() => {
                NativeCall.Check(Error => NativeMethods.Fyuu_RendererCreate(backend, in DefaultDeviceSelection, out candidate, Error));
                FyuuRenderBackend actual = default;
                NativeCall.Check(Error => NativeMethods.Fyuu_RendererGetBackend(candidate, out actual, Error));
                return actual;
            });
            ObjectDisposedException.ThrowIf(_disposed, this);
            paused = true;
            await RetirePresentedFramesAsync();
            ObjectDisposedException.ThrowIf(_disposed, this);
            await _worker.InvokeAsync(() => {
                foreach (var viewport in _nativeViewports) { viewport.ReleaseNative(); }
                _world.RestoreInitialDynamicGeometry();
                foreach(var action in _animations.Values){action.Rebind();}
                NativeCall.Check(Error => NativeMethods.Fyuu_RendererDestroy(_renderer, Error));
                _renderer = candidate;
                candidate = 0;
                Backend = backend;
                SelectedBackend = _nativeBackend = selected;
                LastError = string.Empty;
                _workerFailed = false;
            });
        } finally {
            if (candidate != 0) {
                await _worker.InvokeAsync(() => NativeCall.Check(Error => NativeMethods.Fyuu_RendererDestroy(candidate, Error)));
            }
            if (paused && !_disposed) {
                await _worker.InvokeAsync(() => _paused = false);
                _presentationEnabled = true;
                NotifyFrameReady();
            }
        }
    }

    /// @brief Keeps a candidate Renderer owned until either commit or shutdown-safe retirement.
    private async Task OpenWorldCoreAsync(FyuuRenderBackend backend, FyuuStudio.Project.WorldEnvironment? environment, byte[]? data)
    {
        if (_initializationFailed) { throw new InvalidOperationException("Engine initialization failed. Restart Studio before trying again."); }
        environment?.Validate();
        if (!_previewReady || Backend != backend)
        {
            nint candidate = 0;
            try
            {
                if (_renderer != 0 && Backend != backend)
                {
                    /** @brief Reject unsupported devices before retiring any live World, output or Renderer. */
                    await _worker.InvokeAsync(() => NativeCall.Check(Error => NativeMethods.Fyuu_RendererCreate(backend, in DefaultDeviceSelection, out candidate, Error)));
                }
                ObjectDisposedException.ThrowIf(_disposed, this);
                await StopPreviewAsync();
                ObjectDisposedException.ThrowIf(_disposed, this);
                await _worker.InvokeAsync(() =>
                {
                    if (candidate != 0)
                    {
                        NativeCall.Check(Error => NativeMethods.Fyuu_RendererDestroy(_renderer, Error));
                        _renderer = candidate;
                        candidate = 0;
                    }
                });
                _workerFailed = false;
                Backend = backend;
                LastError = string.Empty;
                await _worker.InvokeAsync(() => { StartPreview(backend, environment); _paused = true; });
                _presentationEnabled = true;
            }
            finally
            {
                /** @brief A candidate not committed to the host must retire on its native owner thread. */
                if (candidate != 0)
                {
                    await _worker.InvokeAsync(() => NativeCall.Check(Error => NativeMethods.Fyuu_RendererDestroy(candidate, Error)));
                }
            }
        }
        else
        {
            await RetirePresentedFramesAsync();
            if(data is null){await _worker.InvokeAsync(() => { ClearAnimations(); _world.Create(environment); });}
            _presentationEnabled = true;
        }
        await _worker.InvokeAsync(() =>
        {
            if (data is not null) { RestoreEditableWorld(data); }
            _paused = false;
            Debug.WriteLine($"[Fyuu] [Studio] World opened on {SelectedBackend}.");
        });
        NotifyFrameReady();
    }
    public Task<WorldItemInfo> AddCameraAsync(string name, float[]? position = null, float[]? rotation = null,
        int projection = 0, float fieldOfView = WorldSession.DefaultFieldOfView,
        float orthographicSize = 10, float nearPlane = 0.1f, float farPlane = 1000)
    {
        if (!_previewReady) throw new InvalidOperationException("Open a world before adding a camera.");
        var placed = _worker.Invoke(() => _world.AddCamera(name, position, rotation, projection,
            fieldOfView, orthographicSize, nearPlane, farPlane));
        NotifyFrameReady();
        return Task.FromResult(placed);
    }

    /// @brief Adds a confirmed light on the Runtime worker; no native handle reaches the UI.
    public Task<WorldItemInfo> AddLightAsync(string name, float[] position, float[] rotation, LightSettings light)
    {
        if (!_previewReady) throw new InvalidOperationException("Open a world before adding a light.");
        var placed = _worker.Invoke(() => _world.AddLight(name, position, rotation, light));
        NotifyFrameReady();
        return Task.FromResult(placed);
    }
    /// @brief Replaces light emission and enabled state on its owning worker.
    public void SetItemLight(long id, LightSettings light) => ApplyItem(id, session => session.SetLight(id, light));

    /// <summary>Immutable snapshot of everything placed in the open world.</summary>
    public IReadOnlyList<WorldItemInfo> WorldItems
        => _previewReady ? _worker.Invoke(_world.Snapshot) : [];

    /// <summary>Session identity of the camera the viewports render through; zero when none.</summary>
    public long ActiveCameraID => _previewReady ? _worker.Invoke(() => _world.ActiveCameraID) : 0;

    /// @brief Reads world gravity and ambient illumination without exposing a native handle to UI callers.
    public FyuuStudio.Project.WorldEnvironment WorldEnvironment => _worker.Invoke(_world.GetEnvironment);

    /// @brief Updates the current world on its worker without recreating the Runtime, cameras or other placements.
    public async Task SetWorldEnvironmentAsync(FyuuStudio.Project.WorldEnvironment environment)
    {
        environment.Validate();
        await _worker.InvokeAsync(() => _world.SetEnvironment(environment));
        NotifyFrameReady();
    }

    /// <summary>Removes one placement; the handle is released without waiting for GPU work.</summary>
    /// <param name="id">Session identity returned when the item was placed.</param>
    public void RemoveWorldItem(long id)
    {
        if (!_previewReady) return;
        _worker.Invoke(() => { if (_animations.Remove(id,out var action)) { action.Dispose(); } _world.Remove(id); });
        NotifyFrameReady();
    }

    /// <summary>Selects the camera every viewport renders through.</summary>
    /// <param name="id">Session identity of a placed camera.</param>
    public void SetActiveCamera(long id)
    {
        if (!_previewReady) return;
        _worker.Invoke(() => _world.SetActiveCamera(id));
        NotifyFrameReady();
    }

    /// <summary>Copies a finite homogeneous position onto one placement.</summary>
    /// <param name="id">Session identity.</param>
    /// <param name="x">World X position.</param>
    /// <param name="y">World Y position.</param>
    /// <param name="z">World Z position.</param>
    public void SetItemPosition(long id, float x, float y, float z) => ApplyItem(id, session => session.SetPosition(id, x, y, z));

    /// <summary>Copies a unit quaternion onto one placement.</summary>
    /// <param name="id">Session identity.</param>
    /// <param name="x">Quaternion X component.</param>
    /// <param name="y">Quaternion Y component.</param>
    /// <param name="z">Quaternion Z component.</param>
    /// <param name="w">Quaternion W component.</param>
    public void SetItemRotation(long id, float x, float y, float z, float w)
        => ApplyItem(id, session => session.SetRotation(id, x, y, z, w));

    /// <summary>Copies local-axis scale factors onto one renderable object.</summary>
    /// <param name="id">Session identity.</param>
    /// <param name="x">Local X scale.</param>
    /// <param name="y">Local Y scale.</param>
    /// <param name="z">Local Z scale.</param>
    public void SetItemScale(long id, float x, float y, float z) => ApplyItem(id, session => session.SetScale(id, x, y, z));

    /// <summary>Hides or shows one renderable object.</summary>
    /// <param name="id">Session identity.</param>
    /// <param name="visible">New visibility.</param>
    public void SetItemVisible(long id, bool visible) => ApplyItem(id, session => session.SetVisible(id, visible));

    /// <summary>Copies projection settings onto one placed camera.</summary>
    /// <param name="id">Session identity.</param>
    /// <param name="projection">Zero selects perspective, one selects orthographic.</param>
    /// <param name="fieldOfView">Perspective vertical field of view in radians.</param>
    /// <param name="orthographicSize">Orthographic vertical extent.</param>
    /// <param name="nearPlane">Positive near clipping distance.</param>
    /// <param name="farPlane">Far clipping distance.</param>
    public void SetItemProjection(long id, int projection, float fieldOfView, float orthographicSize, float nearPlane, float farPlane)
        => ApplyItem(id, session => session.SetProjection(id, projection, fieldOfView, orthographicSize, nearPlane, farPlane));

    /// <summary>Runs one editor edit on the Runtime worker and republishes the frame.</summary>
    /// <param name="id">Session identity the edit applies to.</param>
    /// <param name="edit">Worker-owned mutation.</param>
    private void ApplyItem(long id, Action<WorldSession> edit)
    {
        if (!_previewReady) return;
        _worker.Invoke(() => edit(_world));
        NotifyFrameReady();
    }

    private async Task RetirePresentedFramesAsync()
    {
        _presentationEnabled = false;
        var sessions = await _worker.InvokeAsync(() => { _paused = true; return _nativeViewports.ToArray(); });
        try { await Task.WhenAll(sessions.Select(Viewport => Viewport.Pending)); }
        catch (Exception) { /** @brief CompletePending reports each execution failure on the owner thread below. */ }
        await _worker.InvokeAsync(() => { foreach (var viewport in sessions) { viewport.CompletePending(); } });
    }

    /// @brief Coalesces notifications; releasing the gate before consumption prevents lost publications.
    internal void NotifyFrameReady()
    {
        if (!_presentationEnabled || _disposed ||
            Interlocked.CompareExchange(ref _presentationQueued, 1, 0) != 0) return;
        Dispatcher.UIThread.Post(static state => ((StudioHost)state!).PresentFrames(), this, DispatcherPriority.Render);
    }

    /// @brief Keeps presentation and editing on the existing native worker without an engine-owned host loop.
    private bool PumpFrames() {
        if (_disposed) { return false; }
        var active = false;
        for (int index = _nativeViewports.Count - 1; index >= 0; --index)
        {
            var viewport = _nativeViewports[index];
            if (viewport.IsDisposed && viewport.CanRetire)
            {
                viewport.ReleaseNative();
                _nativeViewports.RemoveAt(index);
            }
            else if (!_paused && _previewReady && !_workerFailed) { active |= viewport.Render(_renderer, _world); }
        }
        return active;
    }
    /// @brief Reads actual output dimensions on the native owner thread for resize validation.
    internal Task<(uint Width, uint Height)> ReadOutputSizeAsync() => _worker.InvokeAsync(() => _nativeViewports.Count == 0 ? (0u, 0u) : _nativeViewports[0].OutputSize);

    /// @brief Counts non-background readback pixels for integration validation.
    internal Task<int> ReadFramePixelCountAsync() => _worker.InvokeAsync(() => _nativeViewports.Count == 0 ? 0 : _nativeViewports[0].CountFramePixels());
    /// @brief Tracks the active save so shutdown cannot retire its borrowed World prematurely.
    internal Task SaveWorldAsync(string path)
    {
        ObjectDisposedException.ThrowIf(_disposed, this);
        if (_worldChangeTask is { IsCompleted: false }) { throw new InvalidOperationException("Wait for World replacement before saving."); }
        if (_serializationTask is { IsCompleted: false }) { throw new InvalidOperationException("A World serialization is already running."); }
        _serializationTask = SaveWorldCoreAsync(path);
        return _serializationTask;
    }
    /// @brief Freezes World mutations during native encoding, then writes on a host file worker.
    private async Task SaveWorldCoreAsync(string path)
    {
        await RetirePresentedFramesAsync();
        try
        {
            var pending = await _worker.InvokeAsync(() => {
                if (!_previewReady) { throw new InvalidOperationException("Open a world before saving."); }
                _world.CommitTerrainSources();
                var editorData=WorldEditorData.Capture(_world,_animations);
                return NativeWorldData.SerializeAsync(_world.Handle,editorData);
            });
            using var data = await pending;
            await Task.Run(() =>
            {
                nint address = 0;
                nuint size = 0;
                NativeCall.Check(Error => NativeMethods.Fyuu_WorldDataGetBytes(data, out address, out size, Error));
                string destination = Path.GetFullPath(path);
                string temporary = destination + "." + Guid.NewGuid().ToString("N") + ".tmp";
                bool created = false;
                try
                {
                    using (var file = new FileStream(temporary, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                    {
                        created = true;
                        unsafe
                        {
                            byte* cursor = (byte*)address;
                            while (size != 0)
                            {
                                int count = (int)Math.Min(size, (nuint)int.MaxValue);
                                file.Write(new ReadOnlySpan<byte>(cursor, count));
                                cursor += count; size -= (nuint)count;
                            }
                        }
                        file.Flush(true);
                    }
                    File.Move(temporary, destination, true);
                }
                finally { if (created && File.Exists(temporary)) { File.Delete(temporary); } }
            });
        }
        finally
        {
            if (!_disposed)
            {
                await _worker.InvokeAsync(() => _paused = false);
                _presentationEnabled = true;
                NotifyFrameReady();
            }
        }
    }
    /// @brief Describes the completed CPU readback when a validation fails.
    internal Task<string> DescribeFrameAsync() => _worker.InvokeAsync(() => _nativeViewports.Count == 0 ? "No viewport" : _nativeViewports[0].DescribeFrame());
    internal void Wake()
    {
        if (_disposed) { return; }
        try { _worker.Wake(); }
        catch (ObjectDisposedException) when (_disposed) { }
    }
    /// @brief Places explicit geometry into the current test world on its owner thread.
    internal Task AddGeometryAsync(string name, float[] positions, float[] colors) => _worker.InvokeAsync(() => _world.AddGeometry(name, positions, colors));

    private void PresentFrames()
    {
        Interlocked.Exchange(ref _presentationQueued, 0);
        if (!_presentationEnabled || _disposed) return;
        /// @brief One local reference preserves snapshot semantics if callbacks add or remove viewports.
        if (_viewports.Count == 1) {
            PresentViewport(_viewports[0]);
            return;
        }
        foreach (var viewport in _viewports.ToArray())
            PresentViewport(viewport);
    }

    /// @brief Isolates presentation failures while allowing callbacks to modify the UI viewport collection.
    private void PresentViewport(RuntimeViewportSession viewport)
    {
        try { viewport.PresentLatest(); }
        catch (Exception error) { ReportPreviewFailure(error.Message); }
    }

    /// @brief Retires engine resources on their worker before disposing UI-side viewport state.
    public async ValueTask DisposeAsync()
    {
        if (_disposed)
        {
            return;
        }
        _disposed = true;
        _presentationEnabled = false;
        if (_worldChangeTask is { IsCompleted: false } replacement)
        {
            try { await replacement; }
            catch (Exception error) { Debug.WriteLine($"[Fyuu] World replacement retired during shutdown: {error}"); }
        }
        if (_serializationTask is { } serialization)
        {
            try { await serialization; }
            catch (Exception error) { Debug.WriteLine($"[Fyuu] World serialization retired during shutdown: {error}"); }
        }
        await RetirePresentedFramesAsync();
        await _worker.InvokeAsync(() => {
            ReleasePreview(true);
            QuitEngine();
        });
        DetachViewports(true);
        await Task.Run(_worker.Dispose);
    }

    /// @brief Releases Studio's process reference after all preview hosts have stopped.
    private void QuitEngine()
    {
        if (!_engineAcquired)
        {
            return;
        }
        if (_renderer != 0)
        {
            NativeCall.Check(error => NativeMethods.Fyuu_RendererDestroy(_renderer, error));
            _renderer = 0;
        }
        NativeCall.Check(error => NativeMethods.Fyuu_DestroyRuntime(_runtime, error));
        _runtime = 0;
        _engineAcquired = false;
        _initializationFailed = false;
        _nativeBackend = FyuuRenderBackend.Default;
    }

    /// @brief Releases preview state on the Studio worker before reusing or replacing its Renderer.
    private void ReleasePreview(bool disposeViewports)
    {
        _paused = true;

        foreach (var viewport in _nativeViewports) viewport.ReleaseNative();
        ClearAnimations();
        _world.Destroy();
        if (disposeViewports) { _nativeViewports.Clear(); }
        else { _nativeViewports.RemoveAll(Viewport => Viewport.IsDisposed); }
        _previewReady = false;
    }

    /// @brief Detaches Avalonia-owned presentation state on the UI thread after native retirement.
    private void DetachViewports(bool disposeViewports)
    {
        foreach (var viewport in _viewports.ToArray())
        {
            if (disposeViewports) viewport.Dispose();
            else viewport.DetachRuntime();
        }
        if (disposeViewports) _viewports.Clear();
    }
}
