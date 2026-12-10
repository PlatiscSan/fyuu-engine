#nullable enable

using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Markup.Xaml;
using Avalonia.Media;
using FyuuStudio.Runtime;
using FyuuStudio.Startup;
using FyuuStudio.Themes;
using FyuuStudio.Views;

namespace FyuuStudio;

public partial class App : Application
{
    private ResourceDictionary? _appearanceResources;

    internal Appearance Appearance { get; private set; } = new();
    internal GraphicsSettings? Graphics { get; set; }
    internal StudioRuntime? Runtime { get; set; }

    public override void Initialize()
    {
        AvaloniaXamlLoader.Load(this);
        ApplyAppearance(Appearance);
    }

    /// @brief Updates the shared styling resources while retaining the requested color variant.
    internal void ApplyAppearance(Appearance appearance)
    {
        if (_appearanceResources is not null && Appearance == appearance)
        {
            return;
        }

        var density = appearance.Density;
        if (density == InterfaceDensity.StyleDefault)
        {
            density = appearance.Style == InterfaceStyle.Compact ? InterfaceDensity.Dense : InterfaceDensity.Comfortable;
        }

        var fontSize = appearance.TextSize switch
        {
            InterfaceTextSize.Small => 12d,
            InterfaceTextSize.Large => 17d,
            _ => 14d
        };
        var resources = new ResourceDictionary
        {
            ["ControlContentThemeFontSize"] = fontSize,
            ["StudioNavigationTitleSize"] = fontSize - (appearance.Style == InterfaceStyle.Compact ? 1 : 0),
            ["StudioSectionTitleSize"] = fontSize + 10,
            ["StudioDialogTitleSize"] = fontSize + 6,
            ["StudioPanelShadow"] = appearance.LayeredSurfaces ? this.FindResource("StudioLayeredShadow") : default(BoxShadows),
            ["StudioPageTransition"] = appearance.AnimateNavigation ? this.FindResource("StudioPageSlide") : null
        };
        resources.SetItems((ResourceDictionary)this.FindResource(appearance.Style.ToString())!);
        resources.SetItems((ResourceDictionary)this.FindResource(density.ToString())!);

        var merged = Resources.MergedDictionaries;
        if (_appearanceResources is null)
        {
            merged.Add(resources);
        }
        else
        {
            merged[merged.IndexOf(_appearanceResources)] = resources;
        }

        _appearanceResources = resources;
        Appearance = appearance;
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop && Runtime is { } runtime)
        {
            desktop.MainWindow = new MainWindow(runtime);
        }

        base.OnFrameworkInitializationCompleted();
    }
}
