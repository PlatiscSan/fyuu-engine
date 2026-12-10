using Avalonia;
using FyuuStudio.Runtime;
using FyuuStudio.Startup;

namespace FyuuStudio;

internal static class Program
{
    [STAThread]
    public static int Main(string[] args)
    {
#if FYUU_STUDIO_RELEASE
        if (args is ["-h"] or ["--help"])
        {
            Console.WriteLine(StartupOptions.HelpText);
            return 0;
        }

        GraphicsSettings graphics;
        try
        {
            graphics = new GraphicsSettings(GraphicsSettings.DefaultPath, args);
        }
        catch (ArgumentException error)
        {
            Console.Error.WriteLine(error.Message);
            Console.Error.WriteLine("Use --help to list startup options.");
            return 2;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or InvalidDataException)
        {
            Console.Error.WriteLine(error.Message);
            return 1;
        }

        var builder = BuildAvaloniaApp().AfterSetup(setup => ((App)setup.Instance!).Graphics = graphics);
#else
		const string releaseNotice = "Graphics startup options are available in Release and RelWithDebInfo builds only.";
		if (args is ["-h"] or ["--help"])
		{
			Console.WriteLine(releaseNotice);
			return 0;
		}
		if (args.Length != 0)
		{
			Console.Error.WriteLine(releaseNotice);
			return 2;
		}
		var builder = BuildAvaloniaApp();
#endif
        StudioRuntime runtime;
        try
        {
            runtime = new StudioRuntime();
        }
        catch (Exception error) when (error is InvalidOperationException or DllNotFoundException or EntryPointNotFoundException or BadImageFormatException)
        {
            Console.Error.WriteLine($"Could not initialize Fyuu Runtime. {error.Message}");
            return 1;
        }

        using (runtime)
        {
            builder.AfterSetup(setup => ((App)setup.Instance!).Runtime = runtime);
            return builder.StartWithClassicDesktopLifetime(args);
        }
    }

    public static AppBuilder BuildAvaloniaApp() =>
        AppBuilder.Configure<App>()
            .UsePlatformDetect()
            .LogToTrace();
}
