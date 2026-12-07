using System.Collections.ObjectModel;
using System.Windows.Input;
using FyuuStudio.Project;

using FyuuStudio.Runtime;
using FyuuStudio.Services;

namespace FyuuStudio.ViewModels;

/// @brief Edits self-contained Worlds through the shared Studio host.
internal sealed partial class EditorViewModel : ObservableObject
{
    /// <summary>Degrees per radian; camera fields are edited in degrees and stored as radians.</summary>
    private const float DegreesPerRadian = 180.0f / MathF.PI;

    private readonly IProjectDialogService? _dialogs;

    private RenderBackendOption _selectedRenderBackend;
    private string _status = "Create or open a world to start editing.";
    private string? _previewWorld;
    private bool _busy;
    private bool _showWorldAxes = true;
    private bool _switchingBackend;
    private string _backendSwitchMessage = string.Empty;
    private WorldDocument? _world;
    private WorldItemInfo? _selectedWorldItem;
    private object? _selectedTreeNode;
    /// @brief Backend requests validated when the native renderer is created.
    public ObservableCollection<RenderBackendOption> RenderBackends { get; } = [];
    public ICommand AddCameraCommand { get; }
    public ICommand AddLightCommand { get; }
    public ICommand RemoveSelectedCommand { get; }
    public ICommand SetActiveCameraCommand { get; }
    public ICommand NewWorldCommand { get; }
    public ICommand WorldPropertiesCommand { get; }
    public ICommand OpenWorldCommand { get; }
    public ICommand SaveWorldCommand { get; }
    public bool CanOperate => !_busy;
    /// @brief Editor-only visibility; changing axes never modifies the saved World.
    public bool ShowWorldAxes { get => _showWorldAxes; set => SetProperty(ref _showWorldAxes, value); }
    public bool IsSwitchingBackend { get => _switchingBackend; private set => SetProperty(ref _switchingBackend, value); }
    public string BackendSwitchMessage { get => _backendSwitchMessage; private set => SetProperty(ref _backendSwitchMessage, value); }
    public string Status { get => _status; private set => SetProperty(ref _status, value); }
    public string? PreviewWorld { get => _previewWorld; private set => SetProperty(ref _previewWorld, value); }
    /// <summary>The document the editor records into; null until a world is open.</summary>
    public WorldDocument? World => _world;
    public string? WorldName => _world is null ? null : Path.GetFileName(_world.FilePath);
    /// <summary>Header text for the world the editor currently records into.</summary>
    public string WorldLabel => _world is null ? "No world open" : Path.GetFileName(_world.FilePath);
    /// <summary>Every item the engine currently holds, in placement order.</summary>
    public ObservableCollection<WorldItemInfo> WorldItems { get; } = [];
    /// <summary>
    /// World contents as one grouped list: a group row per kind, then its items under it.
    /// A single list keeps one selection model, which a real two-list tree would split.
    /// </summary>
    public ObservableCollection<object> WorldNodes { get; } = [];
    /// <summary>List selection; selecting a group leaves the inspected item unchanged.</summary>
    public object? SelectedTreeNode
    {
        get => _selectedTreeNode;
        set
        {
            if (!SetProperty(ref _selectedTreeNode, value)) return;
            if (value is WorldItemNode node) SelectedWorldItem = node.Item;
        }
    }
    public bool HasWorld => _world is not null;
    public bool HasNoWorldItems => WorldItems.Count == 0;
    /// <summary>True when a world is open and nothing has been placed in it yet.</summary>
    public bool HasEmptyWorld => HasWorld && HasNoWorldItems;
    public bool HasWorldSelection => SelectedWorldItem is not null;
    public bool IsObjectSelected => SelectedWorldItem is { Kind: WorldItemKind.PlacedStaticGeometry or WorldItemKind.PlacedDynamicGeometry };
    public bool IsLightSelected => SelectedWorldItem is { Kind: WorldItemKind.Light };
    public bool HasTransformSelection => IsObjectSelected || IsLightSelected;
    public bool IsCameraSelected => SelectedWorldItem is { Kind: WorldItemKind.Camera };
    /// <summary>Whether the current snapshot carries a camera the viewport can render through.</summary>
    public bool HasWorldCamera => WorldItems.Any(item => item.Kind == WorldItemKind.Camera);
    /// <summary>
    /// The inspected item. The engine republishes every description on each snapshot, so
    /// the selection is restored by identity whenever the list is rebuilt.
    /// </summary>
    public WorldItemInfo? SelectedWorldItem
    {
        get => _selectedWorldItem;
        set
        {
            var previousID = _selectedWorldItem?.ID;
            if (!SetProperty(ref _selectedWorldItem, value)) return;
            RaiseSelectionProperties();
            if(previousID!=value?.ID){AnimationSelectionChanged();TerrainSelectionChanged();}
        }
    }
    public RenderBackendOption SelectedRenderBackend
    {
        get => _selectedRenderBackend;
        set {
            if (!CanOperate || !SetProperty(ref _selectedRenderBackend, value)) return;
            /// @brief Validate process backend changes before touching the current World.
            if (_world is not null) Run(SwitchBackendAsync);
        }
    }
    public EditorViewModel(FyuuRenderBackend backend = FyuuRenderBackend.Default, IProjectDialogService? dialogs = null)
    {
        _dialogs = dialogs;
        /// @brief Choices are requests, not promises of device support; initialization reports failures.
        foreach (var choice in Enum.GetValues<FyuuRenderBackend>())
            RenderBackends.Add(new(RenderBackendNames.Name(choice), choice));
        _selectedRenderBackend = RenderBackends.First(option => option.Backend == backend);
        AddCameraCommand = Command(AddCameraAsync);
        AddLightCommand = Command(AddLightAsync);
        RemoveSelectedCommand = Command(RemoveSelectedAsync);
        SetActiveCameraCommand = Command(SetActiveCameraAsync);
        NewWorldCommand = Command(NewWorldAsync);
        WorldPropertiesCommand = Command(EditWorldPropertiesAsync);
        OpenWorldCommand = Command(OpenWorldAsync);
        SaveWorldCommand = Command(SaveWorldAsync);
        InitializeAnimationCommands();
        InitializeTerrainCommands();
    }
    private ICommand Command(Func<Task> action) =>
        new AsyncCommand(() => OperationAsync(action), Error => ReportError(Error.Message));
    /// <summary>Runs one editor operation through the shared busy and error handling.</summary>
    private void Run(Func<Task> action) =>
        new AsyncCommand(() => OperationAsync(action), Error => ReportError(Error.Message)).Execute(null);
    /// @brief Keeps error text in the status bar while displaying its modal notification.
    internal void ReportError(string message) {
        Status = message;
        if (_dialogs is not null) { _ = _dialogs.ShowErrorAsync(message); }
    }
    private async Task OperationAsync(Func<Task> action)
    {
        if (_busy) { return; }
        _busy = true; RaisePropertyChanged(nameof(CanOperate));RaisePropertyChanged(nameof(CanEditAnimationCurve));RaisePropertyChanged(nameof(CanEditAnimationTimeline));
        try { await EndTerrainStrokeAsync(false); await action(); }
        finally { _busy = false; RaisePropertyChanged(nameof(CanOperate));RaisePropertyChanged(nameof(CanEditAnimationCurve));RaisePropertyChanged(nameof(CanEditAnimationTimeline)); }
    }
    /// <summary>
    /// Rebuilds the world item list from the host snapshot and restores the selection by
    /// identity, because every snapshot hands out fresh descriptions of the same items.
    /// </summary>
    /// <param name="select">Identity to select; defaults to the current selection.</param>
    private void RefreshWorld(long? select = null)
    {
        var previous = select ?? SelectedWorldItem?.ID;
        WorldItems.Clear();
        if (StudioApplication.Host is { } host)
            foreach (var item in host.WorldItems) WorldItems.Add(item);
        SelectedWorldItem = previous is { } id ? WorldItems.FirstOrDefault(item => item.ID == id) : null;
        RebuildWorldTree();
        RaisePropertyChanged(nameof(World));
        RaisePropertyChanged(nameof(WorldName));
        RaisePropertyChanged(nameof(WorldLabel));
        RaisePropertyChanged(nameof(HasWorld));
        RaisePropertyChanged(nameof(HasWorldCamera));
        RaisePropertyChanged(nameof(HasNoWorldItems));
        RaisePropertyChanged(nameof(HasEmptyWorld));
        RaiseTransformProperties();
    }
    /// <summary>
    /// Rebuilds the two kind groups of the world tree and re-points the tree selection at the
    /// inspected item, so both lists and the inspector always describe the same thing.
    /// </summary>
    private void RebuildWorldTree()
    {
        WorldNodes.Clear();
        var active = StudioApplication.Host?.ActiveCameraID ?? 0;
        foreach (var group in new[] { (Kind: WorldItemKind.PlacedStaticGeometry, Label: "Static geometry"), (Kind: WorldItemKind.PlacedDynamicGeometry, Label: "Dynamic geometry"),
                                      (Kind: WorldItemKind.Camera, Label: "Cameras"), (Kind: WorldItemKind.Light, Label: "Lights") })
        {
            var items = WorldItems.Where(item => item.Kind == group.Kind).ToArray();
            WorldNodes.Add(new WorldGroupNode(group.Label, items.Length));
            foreach (var item in items)
                WorldNodes.Add(new WorldItemNode(
                    item,
                    item.Name,
                    item.Kind == WorldItemKind.Camera && item.ID == active
                ));
        }
        _selectedTreeNode = SelectedWorldItem is { } selected
            ? WorldNodes.OfType<WorldItemNode>().FirstOrDefault(node => node.Item.ID == selected.ID)
            : null;
        RaisePropertyChanged(nameof(SelectedTreeNode));
    }
    /// <summary>Raised with the transform panel so every field re-reads the selection.</summary>
    private void RaiseTransformProperties()
    {
        RaisePropertyChanged(nameof(PositionX)); RaisePropertyChanged(nameof(PositionY)); RaisePropertyChanged(nameof(PositionZ));
        RaisePropertyChanged(nameof(RotationX)); RaisePropertyChanged(nameof(RotationY)); RaisePropertyChanged(nameof(RotationZ));
        RaisePropertyChanged(nameof(RotationW));
        RaisePropertyChanged(nameof(ScaleX)); RaisePropertyChanged(nameof(ScaleY)); RaisePropertyChanged(nameof(ScaleZ));
        RaisePropertyChanged(nameof(Visible));
        foreach (var property in new[] { nameof(LightType), nameof(LightRed), nameof(LightGreen), nameof(LightBlue),
            nameof(LightIntensity), nameof(LightRange), nameof(InnerAngleDegrees), nameof(OuterAngleDegrees),
            nameof(LightEnabled), nameof(IsLocalLight), nameof(IsSpotLight), nameof(LightIntensityLabel) })
            RaisePropertyChanged(property);
        RaisePropertyChanged(nameof(ProjectionIndex)); RaisePropertyChanged(nameof(FieldOfViewDegrees));
        RaisePropertyChanged(nameof(OrthographicSize)); RaisePropertyChanged(nameof(NearPlane)); RaisePropertyChanged(nameof(FarPlane));
    }
    private void RaiseSelectionProperties()
    {
        RaisePropertyChanged(nameof(HasWorldSelection));
        RaisePropertyChanged(nameof(IsObjectSelected));
        RaisePropertyChanged(nameof(IsCameraSelected));
        RaisePropertyChanged(nameof(IsLightSelected)); RaisePropertyChanged(nameof(HasTransformSelection));
        RaiseTransformProperties();
    }
    /// @brief Creates an empty World at a chosen destination; cancelling leaves the current World unchanged.
    private async Task NewWorldAsync()
    {
        if (StudioApplication.Host is not { } host) throw new InvalidOperationException("The Studio host is not available.");
        if (_dialogs is null) { throw new InvalidOperationException("World creation requires a destination picker."); }
        var path = await _dialogs.SelectWorldSaveLocationAsync(
            Path.GetFileName(_world?.FilePath) ?? "World" + WorldDocument.Extension);
        if (path is null) { return; }
        var environment = await _dialogs.ConfigureWorldAsync();
        if (environment is null) return;
        var document = new WorldDocument(WorldPath(path), environment);
        await host.OpenWorldAsync(SelectedRenderBackend.Backend, environment);
        AdoptWorldDocument(document);
        Status = $"New world {Path.GetFileName(document.FilePath)} on {RenderBackendNames.Name(host.SelectedBackend)}.";
    }
    /// @brief Edits native environment values in place and records only successfully applied changes.
    private async Task EditWorldPropertiesAsync()
    {
        if (_world is not { } world || _dialogs is null || StudioApplication.Host is not { } host) return;
        var environment = await _dialogs.ConfigureWorldAsync(host.WorldEnvironment);
        if (environment is null) return;
        await host.SetWorldEnvironmentAsync(environment);
        world.SetEnvironment(environment);
        Status = "World properties updated.";
    }

