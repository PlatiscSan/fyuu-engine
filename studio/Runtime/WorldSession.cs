using FyuuStudio.Project;

namespace FyuuStudio.Runtime;

/// <summary>Kind of one item placed in an engine World.</summary>
internal enum WorldItemKind
{
    /// @brief A placed static geometry with a transform.
    PlacedStaticGeometry,
    /// @brief A dynamic placement retaining its native update capabilities.
    PlacedDynamicGeometry,
    /// <summary>A placed camera with a pose and a projection.</summary>
    Camera,
    /// @brief A Runtime-owned placed light.
    Light
}

/// <summary>
/// Immutable description of one placed world item. The editor UI reads only these values,
/// so no native handle ever leaves the Runtime worker.
/// </summary>
/// <param name="ID">Session-local identity, stable while the item stays placed.</param>
/// <param name="Kind">Whether the item is a renderable object or a camera.</param>
/// <param name="Name">Editor-facing label.</param>
/// <param name="Position">Homogeneous world position (x, y, z, 1).</param>
/// <param name="Rotation">Unit quaternion ordered (x, y, z, w).</param>
/// <param name="Scale">Local-axis scale factors.</param>
/// <param name="Visible">Whether a renderable object participates in rendering.</param>
/// <param name="Projection">Camera projection model; zero is perspective.</param>
/// <param name="FieldOfView">Perspective vertical field of view in radians.</param>
/// <param name="OrthographicSize">Orthographic vertical extent.</param>
/// <param name="NearPlane">Positive near clipping distance.</param>
/// <param name="FarPlane">Far clipping distance.</param>
internal sealed record WorldItemInfo(
    long ID,
    WorldItemKind Kind,
    string Name,
    float[] Position,
    float[] Rotation,
    float[] Scale,
    bool Visible,
    int Projection,
    float FieldOfView,
    float OrthographicSize,
    float NearPlane,
    float FarPlane,
    LightSettings? Light = null,
    SourceAxisConvention SourceAxes = SourceAxisConvention.ZUp,
    bool IsTerrain = false
);

/// <summary>
/// Owns one engine World and everything placed in it. Every native call runs on the Runtime
/// worker; <see cref="Snapshot"/> returns copies that any thread may read.
/// </summary>
internal sealed partial class WorldSession
{
    /// <summary>Mutable worker-only record for one placed item.</summary>
    private sealed class Entry
    {
        public long ID;
        public WorldItemKind Kind;
        public nint Handle;
        public List<nint> Parts = [];
        public string Name = string.Empty;
        public float[] Position = DefaultPosition();
        public float[] Rotation = DefaultRotation();
        public float[] Scale = DefaultScale();
        public bool Visible = true;
        public int Projection;
        public float FieldOfView = DefaultFieldOfView;
        public float OrthographicSize = 10.0f;
        public float NearPlane = 0.1f;
        public float FarPlane = 1000.0f;
        public LightSettings? Light;
        public SourceAxisConvention SourceAxes = SourceAxisConvention.ZUp;
        public TerrainSource? Terrain;
        public Dictionary<System.Numerics.Vector2,nint>? TerrainChunks;
        public NativeTerrainMaterial? TerrainMaterial;
        public System.Numerics.Vector2? TerrainCenter;
        /// @brief Enumerates the actual owned parts without keeping a duplicate handle list for streamed chunks.
        public IEnumerable<nint> PlacementParts=>TerrainChunks is { } chunks?chunks.Values:Parts;
    }

    /// <summary>Default perspective vertical field of view in radians.</summary>
    internal const float DefaultFieldOfView = 1.0471976f;
    /// @brief Default horizontal camera distance from the origin, facing XY heading 225 degrees with Z up.
    internal const float DefaultCameraDistance = 5.0f;

    private readonly List<Entry> _entries = [];
    private nint _world;
    private long _nextID = 1;
    private long _activeCamera;

    /// <summary>Worker-only World handle; zero when no world exists.</summary>
    internal nint Handle => _world;

    /// <summary>Worker-only handle of the camera every viewport renders through.</summary>
    internal nint ActiveCameraHandle
    {
        get
        {
            var entry = FindEntry(_activeCamera);
            return entry is { Kind: WorldItemKind.Camera } ? entry.Handle : nint.Zero;
        }
    }

    /// <summary>Session-local identity of the camera used for rendering.</summary>
    internal long ActiveCameraID => _activeCamera;

