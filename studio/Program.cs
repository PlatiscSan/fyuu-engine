using Avalonia;

namespace FyuuStudio;

internal static class Program
{
	[STAThread]
	public static int Main(string[] arguments)
	{
		return BuildAvaloniaApp().StartWithClassicDesktopLifetime(arguments);
	}

	private static AppBuilder BuildAvaloniaApp()
	{
		return AppBuilder.Configure<StudioApplication>().UsePlatformDetect();
	}
}
