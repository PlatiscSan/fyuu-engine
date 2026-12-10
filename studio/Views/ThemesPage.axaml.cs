#nullable enable

using Avalonia;
using Avalonia.Controls;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Styling;
using FyuuStudio.Themes;

namespace FyuuStudio.Views;

public partial class ThemesPage : ContentPage
{
    private sealed record PreviewPalette(IBrush Canvas, IBrush Surface, IBrush Outline, IBrush Accent);

    private bool _syncingOptions = true;

    public ThemesPage()
    {
        InitializeComponent();

        LightPreview.Content = CreatePreview(ThemeVariant.Light);
        DarkPreview.Content = CreatePreview(ThemeVariant.Dark);
        SyncOptions();
    }

    /// @brief Restores the controls from the current session settings when opening or resetting the page.
    private void SyncOptions()
    {
        _syncingOptions = true;
        var app = (App)Application.Current!;
        var theme = app.RequestedThemeVariant;
        if (theme == ThemeVariant.Light)
        {
            LightTheme.IsChecked = true;
        }
        else if (theme == ThemeVariant.Dark)
        {
            DarkTheme.IsChecked = true;
        }
        else
        {
            SystemTheme.IsChecked = true;
        }

        if (app.Appearance.Style == InterfaceStyle.Compact)
        {
            CompactStyle.IsChecked = true;
        }
        else
        {
            RoundedStyle.IsChecked = true;
        }

        TextSizeOption.SelectedItem = TextSizeOption.Items.OfType<ComboBoxItem>()
            .Single(item => Equals(item.Tag, app.Appearance.TextSize));
        DensityOption.SelectedItem = DensityOption.Items.OfType<ComboBoxItem>()
            .Single(item => Equals(item.Tag, app.Appearance.Density));
        LayeredSurfacesOption.IsChecked = app.Appearance.LayeredSurfaces;
        AnimateNavigationOption.IsChecked = app.Appearance.AnimateNavigation;
        _syncingOptions = false;
    }

    /// @brief Resolves each preview from its own palette so both remain visible when the app changes color.
    private static PreviewPalette CreatePreview(ThemeVariant theme)
    {
        var app = Application.Current!;
        return new PreviewPalette(
            (IBrush)app.FindResource(theme, "StudioCanvasBrush")!,
            (IBrush)app.FindResource(theme, "StudioSurfaceBrush")!,
            (IBrush)app.FindResource(theme, "StudioOutlineBrush")!,
            new SolidColorBrush((Color)app.FindResource(theme, "SystemAccentColor")!));
    }

    private void SelectTheme(object? sender, RoutedEventArgs e)
    {
        if (sender is RadioButton { IsChecked: true, Tag: ThemeVariant theme })
        {
            Application.Current!.RequestedThemeVariant = theme;
        }
    }

    private void SelectStyle(object? sender, RoutedEventArgs e)
    {
        if (sender is RadioButton { IsChecked: true, Tag: InterfaceStyle style })
        {
            var app = (App)Application.Current!;
            app.ApplyAppearance(app.Appearance with { Style = style });
        }
    }

    private void ApplyOptions(object? sender, RoutedEventArgs e)
    {
        if (_syncingOptions)
        {
            return;
        }

        var app = (App)Application.Current!;
        var appearance = app.Appearance;
        app.ApplyAppearance(appearance with
        {
            TextSize = (TextSizeOption.SelectedItem as ComboBoxItem)?.Tag as InterfaceTextSize? ?? appearance.TextSize,
            Density = (DensityOption.SelectedItem as ComboBoxItem)?.Tag as InterfaceDensity? ?? appearance.Density,
            LayeredSurfaces = LayeredSurfacesOption.IsChecked ?? appearance.LayeredSurfaces,
            AnimateNavigation = AnimateNavigationOption.IsChecked ?? appearance.AnimateNavigation
        });
    }

    private void ResetAppearance(object? sender, RoutedEventArgs e)
    {
        var app = (App)Application.Current!;
        app.RequestedThemeVariant = ThemeVariant.Default;
        app.ApplyAppearance(new Appearance());
        SyncOptions();
    }
}