    /// @brief Resolves the World-assigned ID instead of using Studio's document item ID for rendering.
    internal ulong ActiveNativeCameraID {
        get {
            var handle = ActiveCameraHandle;
            if (handle == 0) { return 0; }
            ulong id = 0;
            NativeCall.Check(error => NativeMethods.Fyuu_PlacedCameraGetID(handle, out id, error));
            return id;
        }
    }
    /// @brief Applies worker-owned navigation to the actual selected World camera.
    internal unsafe void ApplyActiveCamera(FyuuCamera camera) {
        var entry = Require(_activeCamera);
        SetPosition(entry.ID, camera.Position[0], camera.Position[1], camera.Position[2]);
        SetRotation(entry.ID, camera.Rotation[0], camera.Rotation[1], camera.Rotation[2], camera.Rotation[3]);
        SetProjection(entry.ID, camera.Projection, camera.VerticalFieldOfView, camera.OrthographicVerticalSize, camera.NearPlane, camera.FarPlane);
    }
    /// @brief Copies explicit model-space test geometry through the current native placement ABI.
    internal unsafe void AddGeometry(string name, float[] positions, float[] colors) {
        if (positions.Length % 3 != 0 || colors.Length != positions.Length / 3 * 4) { throw new ArgumentException("Geometry stream sizes differ"); }
        var entry = new Entry { ID = _nextID++, Kind = WorldItemKind.PlacedStaticGeometry, Name = name };
        fixed (float* vertices = positions, tint = colors) {
            var color = new FyuuGeometryColors { Type = FyuuConfigurationType.GeometryColors, Colors = tint };
            var geometry = new FyuuGeometry { Positions = vertices, VertexCount = (nuint)(positions.Length / 3), Next = (nint)(&color) };
            var transform = new FyuuTransform();
            transform.Rotation[3] = 1;
            transform.Scale[0] = 1; transform.Scale[1] = 1; transform.Scale[2] = 1;
            var configured = transform;
            NativeCall.Check(error => NativeMethods.Fyuu_WorldPlaceStaticGeometry(_world, in geometry, in configured, out entry.Handle, error));
        }
        _entries.Add(entry);
    }

    /// <summary>Copies the active camera into a value without allocating UI snapshot arrays.</summary>
    internal unsafe bool TryGetActiveCamera(out FyuuCamera camera)
    {
        camera = default;
        var entry = FindEntry(_activeCamera);
        if (entry is null) return false;
        camera.Projection = entry.Projection;
        camera.VerticalFieldOfView = entry.FieldOfView;
        camera.OrthographicVerticalSize = entry.OrthographicSize;
        camera.NearPlane = entry.NearPlane;
        camera.FarPlane = entry.FarPlane;
        for (var index = 0; index < 3; ++index) camera.Position[index] = entry.Position[index];
        for (var index = 0; index < 4; ++index) camera.Rotation[index] = entry.Rotation[index];
        return true;
    }

    /// <summary>Worker-only check used to keep native calls off an absent world.</summary>
    internal bool IsOpen => _world != 0;

    /// @brief Reads the actual native creation parameters on the Runtime worker.
    internal unsafe WorldEnvironment GetEnvironment()
    {
        var values = stackalloc float[6];
        var gravity = (nint)values;
        NativeCall.Check(error => NativeMethods.Fyuu_WorldGetGravity(_world, gravity, error));
        FyuuEnvironment native=default;
        NativeCall.Check(Error=>NativeMethods.Fyuu_WorldGetEnvironment(_world,out native,Error));
        float chunkSize=0;NativeCall.Check(Error=>NativeMethods.Fyuu_WorldGetChunkSize(_world,out chunkSize,Error));
        var snapshot=native;
        if (snapshot.Kind == 0)
        {
            return new(values[0],values[1],values[2],snapshot.SkyRadiance[0],snapshot.SkyRadiance[1],snapshot.SkyRadiance[2],chunkSize,
                snapshot.GroundRadiance[0],snapshot.GroundRadiance[1],snapshot.GroundRadiance[2]);
        }
        if (snapshot.Kind != 1) { throw new InvalidDataException("Unknown World environment kind."); }
        var pixels=new byte[checked((int)snapshot.PixelSize)];
        System.Runtime.InteropServices.Marshal.Copy(snapshot.Pixels,pixels,0,pixels.Length);
        return new(values[0],values[1],values[2],ChunkSize:chunkSize,
            Image:new(snapshot.Width,snapshot.Height,snapshot.Format,pixels,snapshot.MipLevels,snapshot.Intensity,snapshot.Rotation));
    }

    /// @brief Applies validated environment changes in place without invalidating any placement handles.
    internal unsafe void SetEnvironment(WorldEnvironment environment)
    {
        environment.Validate();
        if(environment.ChunkSize!=GetEnvironment().ChunkSize){throw new InvalidOperationException("World chunk size cannot change after creation.");}
        var values = stackalloc float[6] { environment.GravityX, environment.GravityY, environment.GravityZ,
            environment.Red, environment.Green, environment.Blue };
        var gravity = (nint)values;
        NativeCall.Check(error => NativeMethods.Fyuu_WorldSetGravity(_world, gravity, error));
        fixed(byte* pixels=environment.Image?.Pixels)
        {
            var native=NativeEnvironment(environment,(nint)pixels);
            NativeCall.Check(Error=>NativeMethods.Fyuu_WorldSetEnvironment(_world,in native,Error));
        }
    }

