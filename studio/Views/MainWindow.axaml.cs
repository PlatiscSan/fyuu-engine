#nullable enable

using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;
using DialogHostAvalonia;
using FyuuStudio.Documents;
using FyuuStudio.Runtime;
using FyuuStudio.Startup;
using FyuuStudio.ViewModels;

namespace FyuuStudio.Views;

public partial class MainWindow : Window
{
	private static readonly FilePickerFileType WorldFileType = new("Fyuu World")
	{
		Patterns = ["*.fyworld"]
	};

	private readonly WindowCommand[] _commands;
	private readonly StudioRuntime _runtime;
	private readonly StartupOptions? _startupRendererOptions;
	private readonly RecentWorldFiles _recentWorldFiles;
	private readonly StartPageViewModel _startPage;
	private readonly EditorPageViewModel _editorPage;
	private WorldDocument? _world;
	private bool _busy;

	internal MainWindow(StudioRuntime runtime, RecentWorldFiles? recentWorldFiles = null)
	{
		InitializeComponent();
		_runtime = runtime;
		_recentWorldFiles = recentWorldFiles ?? new RecentWorldFiles(RecentWorldFiles.DefaultPath);

		var newWorld = new WindowCommand(_ => RunAsync(() => EnterWorldAsync(null, null)), CanEnterWorld);
		var openWorld = new WindowCommand(_ => RunAsync(OpenWorldAsync), CanEnterWorld);
		var openRecentWorld = new WindowCommand(parameter => parameter is string path
			? RunAsync(() => OpenWorldFileAsync(path))
			: Task.CompletedTask, CanEnterWorld);
		var saveWorld = new WindowCommand(_ => RunAsync(SaveWorldAsync));
		var closeWorld = new WindowCommand(_ => RunAsync(CloseWorldAsync));
		var themes = new WindowCommand(_ => RunAsync(OpenThemesAsync));
		var about = new WindowCommand(_ => RunAsync(() => ShowDialogAsync(
			new TextBlock { Text = "World editor for FyuuEngine." }, Title)));
		_commands = [newWorld, openWorld, openRecentWorld, saveWorld, closeWorld, themes, about];
		ThemesMenuItem.Command = themes;
		AboutMenuItem.Command = about;
		if ((Application.Current as App)?.Graphics is { } graphics)
		{
			_startupRendererOptions = graphics.LaunchOptions;
			var openGraphics = new WindowCommand(_ => RunAsync(() => OpenGraphicsAsync(graphics)));
			_commands = [.. _commands, openGraphics];
			GraphicsMenuItem.Command = openGraphics;
			GraphicsMenuItem.IsVisible = true;
		}
		_startPage = new StartPageViewModel(newWorld, openWorld, openRecentWorld);
		_editorPage = new EditorPageViewModel(saveWorld, closeWorld);
		((StartPage)NavigationHost.Content!).DataContext = _startPage;
	}

	private async Task OpenWorldAsync()
	{
		var files = await StorageProvider.OpenFilePickerAsync(new FilePickerOpenOptions
		{
			Title = "Open World",
			FileTypeFilter = [WorldFileType]
		});
		using var file = files.FirstOrDefault();
		if (file is null)
		{
			return;
		}

		var path = file.TryGetLocalPath() ?? throw new IOException("Choose a local World file.");
		await OpenWorldFileAsync(path);
	}

	/// @brief Opens the same world archive from the file picker or from the start page history.
	private async Task OpenWorldFileAsync(string path)
	{
		path = Path.GetFullPath(path);
		byte[] bytes;
		try
		{
			bytes = await File.ReadAllBytesAsync(path);
		}
		catch (Exception error) when (error is FileNotFoundException or DirectoryNotFoundException)
		{
			await UpdateRecentWorldsAsync(path, remove: true);
			throw new IOException($"The world file could not be found.\n{path}", error);
		}

		await EnterWorldAsync(path, bytes);
		await UpdateRecentWorldsAsync(path);
	}

	private bool CanEnterWorld() => _startupRendererOptions is null || _runtime.HasRenderer;

	/// @brief Loads the world before creating the on-demand renderer and entering the editor.
	private async Task EnterWorldAsync(string? path, byte[]? archive)
	{
		if (!CanEnterWorld())
		{
			throw new InvalidOperationException("Relaunch with supported graphics options before entering a world.");
		}

		var document = await Task.Run(() => WorldDocument.Create(path, archive));
		try
		{
			if (_startupRendererOptions is null)
			{
				_runtime.EnsureRenderer(default);
			}
			await NavigationHost.ReplaceAsync(new ContentPage
			{
				Header = document.Name,
				DataContext = _editorPage
			});
			_world = document;
		}
		catch
		{
			document.Dispose();
			if (_startupRendererOptions is null)
			{
				_runtime.ReleaseRenderer();
			}
			throw;
		}
	}

