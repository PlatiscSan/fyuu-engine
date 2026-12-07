using FyuuStudio.Runtime;
using FyuuStudio.Project;

namespace FyuuStudio.ViewModels;

/// @brief Edits camera and light placement values before native creation.
internal sealed class PlacementSettings(bool camera, string name, bool light = false) : ObservableObject
{
    private int _projection;
    private int _lightType;
    public string Title => IsLight ? "Place light" : "Place camera";
    public bool IsCamera { get; } = camera;
    public bool IsLight { get; } = light;
    public string Name { get; set; } = name;
    public decimal X { get; set; } = camera ? (decimal)(-MathF.Cos(RotationInput.CameraHeading) * WorldSession.DefaultCameraDistance) : 0;
    public decimal Y { get; set; } = camera ? (decimal)(-MathF.Sin(RotationInput.CameraHeading) * WorldSession.DefaultCameraDistance) : 0;
    public decimal Z { get; set; } = camera ? 1.6m : 0;
    public decimal RotationX { get; set; } = (decimal)RotationInput.InitialRotation(camera, light).X;
    public decimal RotationY { get; set; } = (decimal)RotationInput.InitialRotation(camera, light).Y;
    public decimal RotationZ { get; set; } = (decimal)RotationInput.InitialRotation(camera, light).Z;
    public decimal RotationW { get; set; } = (decimal)RotationInput.InitialRotation(camera, light).W;
    public int Projection
    {
        get => _projection;
        set { if (SetProperty(ref _projection, value)) { RaisePropertyChanged(nameof(IsPerspective)); RaisePropertyChanged(nameof(IsOrthographic)); } }
    }
    public bool IsPerspective => Projection == 0;
    public bool IsOrthographic => Projection == 1;
    public decimal FieldOfView { get; set; } = 60;
    public decimal OrthographicSize { get; set; } = 10;
    public decimal NearPlane { get; set; } = 0.1m;
    public decimal FarPlane { get; set; } = 1000;
    public float[] Position => [(float)X, (float)Y, (float)Z, 1];
    public float[] Rotation => RotationInput.Components([(float)RotationX, (float)RotationY, (float)RotationZ, (float)RotationW]);
    public int LightType { get => _lightType; set { if (SetProperty(ref _lightType, value)) { RaisePropertyChanged(nameof(IsLocalLight)); RaisePropertyChanged(nameof(IsSpotLight)); RaisePropertyChanged(nameof(IntensityLabel)); } } }
    public bool IsLocalLight => LightType != 0;
    public bool IsSpotLight => LightType == 2;
    public string IntensityLabel => LightType == 0 ? "Illuminance · lux" : "Intensity · candela";
    public decimal LightRed { get; set; } = 1;
    public decimal LightGreen { get; set; } = 1;
    public decimal LightBlue { get; set; } = 1;
    public decimal LightIntensity { get; set; } = 1;
    public decimal LightRange { get; set; } = 10;
    public decimal InnerAngleDegrees { get; set; } = 20;
    public decimal OuterAngleDegrees { get; set; } = 35;
    public bool LightEnabled { get; set; } = true;
    public LightSettings Light => new(LightType, (float)LightRed, (float)LightGreen, (float)LightBlue,
        (float)LightIntensity, (float)LightRange, (float)InnerAngleDegrees * MathF.PI / 180, (float)OuterAngleDegrees * MathF.PI / 180, LightEnabled);

    public void Validate()
    {
        if (string.IsNullOrWhiteSpace(Name)) throw new ArgumentException("Enter a name.");
        _ = Rotation;
        if (IsLight) Light.Validate();
        if (IsCamera && (NearPlane <= 0 || FarPlane <= NearPlane))
            throw new ArgumentException("Far clipping distance must exceed the positive near distance.");
    }
}