    /// @brief Converts the selected environment while its caller keeps image bytes pinned until native copying finishes.
    private static unsafe FyuuEnvironment NativeEnvironment(WorldEnvironment environment,nint pixels)
    {
        FyuuEnvironment native=default;
        if(environment.Image is { } image)
        {
            native.Kind=1; native.Width=image.Width; native.Height=image.Height; native.Format=image.Format;
            native.Pixels=pixels; native.PixelSize=(nuint)image.Pixels.Length; native.MipLevels=image.MipLevels; native.Intensity=image.Intensity; native.Rotation=image.Rotation;
        }
        else
        {
            native.SkyRadiance[0]=environment.Red; native.SkyRadiance[1]=environment.Green; native.SkyRadiance[2]=environment.Blue;
            native.GroundRadiance[0]=environment.GroundRed; native.GroundRadiance[1]=environment.GroundGreen; native.GroundRadiance[2]=environment.GroundBlue;
        }
        return native;
    }

    internal static float[] DefaultPosition() => [0.0f, 0.0f, 0.0f, 1.0f];

    internal static float[] DefaultRotation() => [0.0f, 0.0f, 0.0f, 1.0f];

    /// @brief Uses the same 225-degree camera heading as placement and framing.
    private static float[] CameraRotation()
    {
        var q = RotationInput.InitialRotation(true);
        return [q.X, q.Y, q.Z, q.W];
    }

    internal static float[] DefaultScale() => [1.0f, 1.0f, 1.0f];

    /// <summary>Creates an empty engine World and forgets every previous item.</summary>
        /// <exception cref="NativeApiException">The engine rejected world creation.</exception>
    internal unsafe void Create(WorldEnvironment? environment = null)
    {
        environment ??= new();
        environment.Validate();
        Destroy();
        fixed(byte* pixels=environment.Image?.Pixels) {
            var descriptor=CreateWorldDescriptor(environment,(nint)pixels);
            NativeCall.Check(error => NativeMethods.Fyuu_WorldCreate(in descriptor, out _world, error));
        }
    }

    /// @brief Restores native payloads and takes their placement owners without consulting asset files.
    internal unsafe void Load(byte[] bytes,bool readEditorData=true)
    {
        nint handle=0;
        NativeCall.Check(Error=>{fixed(byte* data=bytes){return NativeMethods.Fyuu_WorldDeserialize(data,(nuint)bytes.Length,(byte)(readEditorData?1:0),out handle,Error);}});
        var candidate=new WorldSession{_world=handle};
        try {
            candidate.ReadLoadedPlacements();
            if(readEditorData){candidate.RestoreEditorSource();}
            _entries.EnsureCapacity(candidate._entries.Count);
            Destroy();
            _world=candidate._world;candidate._world=0;
            _entries.AddRange(candidate._entries);candidate._entries.Clear();
            _nextID=candidate._nextID;_activeCamera=candidate._activeCamera;
            _editorSource=candidate._editorSource;candidate._editorSource=null;
        } finally {candidate.Destroy();}
    }
    /// @brief Takes every typed native placement into one candidate owner before editor references are validated.
    private unsafe void ReadLoadedPlacements() {
            while (true) {
                FyuuLoadedPlacement loaded = default;
                NativeCall.Check(Error => NativeMethods.Fyuu_WorldTakeLoadedPlacement(_world, out loaded, Error));
                if (loaded.Kind == 0) { break; }
                var entry = new Entry { ID = _nextID++, SourceAxes = SourceAxisConvention.ZUp,
                    Kind = loaded.Kind switch { 1 => WorldItemKind.PlacedStaticGeometry, 2 => WorldItemKind.PlacedDynamicGeometry, 3 => WorldItemKind.Camera, 4 => WorldItemKind.Light, _ => throw new InvalidDataException("Unknown native placement kind") },
                    Handle = loaded.Kind switch { 1 => loaded.Object, 2 => loaded.DynamicObject, 3 => loaded.Camera, _ => loaded.Light },
                    Visible = loaded.Visible != 0 };
                _entries.Add(entry);
                entry.Name = $"{entry.Kind} {entry.ID}";
                var transform = loaded.Transform;
                for (var axis = 0; axis < 3; ++axis) { entry.Position[axis] = transform.Position[axis]; entry.Scale[axis] = transform.Scale[axis]; }
                for (var axis = 0; axis < 4; ++axis) { entry.Rotation[axis] = transform.Rotation[axis]; }
                if (entry.Kind == WorldItemKind.Camera) {
                    entry.Projection = loaded.CameraData.Projection;
                    entry.FieldOfView = loaded.CameraData.VerticalFieldOfView;
                    entry.OrthographicSize = loaded.CameraData.OrthographicVerticalSize;
                    entry.NearPlane = loaded.CameraData.NearPlane; entry.FarPlane = loaded.CameraData.FarPlane;
                    if (loaded.Active != 0 || _activeCamera == 0) { _activeCamera = entry.ID; }
                } else if (entry.Kind == WorldItemKind.Light) {
                    var light = loaded.LightData;
                    entry.Light = new((int)light.Type, light.Color[0], light.Color[1], light.Color[2], light.Intensity, light.Range, light.InnerAngle, light.OuterAngle, loaded.Visible != 0);
                }
            }

    }

