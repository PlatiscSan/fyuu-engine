namespace FyuuStudio.Services;

/// @brief Provides World, placement and animation dialogs for the editor.
internal interface IProjectDialogService
{
    /// @brief Shows an owned error message box, completing after acknowledgement or owner closure.
    Task ShowErrorAsync(string message);
    /// @brief Chooses an external animation; cancellation leaves playback unchanged.
    Task<string?> SelectMotionAsync() => Task.FromResult<string?>(null);
    /// @brief Resolves every missing track explicitly; cancellation leaves the current action unchanged.
    Task<FyuuStudio.Runtime.AnimationRetargetBinding[]?> ConfigureAnimationRetargetingAsync(FyuuStudio.Runtime.AnimationDocument document,IReadOnlyList<FyuuStudio.Runtime.AnimationChannel> channels)
        => Task.FromResult<FyuuStudio.Runtime.AnimationRetargetBinding[]?>(null);
    /// @brief Chooses a native animation or optional export-codec destination with overwrite confirmation.
    Task<string?> SelectMotionSaveAsync(string suggestedName) => Task.FromResult<string?>(null);
    /// @brief Confirms world gravity and ambient light; cancellation leaves the current world untouched.
    Task<FyuuStudio.Project.WorldEnvironment?> ConfigureWorldAsync(FyuuStudio.Project.WorldEnvironment? current = null)
        => Task.FromResult<FyuuStudio.Project.WorldEnvironment?>(null);
    /// <summary>Edits placement values without creating any world objects; cancellation returns null.</summary>
    Task<FyuuStudio.ViewModels.PlacementSettings?> ConfigurePlacementAsync(bool camera, string name)
        => Task.FromResult<FyuuStudio.ViewModels.PlacementSettings?>(null);
    /// @brief Confirms pose and emission before placing a light; cancellation makes no native object.
    Task<FyuuStudio.ViewModels.PlacementSettings?> ConfigureLightAsync(string name)
        => Task.FromResult<FyuuStudio.ViewModels.PlacementSettings?>(null);

	/// <summary>Chooses an existing world document.</summary>
	Task<string?> SelectWorldAsync();

	/// <summary>Chooses where a world document is written.</summary>
	/// <param name="suggestedName">File name offered first, usually the current world's.</param>
	Task<string?> SelectWorldSaveLocationAsync(string suggestedName);
}
