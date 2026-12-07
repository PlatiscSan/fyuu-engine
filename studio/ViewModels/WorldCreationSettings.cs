using FyuuStudio.Project;

namespace FyuuStudio.ViewModels;

/// @brief Editable world parameters; closing the dialog without confirmation creates nothing.
internal sealed class WorldCreationSettings
{
    public string Title { get; init; } = "Create world";
    public string ConfirmLabel { get; init; } = "Create world";
    public decimal GravityX { get; set; }
    public decimal GravityY { get; set; }
    public decimal GravityZ { get; set; } = -9.81m;
    public decimal Red { get; set; } = .35m;
    public decimal Green { get; set; } = .45m;
    public decimal Blue { get; set; } = .65m;
    public decimal GroundRed {get;set;}=.08m;
    public decimal GroundGreen {get;set;}=.07m;
    public decimal GroundBlue {get;set;}=.05m;
    private WorldEnvironmentImage? _image;
    public bool IsHemisphere => _image is null;
    public bool IsImage => _image is not null;
    public decimal ChunkSize {get;set;}=32m;
    public bool CanEditChunkSize {get;init;}=true;

    /// @brief Populates the properties dialog from the current world, rather than creation defaults.
    internal static WorldCreationSettings Edit(WorldEnvironment environment) => new() {
        Title = "World properties", ConfirmLabel = "Apply",ChunkSize=(decimal)environment.ChunkSize,CanEditChunkSize=false,
        GravityX = (decimal)environment.GravityX, GravityY = (decimal)environment.GravityY, GravityZ = (decimal)environment.GravityZ,
        Red = (decimal)environment.Red, Green = (decimal)environment.Green, Blue = (decimal)environment.Blue,
        GroundRed=(decimal)environment.GroundRed,GroundGreen=(decimal)environment.GroundGreen,GroundBlue=(decimal)environment.GroundBlue,_image=environment.Image
    };

    /// @brief Returns validated values, preserving linear radiance values above one.
    internal WorldEnvironment Confirm()
    {
        var environment = new WorldEnvironment((float)GravityX, (float)GravityY, (float)GravityZ,
            (float)Red, (float)Green, (float)Blue,(float)ChunkSize,(float)GroundRed,(float)GroundGreen,(float)GroundBlue,_image);
        environment.Validate();
        return environment;
    }
}