    /// @brief Recreates dynamic creation geometry before changing devices while retaining editor grouping and placement handles.
    internal void RestoreInitialDynamicGeometry()
    {
        foreach (var entry in _entries.Where(Item => Item.Kind == WorldItemKind.PlacedDynamicGeometry)) {
            NativeCall.Check(Error => NativeMethods.Fyuu_PlacedDynamicGeometryRestoreInitialGeometry(entry.Handle, Error));
            foreach (var part in entry.PlacementParts) {
                NativeCall.Check(Error => NativeMethods.Fyuu_PlacedDynamicGeometryRestoreInitialGeometry(part, Error));
            }
            if(entry.Terrain is not null){UploadTerrainChunks(entry,entry.TerrainChunks!.Keys);}
        }
    }

    /// @brief Converts environment values into the native fixed-buffer layout without capturing its address.
    private static unsafe FyuuWorldDescriptor CreateWorldDescriptor(WorldEnvironment environment,nint pixels)
    {
        var descriptor = new FyuuWorldDescriptor{ChunkSize=environment.ChunkSize};
        descriptor.Gravity[0] = environment.GravityX;
        descriptor.Gravity[1] = environment.GravityY;
        descriptor.Gravity[2] = environment.GravityZ;
        descriptor.Environment = NativeEnvironment(environment, pixels);
        return descriptor;
    }

    /// <summary>Removes every item and releases the World; safe when no world exists.</summary>
    internal void Destroy()
    {
        _editorSource=null;
        foreach (var entry in _entries)
        {
            if (entry.Handle == 0) continue;
            var handle = entry.Handle;
            foreach (var part in entry.PlacementParts) {
                if (entry.Kind == WorldItemKind.PlacedDynamicGeometry) { NativeMethods.Fyuu_WorldRemoveDynamicGeometry(part, 0); }
                else { NativeMethods.Fyuu_WorldRemoveStaticGeometry(part, 0); }
            }
            _ = entry.Kind switch {
                WorldItemKind.Camera => NativeMethods.Fyuu_WorldRemoveCamera(handle, 0),
                WorldItemKind.Light => NativeMethods.Fyuu_WorldRemoveLight(handle, 0),
                WorldItemKind.PlacedDynamicGeometry => NativeMethods.Fyuu_WorldRemoveDynamicGeometry(handle, 0),
                _ => NativeMethods.Fyuu_WorldRemoveStaticGeometry(handle, 0)
            };
            entry.TerrainMaterial?.Dispose();
            entry.Handle = 0;
        }
        _entries.Clear();
        _activeCamera = 0;
        _nextID = 1;
        if (_world != 0)
        {
            // Clear drops anything the session no longer tracks before the world itself goes.
            NativeMethods.Fyuu_WorldClear(_world, 0);
            NativeMethods.Fyuu_WorldDestroy(_world, 0);
            _world = 0;
        }
    }

    /// <summary>Places a camera and makes it the camera every viewport renders through.</summary>
    /// <param name="name">Editor-facing label.</param>
    /// <param name="position">Homogeneous position (x, y, z, 1); defaults to behind the origin.</param>
    /// <param name="rotation">Unit quaternion (x, y, z, w); defaults to identity.</param>
    internal WorldItemInfo AddCamera(
        string name,
        float[]? position = null,
        float[]? rotation = null,
        int projection = 0,
        float fieldOfView = DefaultFieldOfView,
        float orthographicSize = 10,
        float nearPlane = 0.1f,
        float farPlane = 1000
    )
    {
        var entry = new Entry
        {
            ID = _nextID++,
            Kind = WorldItemKind.Camera,
            Name = name,
            Position = position is null ? RotationInput.CameraPosition(new(0,0,1.6f), DefaultCameraDistance) : [.. position],
            Rotation = rotation is null ? CameraRotation() : RotationInput.Components(rotation),
            Projection = projection,
            FieldOfView = fieldOfView,
            OrthographicSize = orthographicSize,
            NearPlane = nearPlane,
            FarPlane = farPlane
        };
        NativeCall.Check(error => NativeMethods.Fyuu_WorldPlaceCamera(_world, out entry.Handle, error));
        ApplyCameraPose(entry);
        ApplyCameraProjection(entry);
        _entries.Add(entry);
        NativeCall.Check(error => NativeMethods.Fyuu_PlacedCameraActivate(entry.Handle, error));
        if (_activeCamera == 0) { _activeCamera = entry.ID; }
        return Describe(entry);
    }