    /// <summary>Asks for a world document and opens the world it records.</summary>
    private async Task OpenWorldAsync()
    {
        if (_dialogs is null) { ReportError("World documents cannot be chosen in this window."); return; }
        var path = await _dialogs.SelectWorldAsync();
        if (path is null) return;
        await OpenWorldFromPathAsync(path);
    }
    /// @brief Reads a self-contained native World document.
    /// @param path Existing binary World file.
    internal async Task OpenWorldFromPathAsync(string path)
    {
        if (StudioApplication.Host is not { } host) throw new InvalidOperationException("The Studio host is not available.");
        var bytes = await File.ReadAllBytesAsync(path);
        await host.OpenWorldAsync(SelectedRenderBackend.Backend, data: bytes);
        AdoptWorldDocument(new WorldDocument(path, host.WorldEnvironment));
        Status = $"World {Path.GetFileName(path)} on {RenderBackendNames.Name(host.SelectedBackend)}: {WorldItems.Count} item(s).";
    }
    /// @brief Publishes document identity and selection only after a native World has been opened successfully.
    internal void AdoptWorldDocument(WorldDocument document) {
        if(StudioApplication.Host is not {HasPreview:true}){throw new InvalidOperationException("No native World is ready.");}
        _world=document;PreviewWorld=document.FilePath;RefreshWorld();AnimationSelectionChanged();TerrainSelectionChanged();
    }
    /// @brief Shows a modal progress card before retiring the device; failure always dismisses it.
    private async Task SwitchBackendAsync()
    {
        var previous = StudioApplication.Host?.Backend;
        IsSwitchingBackend = true;
        BackendSwitchMessage = $"Preparing {SelectedRenderBackend.Name}…";
        try {
            await Avalonia.Threading.Dispatcher.UIThread.InvokeAsync(static () => { }, Avalonia.Threading.DispatcherPriority.Background);
            if (StudioApplication.Host is { } host && _world is not null) {
                await host.SwitchBackendAsync(SelectedRenderBackend.Backend);
                RefreshWorld();
                Status = $"World on {RenderBackendNames.Name(host.SelectedBackend)}.";
            }
        }
        catch
        {
            if (previous is { } backend)
            {
                _selectedRenderBackend = RenderBackends.First(option => option.Backend == backend);
                RaisePropertyChanged(nameof(SelectedRenderBackend));
            }
            throw;
        }
        finally { IsSwitchingBackend = false; }
    }

