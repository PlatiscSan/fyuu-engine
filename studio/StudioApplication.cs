using Avalonia;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Markup.Xaml;
using FyuuStudio.Runtime;
using FyuuStudio.Services;
using FyuuStudio.ViewModels;
using FyuuStudio.Views;

namespace FyuuStudio;

internal sealed partial class StudioApplication : Application
{
    /// @brief Owns the frontend host used by editor views.
    internal static StudioHost? Host { get; private set; }

    /// @brief Retains a World startup failure for the viewport.
    internal static string? StartupError { get; private set; }

    private static FyuuRenderBackend ParseBackend(string value) => value switch
    {
        "d3d12" => FyuuRenderBackend.Direct3D12,
        "vulkan" => FyuuRenderBackend.Vulkan,
        "opengl" => FyuuRenderBackend.OpenGL,
        "webgpu" => FyuuRenderBackend.WebGPU,
        "metal" => FyuuRenderBackend.Metal,
        _ => throw new ArgumentException($"Unknown rendering backend: {value}")
    };

    public override void Initialize()
    {
        AvaloniaXamlLoader.Load(this);
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop)
        {
            string? worldPath = null;
            var backend = FyuuRenderBackend.Default;
            var arguments = desktop.Args ?? [];
            for (var index = 0; index < arguments.Length; ++index)
            {
                var argument = arguments[index];
                if (argument == "--backend")
                {
                    if (++index >= arguments.Length)
                    {
                        throw new ArgumentException("--backend requires a backend name.");
                    }
                    backend = ParseBackend(arguments[index]);
                }
                else
                {
                    if (worldPath is not null ||
                        !string.Equals(Path.GetExtension(argument), ".fyworld", StringComparison.OrdinalIgnoreCase))
                    {
                        throw new ArgumentException($"Unsupported argument: {argument}");
                    }
                    worldPath = Path.GetFullPath(argument);
                }
            }

            var window = new StudioWindow
            {
                Title = "Fyuu Studio",
                Width = 960.0,
                Height = 640.0,
                MinWidth = 760.0,
                MinHeight = 480.0
            };
            var host = new StudioHost();
            Host = host;
            var dialogs = new ProjectDialogService(window);
            var editor = new EditorViewModel(backend, dialogs);
            host.PreviewFailed += editor.ReportError;
            window.Content = new EditorView { DataContext = editor };
            desktop.MainWindow = window;

            var closing = false;
            var retired = false;
            /// @brief Keeps the window message loop alive until the native worker retires.
            window.Closing += async (_, eventArgs) =>
            {
                if (retired)
                {
                    return;
                }
                eventArgs.Cancel = true;
                if (closing)
                {
                    return;
                }
                closing = true;
                var exitCode = 0;
                try
                {
                    await host.DisposeAsync();
                }
                catch (Exception error)
                {
                    Console.Error.WriteLine(error);
                    exitCode = 1;
                    editor.ReportError(error.Message);
                    await dialogs.ShowErrorAsync(error.Message);
                }
                finally
                {
                    host.PreviewFailed -= editor.ReportError;
                    retired = true;
                    Host = null;
                    desktop.Shutdown(exitCode);
                }
            };

            if (worldPath is not null)
            {
                window.Opened += async (_, _) =>
                {
                    try
                    {
                        await editor.OpenWorldFromPathAsync(worldPath);
                    }
                    catch (Exception error)
                    {
                        StartupError = error.Message;
                        editor.ReportError(error.Message);
                    }
                };
            }
        }

        base.OnFrameworkInitializationCompleted();
    }
}