    /// <summary>Removes one item; the handle is released without waiting for GPU work.</summary>
    /// <param name="id">Session-local identity returned when the item was placed.</param>
    /// <returns>True when an item was removed.</returns>
    internal bool Remove(long id)
    {
        var entry = FindEntry(id);
        if (entry is null) return false;
        foreach (var part in entry.PlacementParts) { NativeCall.Check(Error => entry.Kind == WorldItemKind.PlacedDynamicGeometry
            ? NativeMethods.Fyuu_WorldRemoveDynamicGeometry(part, Error) : NativeMethods.Fyuu_WorldRemoveStaticGeometry(part, Error)); }
        entry.Parts.Clear();entry.TerrainChunks?.Clear();entry.TerrainMaterial?.Dispose();
        NativeCall.Check(error => entry.Kind switch {
            WorldItemKind.Camera => NativeMethods.Fyuu_WorldRemoveCamera(entry.Handle, error),
            WorldItemKind.Light => NativeMethods.Fyuu_WorldRemoveLight(entry.Handle, error),
            WorldItemKind.PlacedDynamicGeometry => NativeMethods.Fyuu_WorldRemoveDynamicGeometry(entry.Handle, error),
            _ => NativeMethods.Fyuu_WorldRemoveStaticGeometry(entry.Handle, error)
        });
        entry.Handle = 0;
        _entries.Remove(entry);
        if (_activeCamera == id)
            _activeCamera = _entries.Find(candidate => candidate.Kind == WorldItemKind.Camera)?.ID ?? 0;
        return true;
    }

    /// <summary>Makes one placed camera the camera every viewport renders through.</summary>
    /// <param name="id">Session-local identity of a placed camera.</param>
    /// <returns>True when the item exists and is a camera.</returns>
    internal bool SetActiveCamera(long id)
    {
        var entry = _entries.Find(candidate => candidate.ID == id);
        if (entry is null || entry.Kind != WorldItemKind.Camera) return false;
        _activeCamera = id;
        return true;
    }

    /// <summary>Copies a finite homogeneous position (x, y, z, 1) onto one item.</summary>
    /// <param name="id">Session-local identity.</param>
    /// <param name="x">World X position.</param>
    /// <param name="y">World Y position.</param>
    /// <param name="z">World Z position.</param>
    internal unsafe void SetPosition(long id, float x, float y, float z)
    {
        var entry = Require(id);
        var position = stackalloc float[4] { x, y, z, 1 };
        NativeCall.Check(Error => entry.Kind switch
        {
            WorldItemKind.Camera => NativeMethods.Fyuu_PlacedCameraSetPosition(entry.Handle, position, Error),
            WorldItemKind.Light => NativeMethods.Fyuu_PlacedLightSetPosition(entry.Handle, position, Error),
            WorldItemKind.PlacedDynamicGeometry => NativeMethods.Fyuu_PlacedDynamicGeometrySetPosition(entry.Handle, position, Error),
            _ => NativeMethods.Fyuu_PlacedStaticGeometrySetPosition(entry.Handle, position, Error)
        });
        foreach (var part in entry.PlacementParts) { NativeCall.Check(Error => entry.Kind == WorldItemKind.PlacedDynamicGeometry
            ? NativeMethods.Fyuu_PlacedDynamicGeometrySetPosition(part, position, Error) : NativeMethods.Fyuu_PlacedStaticGeometrySetPosition(part, position, Error)); }
        entry.Position[0] = x; entry.Position[1] = y; entry.Position[2] = z; entry.Position[3] = 1;
    }

    /// <summary>Copies a unit quaternion ordered (x, y, z, w) onto one item.</summary>
    /// <param name="id">Session-local identity.</param>
    /// <param name="x">Quaternion X component.</param>
    /// <param name="y">Quaternion Y component.</param>
    /// <param name="z">Quaternion Z component.</param>
    /// <param name="w">Quaternion W component.</param>
    internal unsafe void SetRotation(long id, float x, float y, float z, float w)
    {
        var entry = Require(id);
        var normalized = RotationInput.Normalize(x, y, z, w);
        x = normalized.X; y = normalized.Y; z = normalized.Z; w = normalized.W;
        var native = entry.SourceAxes == SourceAxisConvention.YUp
            ? normalized * new System.Numerics.Quaternion(.5f, .5f, .5f, .5f) : normalized;
        var rotation = stackalloc float[4] { native.X, native.Y, native.Z, native.W };
        NativeCall.Check(Error => entry.Kind switch
        {
            WorldItemKind.Camera => NativeMethods.Fyuu_PlacedCameraSetRotation(entry.Handle, rotation, Error),
            WorldItemKind.Light => NativeMethods.Fyuu_PlacedLightSetRotation(entry.Handle, rotation, Error),
            WorldItemKind.PlacedDynamicGeometry => NativeMethods.Fyuu_PlacedDynamicGeometrySetRotation(entry.Handle, rotation, Error),
            _ => NativeMethods.Fyuu_PlacedStaticGeometrySetRotation(entry.Handle, rotation, Error)
        });
        foreach (var part in entry.PlacementParts) { NativeCall.Check(Error => entry.Kind == WorldItemKind.PlacedDynamicGeometry
            ? NativeMethods.Fyuu_PlacedDynamicGeometrySetRotation(part, rotation, Error) : NativeMethods.Fyuu_PlacedStaticGeometrySetRotation(part, rotation, Error)); }
        entry.Rotation[0] = x; entry.Rotation[1] = y; entry.Rotation[2] = z; entry.Rotation[3] = w;
    }