    /// @brief Saves native serialization bytes atomically to the chosen World destination.
    private async Task SaveWorldAsync()
    {
        if (_world is not { } world) { ReportError("Create or open a world before saving."); return; }
        if (_dialogs is null) { ReportError("World documents cannot be saved from this window."); return; }
        var path = await _dialogs.SelectWorldSaveLocationAsync(Path.GetFileName(world.FilePath));
        if (path is null) return;
        var destination = WorldPath(path);
        var host = StudioApplication.Host ?? throw new InvalidOperationException("Studio host is unavailable.");
        await host.SaveWorldAsync(destination);
        _world = new WorldDocument(destination, host.WorldEnvironment);
        RefreshWorld();
        Status = $"Saved world to {destination}.";
    }
    /// <summary>Confirms camera settings before creating a camera.</summary>
    /// @brief Confirms light settings before creating a native placement.
    private async Task AddLightAsync()
    {
        if (_world is null) { ReportError("Create or open a world before adding a light."); return; }
        var settings = _dialogs is null ? null : await _dialogs.ConfigureLightAsync($"Light {WorldItems.Count(item => item.Kind == WorldItemKind.Light) + 1}");
        if (settings is null) return;
        settings.Validate();
        var placed = await StudioApplication.Host!.AddLightAsync(settings.Name, settings.Position, settings.Rotation, settings.Light);
        RefreshWorld(placed.ID);
        Status = $"{placed.Name} placed.";
    }
    private async Task AddCameraAsync()
    {
        if (StudioApplication.Host is not { } host) throw new InvalidOperationException("The Studio host is not available.");
        if (_world is null) { ReportError("Create or open a world before adding a camera."); return; }
        var settings = _dialogs is null ? null : await _dialogs.ConfigurePlacementAsync(true, $"Camera {CameraCount() + 1}");
        if (settings is null) return;
        var camera = await host.AddCameraAsync(settings.Name, settings.Position, settings.Rotation,
            settings.Projection, (float)settings.FieldOfView * MathF.PI / 180,
            (float)settings.OrthographicSize, (float)settings.NearPlane, (float)settings.FarPlane);
        RefreshWorld(camera.ID);
        Status = $"{camera.Name} is placed; the viewport renders through it.";
    }
    private Task RemoveSelectedAsync()
    {
        if (StudioApplication.Host is not { } host || SelectedWorldItem is not { } item) return Task.CompletedTask;
        host.RemoveWorldItem(item.ID);
        RefreshWorld();
        Status = $"Removed {item.Name}.";
        return Task.CompletedTask;
    }
    private Task SetActiveCameraAsync()
    {
        if (StudioApplication.Host is not { } host || SelectedWorldItem is not { Kind: WorldItemKind.Camera } camera)
            return Task.CompletedTask;
        host.SetActiveCamera(camera.ID);
        RefreshWorld(camera.ID);
        Status = $"{camera.Name} is now the active camera.";
        return Task.CompletedTask;
    }
    private int CameraCount() => WorldItems.Count(item => item.Kind == WorldItemKind.Camera);
    /// <summary>Appends the world extension when the picker returned a bare name.</summary>
    /// <param name="path">Path chosen in a save dialog.</param>
    private static string WorldPath(string path)
    {
        var full = Path.GetFullPath(path);
        return full.EndsWith(WorldDocument.Extension, StringComparison.OrdinalIgnoreCase)
            ? full
            : full + WorldDocument.Extension;
    }
    /// <summary>True when one world item is selected; reports its session identity.</summary>
    /// <param name="id">Session identity of the selection, zero when there is none.</param>
    private bool RequireSelection(out long id) => RequireSelection(out id, out _);
    /// <summary>True when one world item is selected; reports its identity and description.</summary>
    /// <param name="id">Session identity of the selection, zero when there is none.</param>
    /// <param name="item">Description of the selection; null when there is none.</param>
    private bool RequireSelection(out long id, out WorldItemInfo item)
    {
        id = 0; item = null!;
        if (StudioApplication.Host is null || SelectedWorldItem is not { } selected) return false;
        id = selected.ID; item = selected;
        return true;
    }
    /// @brief Applies only valid immutable emission settings and keeps failed edits out of the saved snapshot.
    private void EditLight(LightSettings light)
    {
        if (SelectedWorldItem is not { Kind: WorldItemKind.Light } item || _busy || item.Light == light) return;
        try { light.Validate(); StudioApplication.Host!.SetItemLight(item.ID, light); RefreshWorld(); }
        catch (Exception failure) { ReportError(failure.Message); RaiseTransformProperties(); }
    }
    private LightSettings SelectedLight => SelectedWorldItem?.Light ?? new();
    public int LightType { get => SelectedLight.Type; set => EditLight(SelectedLight with { Type = value }); }
    public float LightRed { get => SelectedLight.Red; set => EditLight(SelectedLight with { Red = value }); }
    public float LightGreen { get => SelectedLight.Green; set => EditLight(SelectedLight with { Green = value }); }
    public float LightBlue { get => SelectedLight.Blue; set => EditLight(SelectedLight with { Blue = value }); }
    public float LightIntensity { get => SelectedLight.Intensity; set => EditLight(SelectedLight with { Intensity = value }); }
    public float LightRange { get => SelectedLight.Range; set => EditLight(SelectedLight with { Range = value }); }
    public float InnerAngleDegrees { get => SelectedLight.InnerAngle * DegreesPerRadian; set => EditLight(SelectedLight with { InnerAngle = value / DegreesPerRadian }); }
    public float OuterAngleDegrees { get => SelectedLight.OuterAngle * DegreesPerRadian; set => EditLight(SelectedLight with { OuterAngle = value / DegreesPerRadian }); }
    public bool LightEnabled { get => SelectedLight.Enabled; set => EditLight(SelectedLight with { Enabled = value }); }
    public bool IsLocalLight => IsLightSelected && LightType != 0;
    public bool IsSpotLight => IsLightSelected && LightType == 2;
    public string LightIntensityLabel => LightType == 0 ? "Illuminance · lux" : "Intensity · candela";

