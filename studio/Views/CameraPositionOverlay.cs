using System.Globalization;
using System.Numerics;
using Avalonia.Controls;
using FyuuStudio.Runtime;

namespace FyuuStudio.Views;

/// @brief Displays the active camera's world position, formatting only when its coordinates change.
internal sealed class CameraPositionOverlay : TextBlock
{
    private Vector3? _position;

    /// @brief Consumes a UI-thread camera snapshot; no Runtime calls or polling timer are required.
    internal unsafe void Update(FyuuCamera? camera)
    {
        IsVisible = camera.HasValue;
        if (camera is not { } value) { _position = null; Text = string.Empty; return; }
        var position = new Vector3(value.Position[0], value.Position[1], value.Position[2]);
        if (_position == position) return;
        _position = position;
        Text = string.Create(CultureInfo.InvariantCulture,
            $"Camera · world   X {position.X:F3}   Y {position.Y:F3}   Z {position.Z:F3}");
    }
}