    /// <summary>Copies finite local-axis scale factors onto a renderable object.</summary>
    /// <param name="id">Session-local identity.</param>
    /// <param name="x">Local X scale.</param>
    /// <param name="y">Local Y scale.</param>
    /// <param name="z">Local Z scale.</param>
    internal void SetScale(long id, float x, float y, float z)
    {
        var entry = Require(id);
        if (entry.Kind is not (WorldItemKind.PlacedStaticGeometry or WorldItemKind.PlacedDynamicGeometry))
            throw new InvalidOperationException("Only a renderable object carries a scale.");
        if(entry.Terrain is not null&&(x<=0||y<=0||z<=0)){throw new ArgumentException("Terrain scale must be positive.");}
        entry.Scale[0] = x; entry.Scale[1] = y; entry.Scale[2] = z;
        unsafe
        {
            var scale = stackalloc float[3];
            for (var axis = 0; axis < 3; ++axis) {
                scale[axis] = entry.Scale[entry.SourceAxes == SourceAxisConvention.YUp ? (axis + 1) % 3 : axis];
            }
            NativeCall.Check(error => entry.Kind == WorldItemKind.PlacedDynamicGeometry ? NativeMethods.Fyuu_PlacedDynamicGeometrySetScale(entry.Handle, scale, error) : NativeMethods.Fyuu_PlacedStaticGeometrySetScale(entry.Handle, scale, error));
            foreach (var part in entry.PlacementParts) { NativeCall.Check(Error => entry.Kind == WorldItemKind.PlacedDynamicGeometry
                ? NativeMethods.Fyuu_PlacedDynamicGeometrySetScale(part, scale, Error) : NativeMethods.Fyuu_PlacedStaticGeometrySetScale(part, scale, Error)); }
        }
    }

    /// <summary>Hides or shows one renderable object without removing it.</summary>
    /// <param name="id">Session-local identity.</param>
    /// <param name="visible">New visibility.</param>
    internal void SetVisible(long id, bool visible)
    {
        var entry = Require(id);
        if (entry.Kind is not (WorldItemKind.PlacedStaticGeometry or WorldItemKind.PlacedDynamicGeometry))
            throw new InvalidOperationException("Only a renderable object carries visibility.");
        entry.Visible = visible;
        NativeCall.Check(error => entry.Kind == WorldItemKind.PlacedDynamicGeometry ? NativeMethods.Fyuu_PlacedDynamicGeometrySetVisible(entry.Handle, visible ? (byte)1 : (byte)0, error) : NativeMethods.Fyuu_PlacedStaticGeometrySetVisible(entry.Handle, visible ? (byte)1 : (byte)0, error));
        foreach (var part in entry.PlacementParts) { NativeCall.Check(Error => entry.Kind == WorldItemKind.PlacedDynamicGeometry
            ? NativeMethods.Fyuu_PlacedDynamicGeometrySetVisible(part, visible ? (byte)1 : (byte)0, Error) : NativeMethods.Fyuu_PlacedStaticGeometrySetVisible(part, visible ? (byte)1 : (byte)0, Error)); }
    }

    /// <summary>Copies projection settings onto one placed camera; pose fields are unchanged.</summary>
    /// <param name="id">Session-local identity.</param>
    /// <param name="projection">Zero selects perspective, one selects orthographic.</param>
    /// <param name="fieldOfView">Perspective vertical field of view in radians.</param>
    /// <param name="orthographicSize">Orthographic vertical extent.</param>
    /// <param name="nearPlane">Positive near clipping distance.</param>
    /// <param name="farPlane">Far clipping distance greater than the near plane.</param>
    internal void SetProjection(
        long id,
        int projection,
        float fieldOfView,
        float orthographicSize,
        float nearPlane,
        float farPlane
    )
    {
        var entry = Require(id);
        if (entry.Kind != WorldItemKind.Camera)
            throw new InvalidOperationException("Only a camera carries a projection.");
        entry.Projection = projection;
        entry.FieldOfView = fieldOfView;
        entry.OrthographicSize = orthographicSize;
        entry.NearPlane = nearPlane;
        entry.FarPlane = farPlane;
        ApplyCameraProjection(entry);
    }