    private void EditPosition(float x, float y, float z)
    {
        if (!RequireSelection(out var id)) return;
        if (!IsFinite(x, y, z)) { ReportError("Every position component must be a finite number."); return; }
        try { StudioApplication.Host!.SetItemPosition(id, x, y, z); RefreshWorld(); }
        catch (Exception failure) { ReportError(failure.Message); RaiseTransformProperties(); }
    }
    /// @brief The worker validates and normalizes all item kinds before committing their snapshots.
    private void EditRotation(float x, float y, float z, float w)
    {
        if (!RequireSelection(out var id)) return;
        try { StudioApplication.Host!.SetItemRotation(id, x, y, z, w); RefreshWorld(); }
        catch (Exception failure) { ReportError(failure.Message); RaiseTransformProperties(); }
    }
    private void EditScale(float x, float y, float z)
    {
        if (!RequireSelection(out var id, out var item)) return;
        /** @brief Applies scale only to geometry placements. */
        if (item.Kind is not (WorldItemKind.PlacedStaticGeometry or WorldItemKind.PlacedDynamicGeometry)) { return; }
        if (!IsFinite(x, y, z)) { ReportError("Every scale component must be a finite number."); return; }
        try { StudioApplication.Host!.SetItemScale(id, x, y, z); RefreshWorld(); }
        catch (Exception failure) { ReportError(failure.Message); RaiseTransformProperties(); }
    }
    private void EditVisible(bool visible)
    {
        if (!RequireSelection(out var id, out var item)) return;
        if (item.Kind is not (WorldItemKind.PlacedStaticGeometry or WorldItemKind.PlacedDynamicGeometry)) { return; }
        try { StudioApplication.Host!.SetItemVisible(id, visible); RefreshWorld(); }
        catch (Exception failure) { ReportError(failure.Message); RaiseTransformProperties(); }
    }
    private void EditProjection(int projection, float fieldOfView, float orthographicSize, float nearPlane, float farPlane)
    {
        if (!RequireSelection(out var id, out var item)) return;
        if (item.Kind != WorldItemKind.Camera) return;
        if (projection is not (0 or 1)) { ReportError("Projection must be perspective (0) or orthographic (1)."); return; }
        if (!IsFinite(fieldOfView) || fieldOfView <= 0.0f || fieldOfView >= MathF.PI)
        { ReportError("The field of view must be more than 0 and less than 180 degrees."); return; }
        if (!IsFinite(orthographicSize) || orthographicSize <= 0.0f)
        { ReportError("The orthographic size must be a positive number."); return; }
        if (!IsFinite(nearPlane) || nearPlane <= 0.0f)
        { ReportError("The near plane must be a positive number."); return; }
        if (!IsFinite(farPlane) || farPlane <= nearPlane)
        { ReportError("The far plane must be greater than the near plane."); return; }
        try { StudioApplication.Host!.SetItemProjection(id, projection, fieldOfView, orthographicSize, nearPlane, farPlane); RefreshWorld(); }
        catch (Exception failure) { ReportError(failure.Message); RaiseTransformProperties(); }
    }
    private static bool IsFinite(float value) => float.IsFinite(value);
    private static bool IsFinite(float x, float y, float z)
        => float.IsFinite(x) && float.IsFinite(y) && float.IsFinite(z);
    private static bool IsFinite(float x, float y, float z, float w)
        => IsFinite(x, y, z) && float.IsFinite(w);
    private static float Component(float[]? values, int index)
        => values is not null && index < values.Length ? values[index] : 0.0f;
    public float PositionX
    {
        get => Component(SelectedWorldItem?.Position, 0);
        set => EditPosition(value, PositionY, PositionZ);
    }
    public float PositionY
    {
        get => Component(SelectedWorldItem?.Position, 1);
        set => EditPosition(PositionX, value, PositionZ);
    }
    public float PositionZ
    {
        get => Component(SelectedWorldItem?.Position, 2);
        set => EditPosition(PositionX, PositionY, value);
    }
    public float RotationX
    {
        get => Component(SelectedWorldItem?.Rotation, 0);
        set => EditRotation(value, RotationY, RotationZ, RotationW);
    }
    public float RotationY
    {
        get => Component(SelectedWorldItem?.Rotation, 1);
        set => EditRotation(RotationX, value, RotationZ, RotationW);
    }
    public float RotationZ
    {
        get => Component(SelectedWorldItem?.Rotation, 2);
        set => EditRotation(RotationX, RotationY, value, RotationW);
    }
    public float RotationW
    {
        get => Component(SelectedWorldItem?.Rotation, 3);
        set => EditRotation(RotationX, RotationY, RotationZ, value);
    }
    public float ScaleX
    {
        get => Component(SelectedWorldItem?.Scale, 0);
        set => EditScale(value, ScaleY, ScaleZ);
    }
    public float ScaleY
    {
        get => Component(SelectedWorldItem?.Scale, 1);
        set => EditScale(ScaleX, value, ScaleZ);
    }
    public float ScaleZ
    {
        get => Component(SelectedWorldItem?.Scale, 2);
        set => EditScale(ScaleX, ScaleY, value);
    }
    public bool Visible
    {
        get => SelectedWorldItem is { Visible: true };
        set => EditVisible(value);
    }
    /// <summary>Camera projection model: zero is perspective, one is orthographic.</summary>
    public int ProjectionIndex
    {
        get => SelectedWorldItem?.Projection ?? 0;
        set => EditProjection(value, SelectedWorldItem?.FieldOfView ?? WorldSession.DefaultFieldOfView,
            OrthographicSize, NearPlane, FarPlane);
    }
    /// <summary>Perspective vertical field of view in degrees, stored as radians.</summary>
    public float FieldOfViewDegrees
    {
        get => (SelectedWorldItem?.FieldOfView ?? WorldSession.DefaultFieldOfView) * DegreesPerRadian;
        set => EditProjection(ProjectionIndex, value / DegreesPerRadian, OrthographicSize, NearPlane, FarPlane);
    }
    public float OrthographicSize
    {
        get => SelectedWorldItem?.OrthographicSize ?? 10.0f;
        set => EditProjection(ProjectionIndex, SelectedWorldItem?.FieldOfView ?? WorldSession.DefaultFieldOfView,
            value, NearPlane, FarPlane);
    }
    public float NearPlane
    {
        get => SelectedWorldItem?.NearPlane ?? 0.1f;
        set => EditProjection(ProjectionIndex, SelectedWorldItem?.FieldOfView ?? WorldSession.DefaultFieldOfView,
            OrthographicSize, value, FarPlane);
    }
    public float FarPlane
    {
        get => SelectedWorldItem?.FarPlane ?? 1000.0f;
        set => EditProjection(ProjectionIndex, SelectedWorldItem?.FieldOfView ?? WorldSession.DefaultFieldOfView,
            OrthographicSize, NearPlane, value);
    }
}
internal sealed record RenderBackendOption(string Name, FyuuRenderBackend Backend);

/// <summary>Kind group row of the world list; not selectable as an item.</summary>
/// <param name="Name">Group label.</param>
/// <param name="Count">Number of items in the group.</param>
internal sealed record WorldGroupNode(string Name, int Count);

/// <summary>One placed item row of the world list.</summary>
/// <param name="Item">Immutable description the inspector edits.</param>
/// <param name="Name">Displayed label.</param>
/// <param name="IsActive">True for the camera the viewports currently render through.</param>
internal sealed record WorldItemNode(WorldItemInfo Item, string Name, bool IsActive)
{
    /// @brief Identifies camera-specific list actions.
    public bool IsCamera => Item.Kind == WorldItemKind.Camera;
    /// @brief Names the removal action for the listed object.
    public string RemoveLabel => IsCamera ? "Delete camera" : "Remove from world";
}
