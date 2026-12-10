namespace FyuuStudio.Themes;

/// @brief Identifies a visual preset independently of the application's color theme.
internal enum InterfaceStyle
{
    Rounded,
    Compact
}

/// @brief Controls spacing while retaining the selected visual preset.
internal enum InterfaceDensity
{
    StyleDefault,
    Comfortable,
    Dense
}

/// @brief Controls the scale of interface text.
internal enum InterfaceTextSize
{
    Small,
    Standard,
    Large
}

/// @brief Session-wide settings for the appearance and motion of the application shell.
internal sealed record Appearance(
    InterfaceStyle Style = InterfaceStyle.Rounded,
    InterfaceDensity Density = InterfaceDensity.StyleDefault,
    InterfaceTextSize TextSize = InterfaceTextSize.Standard,
    bool LayeredSurfaces = true,
    bool AnimateNavigation = true);
