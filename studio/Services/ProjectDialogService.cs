using Avalonia.Controls;
using Avalonia.Platform.Storage;
using Avalonia.Threading;
using FyuuStudio.Project;

namespace FyuuStudio.Services;

internal sealed class ProjectDialogService(Window owner) : IProjectDialogService
{
    private readonly Queue<(string Message, TaskCompletionSource Completion)> _errors = [];
    private (string Message, TaskCompletionSource Completion)? _currentError;
    private bool _presentingError;

    /// @brief Serializes modal errors on the UI thread and coalesces identical pending notifications.
    public async Task ShowErrorAsync(string message)
    {
        if (!Dispatcher.UIThread.CheckAccess()) {
            await Dispatcher.UIThread.InvokeAsync(() => ShowErrorAsync(message)); return;
        }
        if (string.IsNullOrWhiteSpace(message) || !owner.IsVisible) { return; }
        if (_currentError is { } current && current.Message == message) { await current.Completion.Task; return; }
        foreach (var pending in _errors) { if (pending.Message == message) { await pending.Completion.Task; return; } }
        var completion = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        _errors.Enqueue((message, completion));
        if (!_presentingError) { _presentingError = true; _ = PresentErrorsAsync(); }
        await completion.Task;
    }

    /// @brief Owns each message box until it closes, using the active child dialog as its modal parent.
    private async Task PresentErrorsAsync()
    {
        try {
            while (_errors.TryDequeue(out var pending)) {
                _currentError = pending;
                try {
                    if (owner.IsVisible) {
                        var parent = owner;
                        while (parent.OwnedWindows.LastOrDefault(Window => Window.IsVisible) is { } child) { parent = child; }
                        await new FyuuStudio.Views.ErrorMessageBox(pending.Message).ShowDialog(parent);
                    }
                } catch (Exception failure) {
                    System.Diagnostics.Debug.WriteLine($"Error message box could not be displayed: {failure}");
                } finally { pending.Completion.TrySetResult(); _currentError = null; }
            }
        } finally { _presentingError = false; }
    }

    public async Task<string?> SelectMotionSaveAsync(string suggestedName) {
        var file=await owner.StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions {
            Title="Save skeletal animation",SuggestedFileName=suggestedName,DefaultExtension="animation.json",ShowOverwritePrompt=true,
            FileTypeChoices=[new FilePickerFileType("Studio animation") {Patterns=["*.animation.json"]},new FilePickerFileType("MikuMikuDance motion (optional export)") {Patterns=["*.vmd"]}]
        });
        return file?.TryGetLocalPath();
    }
    public Task<FyuuStudio.Runtime.AnimationRetargetBinding[]?> ConfigureAnimationRetargetingAsync(FyuuStudio.Runtime.AnimationDocument document,IReadOnlyList<FyuuStudio.Runtime.AnimationChannel> channels)
        => new FyuuStudio.Views.AnimationRetargetWindow(document,channels).ShowDialog<FyuuStudio.Runtime.AnimationRetargetBinding[]?>(owner);
    /// @brief Selects a motion document through its format adapter, not a model format.
    public async Task<string?> SelectMotionAsync()
    {
        var files=await owner.StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions {
            Title="Load animation",AllowMultiple=false,
            FileTypeFilter=[new FilePickerFileType("Supported animations") {Patterns=["*.animation.json","*.vmd"]},new FilePickerFileType("Studio animation") {Patterns=["*.animation.json"]},new FilePickerFileType("MikuMikuDance motion") {Patterns=["*.vmd"]}]
        });
        return files.Count==0?null:files[0].TryGetLocalPath();
    }
    /// @brief Opens the XAML world creation dialog without creating native resources before confirmation.
    public Task<WorldEnvironment?> ConfigureWorldAsync(WorldEnvironment? current = null)
        => new FyuuStudio.Views.CreateWorldWindow { Dialogs = this, DataContext = current is null
            ? new FyuuStudio.ViewModels.WorldCreationSettings() : FyuuStudio.ViewModels.WorldCreationSettings.Edit(current) }
            .ShowDialog<WorldEnvironment?>(owner);
    /// <summary>Confirms a complete placement before the editor calls Runtime.</summary>
    /// @brief Uses the XAML placement dialog with light-specific fields.
    public Task<FyuuStudio.ViewModels.PlacementSettings?> ConfigureLightAsync(string name)
        => new FyuuStudio.Views.PlacementWindow { Dialogs = this, DataContext = new FyuuStudio.ViewModels.PlacementSettings(false, name, true) }
            .ShowDialog<FyuuStudio.ViewModels.PlacementSettings?>(owner);

    public Task<FyuuStudio.ViewModels.PlacementSettings?> ConfigurePlacementAsync(bool camera, string name)
        => new FyuuStudio.Views.PlacementWindow { Dialogs = this, DataContext = new FyuuStudio.ViewModels.PlacementSettings(camera, name) }
            .ShowDialog<FyuuStudio.ViewModels.PlacementSettings?>(owner);
	/// <summary>Chooses an existing world document to rebuild the engine world from.</summary>
	public async Task<string?> SelectWorldAsync()
	{
		var startLocation = await ExistingStartLocationAsync();
		var files = await owner.StorageProvider.OpenFilePickerAsync(
			new FilePickerOpenOptions
			{
				Title = "Open Fyuu world",
				AllowMultiple = false,
				SuggestedStartLocation = startLocation,
				FileTypeFilter =
				[
					new FilePickerFileType("Fyuu world") { Patterns = ["*" + WorldDocument.Extension] }
				]
			}
		);
		return files.Count == 0 ? null : files[0].TryGetLocalPath();
	}

	/// <summary>Chooses where the world document is written.</summary>
	/// <param name="suggestedName">File name offered first, usually the current world's.</param>
	public async Task<string?> SelectWorldSaveLocationAsync(string suggestedName)
	{
		var startLocation = await ExistingStartLocationAsync();
		var file = await owner.StorageProvider.SaveFilePickerAsync(
			new FilePickerSaveOptions
			{
				Title = "Save Fyuu world",
				SuggestedFileName = suggestedName,
				DefaultExtension = WorldDocument.Extension,
				SuggestedStartLocation = startLocation,
				ShowOverwritePrompt = true,
				FileTypeChoices =
				[
					new FilePickerFileType("Fyuu world") { Patterns = ["*" + WorldDocument.Extension] }
				]
			}
		);
		return file?.TryGetLocalPath();
	}

	private async Task<IStorageFolder?> ExistingStartLocationAsync()
	{
		var candidates = new[]
		{
			Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),
			Environment.GetFolderPath(Environment.SpecialFolder.UserProfile)
		};
		foreach (var path in candidates)
		{
			if (!string.IsNullOrWhiteSpace(path) && Directory.Exists(path))
			{
				var folder = await owner.StorageProvider.TryGetFolderFromPathAsync(path);
				if (folder is not null)
				{
					return folder;
				}
			}
		}
		return null;
	}
}