    /// @brief Frames world-space bounds at XY heading 225 degrees, with camera down along negative world Z.
    /// @param id Session-local identity of a placed camera.
    /// @param center World-space center of the framed content.
    /// @param radius Bounding radius of the framed content.
    internal void Frame(long id, System.Numerics.Vector3 center, float radius)
    {
        var entry = Require(id);
        if (entry.Kind != WorldItemKind.Camera)
            throw new InvalidOperationException("Only a camera can frame content.");
        var distance = radius / MathF.Sin(MathF.PI / 6.0f) * 1.4f;
        entry.Position = RotationInput.CameraPosition(center, distance);
        entry.Rotation = CameraRotation();
        entry.NearPlane = MathF.Max(radius * 0.001f, 0.001f);
        entry.FarPlane = distance + radius * 20.0f;
        ApplyCameraPose(entry);
        ApplyCameraProjection(entry);
    }

    /// <summary>Copies every placed item for the UI thread.</summary>
    /// <returns>An immutable snapshot ordered by placement identity.</returns>
    internal IReadOnlyList<WorldItemInfo> Snapshot()
        => _entries.Select(Describe).ToArray();

    /// @brief Borrows grouped native placements only on the Studio worker while their entry remains registered.
    internal nint[] GeometryHandles(long id) {
        var entry=Require(id);
        return entry.Kind is WorldItemKind.PlacedStaticGeometry or WorldItemKind.PlacedDynamicGeometry ? [entry.Handle,..entry.PlacementParts] : [];
    }
    /// @brief Applies editor-space object animation without exposing native placement handles to the UI.
    internal void ApplyAnimationTransform(long id,AnimationTransform transform) {
        var entry=Require(id);
        SetPosition(id,transform.Position.X,transform.Position.Y,transform.Position.Z);
        SetRotation(id,transform.Rotation.X,transform.Rotation.Y,transform.Rotation.Z,transform.Rotation.W);
        if(entry.Kind is WorldItemKind.PlacedStaticGeometry or WorldItemKind.PlacedDynamicGeometry){SetScale(id,transform.Scale.X,transform.Scale.Y,transform.Scale.Z);}
    }
    /// @brief Retains a native transform binding on every part; playback no longer requires Studio's frame loop.
    internal void SetTransformAnimation(long id,nint binding) {
        var entry=Require(id);
        foreach(var handle in new[]{entry.Handle}.Concat(entry.PlacementParts)) {
            NativeCall.Check(Error=>entry.Kind switch {
                WorldItemKind.Camera=>NativeMethods.Fyuu_PlacedCameraSetTransformAnimation(handle,binding,Error),
                WorldItemKind.Light=>NativeMethods.Fyuu_PlacedLightSetTransformAnimation(handle,binding,Error),
                WorldItemKind.PlacedDynamicGeometry=>NativeMethods.Fyuu_PlacedDynamicGeometrySetTransformAnimation(handle,binding,Error),
                _=>NativeMethods.Fyuu_PlacedStaticGeometrySetTransformAnimation(handle,binding,Error)
            });
        }
    }

    /// <summary>Returns the immutable description of one item, or null when it is gone.</summary>
    /// <param name="id">Session-local identity.</param>
    internal WorldItemInfo? Describe(long id)
    {
        var entry = _entries.Find(candidate => candidate.ID == id);
        return entry is null ? null : Describe(entry);
    }

    /// @brief Reads the effective native model transform, including animation and the source basis.
    internal AnimationTransform ReadNativeTransform(long id) {
        var entry=Require(id);FyuuTransform value=default;
        NativeCall.Check(Error=>entry.Kind switch {
            WorldItemKind.PlacedDynamicGeometry=>NativeMethods.Fyuu_PlacedDynamicGeometryGetTransform(entry.Handle,out value,Error),
            WorldItemKind.PlacedStaticGeometry=>NativeMethods.Fyuu_PlacedStaticGeometryGetTransform(entry.Handle,out value,Error),
            WorldItemKind.Camera=>NativeMethods.Fyuu_PlacedCameraGetTransform(entry.Handle,out value,Error),
            _=>NativeMethods.Fyuu_PlacedLightGetTransform(entry.Handle,out value,Error)
        });
        return AnimationTransform.From(value);
    }

    private static unsafe WorldItemInfo Describe(Entry entry) {
        FyuuTransform value=default;
        NativeCall.Check(Error=>entry.Kind switch {
            WorldItemKind.Camera=>NativeMethods.Fyuu_PlacedCameraGetTransform(entry.Handle,out value,Error),
            WorldItemKind.Light=>NativeMethods.Fyuu_PlacedLightGetTransform(entry.Handle,out value,Error),
            WorldItemKind.PlacedDynamicGeometry=>NativeMethods.Fyuu_PlacedDynamicGeometryGetTransform(entry.Handle,out value,Error),
            _=>NativeMethods.Fyuu_PlacedStaticGeometryGetTransform(entry.Handle,out value,Error)
        });
        var sampled=AnimationTransform.From(value);
        if(entry.SourceAxes==SourceAxisConvention.YUp){
            sampled=new(sampled.Position,System.Numerics.Quaternion.Normalize(sampled.Rotation*System.Numerics.Quaternion.Conjugate(new(.5f,.5f,.5f,.5f))),new(sampled.Scale.Z,sampled.Scale.X,sampled.Scale.Y));
        }
        return new(
        entry.ID,
        entry.Kind,
        entry.Name,
        [sampled.Position.X,sampled.Position.Y,sampled.Position.Z,1],
        [sampled.Rotation.X,sampled.Rotation.Y,sampled.Rotation.Z,sampled.Rotation.W],
        [sampled.Scale.X,sampled.Scale.Y,sampled.Scale.Z],
        entry.Visible,
        entry.Projection,
        entry.FieldOfView,
        entry.OrthographicSize,
        entry.NearPlane,
        entry.FarPlane,
        entry.Light,
        entry.SourceAxes,
        entry.Terrain is not null
    );
    }