	private async Task SaveWorldAsync()
	{
		var document = _world!;
		var path = document.FilePath;
		if (path is null)
		{
			using var file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
			{
				Title = "Save World",
				SuggestedFileName = document.Name,
				DefaultExtension = "fyworld",
				FileTypeChoices = [WorldFileType],
				ShowOverwritePrompt = true
			});
			if (file is null)
			{
				return;
			}

			path = file.TryGetLocalPath() ?? throw new IOException("Choose a local save location.");
		}

		var bytes = await document.SerializeAsync();
		var temporary = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
		try
		{
			await File.WriteAllBytesAsync(temporary, bytes);
			File.Move(temporary, path, overwrite: true);
		}
		finally
		{
			if (File.Exists(temporary))
			{
				File.Delete(temporary);
			}
		}

		document.FilePath = path;
		NavigationHost.CurrentPage!.Header = document.Name;
		await UpdateRecentWorldsAsync(path);
	}

	/// @brief Moves a successful open or save to the top, or removes an unavailable file.
	private async Task UpdateRecentWorldsAsync(string path, bool remove = false)
	{
		path = Path.GetFullPath(path);
		var previous = _startPage.RecentWorlds.Select(entry => entry.Path).ToArray();
		var remaining = previous.Where(entry => !RecentWorldFiles.PathComparer.Equals(entry, path));
		var ordered = remove ? remaining : remaining.Prepend(path);
		var updated = ordered.Take(RecentWorldFiles.MaxEntries).ToArray();
		if (previous.SequenceEqual(updated))
		{
			return;
		}

		await _recentWorldFiles.WriteAsync(updated);
		_startPage.SetRecentWorlds(updated);
	}

	private async Task CloseWorldAsync()
	{
		await NavigationHost.ReplaceAsync(new StartPage { DataContext = _startPage });
		_world?.Dispose();
		_world = null;
		if (_startupRendererOptions is null)
		{
			_runtime.ReleaseRenderer();
		}
	}

	private async Task OpenThemesAsync()
	{
		if (NavigationHost.CurrentPage is not ThemesPage)
		{
			await NavigationHost.PushAsync(new ThemesPage());
		}
	}

	private async Task OpenGraphicsAsync(GraphicsSettings graphics)
	{
		if (NavigationHost.CurrentPage is not GraphicsPage)
		{
			await NavigationHost.PushAsync(new GraphicsPage(graphics));
		}
	}

	private async Task RunAsync(Func<Task> Operation)
	{
		SetBusy(true);
		try
		{
			await Operation();
		}
		catch (Exception exception)
		{
			await ShowDialogAsync(new TextBlock { Text = exception.Message, TextWrapping = TextWrapping.Wrap });
		}
		finally
		{
			SetBusy(false);
		}
	}

	/// @brief Shows content in the shared shell dialog using the current appearance settings.
	private static Task ShowDialogAsync(Control content, string? title = null)
	{
		var panel = new StackPanel { Spacing = 12, Width = 360 };
		panel.Classes.Add("studio-dialog-body");
		if (title is not null)
		{
			var heading = new TextBlock { Text = title };
			heading.Classes.Add("studio-dialog-title");
			panel.Children.Add(heading);
		}
		panel.Children.Add(content);
		var close = new Button { Content = "OK", HorizontalAlignment = HorizontalAlignment.Right };
		close.Click += (_, _) => DialogHost.GetDialogSession("Main")?.Close(null);
		panel.Children.Add(close);

		return DialogHost.Show(panel, "Main");
	}

	private void SetBusy(bool busy)
	{
		_busy = busy;
		foreach (var command in _commands)
		{
			command.SetEnabled(!busy);
		}
	}

	protected override void OnClosing(WindowClosingEventArgs e)
	{
		base.OnClosing(e);
		e.Cancel |= _busy;
	}

	protected override async void OnOpened(EventArgs e)
	{
		base.OnOpened(e);
		if (_startupRendererOptions is { } options)
		{
			await RunAsync(() =>
			{
				try
				{
					_runtime.EnsureRenderer(options);
				}
				catch (InvalidOperationException error)
				{
					var locked = (Application.Current as App)?.Graphics?.IsCommandLineOverride == true;
					var recovery = locked
						? "Relaunch with supported graphics command-line options."
						: "Choose supported options in Settings → Graphics and relaunch.";
					throw new InvalidOperationException($"Could not start the renderer. {error.Message}\n\n{recovery}", error);
				}
				return Task.CompletedTask;
			});
		}
		await RunAsync(async () => _startPage.SetRecentWorlds(await _recentWorldFiles.ReadAsync()));
	}

	protected override void OnClosed(EventArgs e)
	{
		_world?.Dispose();
		base.OnClosed(e);
	}
}
