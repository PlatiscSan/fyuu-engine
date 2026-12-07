using System.Globalization;
using System.Numerics;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using FyuuStudio.Runtime;

namespace FyuuStudio.Views;

/// @brief Editor-only world-origin axes beneath the transparent Runtime frame; models cover overlapping axes.
internal sealed class OriginAxesOverlay : Control
{
    private static readonly Pen[] AxisPens = [new(Brushes.IndianRed, 2), new(Brushes.LimeGreen, 2), new(Brushes.DodgerBlue, 2)];
    private static readonly Vector3[] Directions = [Vector3.UnitX, Vector3.UnitY, Vector3.UnitZ];
    private readonly FormattedText[] _labels = [
        new("X", CultureInfo.InvariantCulture, FlowDirection.LeftToRight, Typeface.Default, 12, AxisPens[0].Brush),
        new("Y", CultureInfo.InvariantCulture, FlowDirection.LeftToRight, Typeface.Default, 12, AxisPens[1].Brush),
        new("Z", CultureInfo.InvariantCulture, FlowDirection.LeftToRight, Typeface.Default, 12, AxisPens[2].Brush)];
    private FyuuCamera? _camera;
    private Size _frameSize;

    /// @brief Publishes a copied camera snapshot on the UI thread; no native calls occur during rendering.
    internal void Update(FyuuCamera? camera, Size frameSize)
    {
        if (_frameSize == frameSize && SameCamera(_camera, camera)) return;
        _camera = camera;
        _frameSize = frameSize;
        InvalidateVisual();
    }

    /// @brief Compares only camera fields, without boxing fixed buffers or comparing native padding.
    internal static unsafe bool SameCamera(FyuuCamera? left, FyuuCamera? right)
    {
        if (left is not { } a) return right is null;
        if (right is not { } b) return false;
        for (var index = 0; index < 3; ++index)
            if (a.Position[index] != b.Position[index]) return false;
        for (var index = 0; index < 4; ++index)
            if (a.Rotation[index] != b.Rotation[index]) return false;
        return a.Projection == b.Projection && a.VerticalFieldOfView == b.VerticalFieldOfView &&
            a.OrthographicVerticalSize == b.OrthographicVerticalSize && a.NearPlane == b.NearPlane && a.FarPlane == b.FarPlane;
    }

    /// @brief Clips an infinite world-origin line against all six camera-frustum planes before projection.
    internal static unsafe bool ProjectAxis(FyuuCamera camera, Rect viewport, Vector3 direction, out Point start, out Point end)
    {
        start = end = default;
        if (viewport.Width <= 0 || viewport.Height <= 0) return false;
        var inverse = Quaternion.Conjugate(new(camera.Rotation[0], camera.Rotation[1], camera.Rotation[2], camera.Rotation[3]));
        var position = new Vector3(camera.Position[0], camera.Position[1], camera.Position[2]);
        var a = Vector3.Transform(-position, inverse);
        var d = Vector3.Transform(direction, inverse);
        var perspective = camera.Projection == 0;
        var halfHeight = perspective ? Math.Tan(camera.VerticalFieldOfView / 2) : camera.OrthographicVerticalSize / 2;
        var halfWidth = halfHeight * viewport.Width / viewport.Height;
        var first = double.NegativeInfinity;
        var last = double.PositiveInfinity;
        bool Clip(double offset, double slope) {
            if (Math.Abs(slope) < 1e-12) return offset >= 0;
            var boundary = -offset / slope;
            if (slope > 0) first = Math.Max(first, boundary);
            else last = Math.Min(last, boundary);
            return first <= last;
        }
        if (!Clip(a.Z - camera.NearPlane, d.Z) || !Clip(camera.FarPlane - a.Z, -d.Z)) return false;
        if (perspective) {
            if (!Clip(a.Z * halfWidth + a.X, d.Z * halfWidth + d.X) ||
                !Clip(a.Z * halfWidth - a.X, d.Z * halfWidth - d.X) ||
                !Clip(a.Z * halfHeight + a.Y, d.Z * halfHeight + d.Y) ||
                !Clip(a.Z * halfHeight - a.Y, d.Z * halfHeight - d.Y)) return false;
        } else if (!Clip(halfWidth + a.X, d.X) || !Clip(halfWidth - a.X, -d.X) ||
            !Clip(halfHeight + a.Y, d.Y) || !Clip(halfHeight - a.Y, -d.Y)) return false;
        if (!double.IsFinite(first) || !double.IsFinite(last)) return false;
        var scale = perspective
            ? viewport.Height / (2 * Math.Tan(camera.VerticalFieldOfView / 2))
            : viewport.Height / camera.OrthographicVerticalSize;
        Point Project(double t) => new(viewport.Center.X + (a.X + d.X * t) * scale / (perspective ? a.Z + d.Z * t : 1),
            viewport.Center.Y + (a.Y + d.Y * t) * scale / (perspective ? a.Z + d.Z * t : 1));
        start = Project(first); end = Project(last);
        return double.IsFinite(start.X) && double.IsFinite(start.Y) && double.IsFinite(end.X) && double.IsFinite(end.Y);
    }

    /// @brief Matches the bitmap's Uniform stretch, including letterboxing during a pending resize.
    public override void Render(DrawingContext context)
    {
        base.Render(context);
        if (_camera is not { } camera || _frameSize.Width <= 0 || _frameSize.Height <= 0) return;
        var factor = Math.Min(Bounds.Width / _frameSize.Width, Bounds.Height / _frameSize.Height);
        var size = new Size(_frameSize.Width * factor, _frameSize.Height * factor);
        var viewport = new Rect((Bounds.Width - size.Width) / 2, (Bounds.Height - size.Height) / 2, size.Width, size.Height);
        using (context.PushClip(viewport)) {
            for (var index = 0; index < Directions.Length; ++index) {
                if (!ProjectAxis(camera, viewport, Directions[index], out var start, out var end)) continue;
                var pen = AxisPens[index];
                context.DrawLine(pen, start, end);
                var delta = new Avalonia.Vector(end.X - start.X, end.Y - start.Y);
                if (delta.Length > 8) {
                    var direction = delta / delta.Length;
                    var side = new Avalonia.Vector(-direction.Y, direction.X);
                    context.DrawLine(pen, end, end - direction * 7 + side * 3);
                    context.DrawLine(pen, end, end - direction * 7 - side * 3);
                } else context.DrawEllipse(pen.Brush, null, end, 2, 2);
                var text = _labels[index];
                if (viewport.Width >= text.Width + 8 && viewport.Height >= text.Height + 8)
                    context.DrawText(text, new Point(Math.Clamp(end.X + 5, viewport.Left + 4, viewport.Right - text.Width - 4),
                        Math.Clamp(end.Y - 16, viewport.Top + 4, viewport.Bottom - text.Height - 4)));
            }
        }
    }
}