    /// <summary>Looks up worker-owned state without creating a captured predicate.</summary>
    private Entry? FindEntry(long id)
    {
        foreach (var entry in _entries) if (entry.ID == id) return entry;
        return null;
    }

    private Entry Require(long id)
        => FindEntry(id)
            ?? throw new InvalidOperationException($"World item {id} is no longer placed.");

    /// @brief Places only after validation and releases the handle if initialization fails.
    internal unsafe WorldItemInfo AddLight(string name, float[] position, float[] rotation, LightSettings light)
    {
        light.Validate();
        if (string.IsNullOrWhiteSpace(name)) throw new ArgumentException("Enter a light name.", nameof(name));
        var entry = new Entry { ID = _nextID++, Kind = WorldItemKind.Light, Name = name,
            Position = [.. position], Rotation = RotationInput.Components(rotation), Light = light };
        float* p = stackalloc float[4]; float* q = stackalloc float[4];
        CopyTo(position, p, 4); CopyTo(entry.Rotation, q, 4);
        var native = NativeLight(light);
        NativeCall.Check(Error => NativeMethods.Fyuu_WorldPlaceLight(_world, p, q, in native, out entry.Handle, Error));
        try {
            NativeCall.Check(Error => NativeMethods.Fyuu_PlacedLightSetEnabled(entry.Handle, light.Enabled ? (byte)1 : (byte)0, Error));
            _entries.Add(entry);
        } catch { NativeMethods.Fyuu_WorldRemoveLight(entry.Handle, 0); throw; }
        return Describe(entry);
    }
    /// @brief Commits the editor snapshot only after both native updates succeed.
    internal unsafe void SetLight(long id, LightSettings light)
    {
        light.Validate();
        var entry = Require(id);
        if (entry.Kind != WorldItemKind.Light) throw new InvalidOperationException("Select a light.");
        var native = NativeLight(light);
        NativeCall.Check(Error => NativeMethods.Fyuu_PlacedLightSetLight(entry.Handle, in native, Error));
        NativeCall.Check(Error => NativeMethods.Fyuu_PlacedLightSetEnabled(entry.Handle, light.Enabled ? (byte)1 : (byte)0, Error));
        entry.Light = light;
    }
    /// @brief Converts serialized frontend values only at the private native boundary.
    private static unsafe FyuuLightSource NativeLight(LightSettings light)
    {
        var native = new FyuuLightSource { Type = checked((uint)light.Type), Intensity = light.Intensity,
            Range = light.Range, InnerAngle = light.InnerAngle, OuterAngle = light.OuterAngle };
        native.Color[0] = light.Red; native.Color[1] = light.Green; native.Color[2] = light.Blue;
        return native;
    }

    private unsafe void ApplyCameraPose(Entry entry)
    {
        var position = stackalloc float[4];
        var rotation = stackalloc float[4];
        CopyTo(entry.Position, position, 4);
        CopyTo(entry.Rotation, rotation, 4);
        NativeCall.Check(error => NativeMethods.Fyuu_PlacedCameraSetPosition(entry.Handle, position, error));
        NativeCall.Check(error => NativeMethods.Fyuu_PlacedCameraSetRotation(entry.Handle, rotation, error));
    }

    /// <summary>Copies the leading components of one pose array onto the stack.</summary>
    /// <param name="source">Worker-owned array holding three, four or seven components.</param>
    /// <param name="destination">Stack destination sized for the copied component count.</param>
    /// <param name="count">Number of components to copy.</param>
    private static unsafe void CopyTo(float[] source, float* destination, int count)
    {
        for (var index = 0; index < count; ++index) destination[index] = source[index];
    }

    private void ApplyCameraProjection(Entry entry)
    {
        var projection = new FyuuCamera
        {
            Projection = entry.Projection,
            VerticalFieldOfView = entry.FieldOfView,
            OrthographicVerticalSize = entry.OrthographicSize,
            NearPlane = entry.NearPlane,
            FarPlane = entry.FarPlane
        };
        NativeCall.Check(error => NativeMethods.Fyuu_PlacedCameraSetProjection(entry.Handle, in projection, error));
    }
}
