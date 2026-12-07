using System.Globalization;
using System.Numerics;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;
using FyuuStudio.Runtime;

namespace FyuuStudio.Views;

/// @brief Draws the camera's own axes and body from directly behind its default orientation.
internal sealed class ViewportAxesOverlay : Control
{
    private static readonly IBrush[] Colors = [Brushes.IndianRed, Brushes.LimeGreen, Brushes.DodgerBlue];
    private static readonly Vector3[] Axes = [Vector3.UnitX, Vector3.UnitY, Vector3.UnitZ];
    private static readonly Quaternion ObserverRotation = Quaternion.Conjugate(RotationInput.InitialRotation(true));
    private static readonly IBrush Background = new SolidColorBrush(Color.FromRgb(22, 25, 31));
    private static readonly IBrush Display = new SolidColorBrush(Color.FromRgb(24, 39, 53));
    private static readonly IBrush DisplayHighlight = new SolidColorBrush(Color.FromRgb(103, 145, 170));
    private static readonly Pen[] AxisPens = [new(Colors[0], 2), new(Colors[1], 2), new(Colors[2], 2)];
    private readonly FormattedText[] _labels = [
        new("+X", CultureInfo.InvariantCulture, FlowDirection.LeftToRight, Typeface.Default, 11, Colors[0]),
        new("+Y", CultureInfo.InvariantCulture, FlowDirection.LeftToRight, Typeface.Default, 11, Colors[1]),
        new("+Z", CultureInfo.InvariantCulture, FlowDirection.LeftToRight, Typeface.Default, 11, Colors[2])];
    private FyuuCamera? _camera;

    /// @brief Copies orientation from the published viewport snapshot; no native resources are retained.
    internal void Update(FyuuCamera? camera)
    {
        if (OriginAxesOverlay.SameCamera(_camera, camera)) return;
        _camera = camera;
        InvalidateVisual();
    }

    /// @brief Transforms camera-local axes through its actual world rotation, with no reflection or axis negation.
    internal static unsafe Vector3 DirectionInIndicator(FyuuCamera camera, Vector3 direction)
        => Vector3.Transform(Vector3.Transform(direction,
            new Quaternion(camera.Rotation[0], camera.Rotation[1], camera.Rotation[2], camera.Rotation[3])), ObserverRotation);

    public override void Render(DrawingContext context)
    {
        base.Render(context);
        if (_camera is not { } camera || Bounds.Width < 90 || Bounds.Height < 90) return;
        var center = new Point(Bounds.Width / 2, Bounds.Height / 2);
        Point Project(Vector3 point) {
            var direction = DirectionInIndicator(camera, point);
            return center + new Avalonia.Vector(direction.X, direction.Y);
        }
        void FillFace(Vector3[] points, IBrush fill) {
            var geometry = new StreamGeometry();
            using (var path = geometry.Open()) {
                path.BeginFigure(Project(points[0]), true);
                for (var index = 1; index < points.Length; ++index) path.LineTo(Project(points[index]));
                path.EndFigure(true);
            }
            context.DrawGeometry(fill, null, geometry);
        }
        using (context.PushClip(new Rect(Bounds.Size))) {
            context.DrawEllipse(Background, null, center, 46, 46);
            /// @brief Fills the existing wireframe surfaces without changing any vertices or their projection.
            var faces = new List<(Vector3[] Points, float Depth, IBrush Fill, bool Rear)>();
            void AddFace(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 normal, Color material, bool rear = false) {
                var facing = DirectionInIndicator(camera, normal);
                if (facing.Z >= 0) return;
                var shade = .55f + .45f * MathF.Max(0, Vector3.Dot(facing, Vector3.Normalize(new(-.4f, -.7f, -1))));
                var fill = new SolidColorBrush(Color.FromRgb((byte)(material.R * shade), (byte)(material.G * shade), (byte)(material.B * shade)));
                faces.Add(([a, b, c, d], DirectionInIndicator(camera, (a + b + c + d) / 4).Z, fill, rear));
            }
            void AddBox(float x, float y, float back, float front, Color material, bool body) {
                AddFace(new(-x,-y,back), new(x,-y,back), new(x,y,back), new(-x,y,back), -Vector3.UnitZ, material, body);
                AddFace(new(-x,-y,front), new(x,-y,front), new(x,y,front), new(-x,y,front), Vector3.UnitZ, material);
                AddFace(new(-x,-y,back), new(-x,-y,front), new(-x,y,front), new(-x,y,back), -Vector3.UnitX, material);
                AddFace(new(x,-y,back), new(x,-y,front), new(x,y,front), new(x,y,back), Vector3.UnitX, material);
                AddFace(new(-x,-y,back), new(x,-y,back), new(x,-y,front), new(-x,-y,front), -Vector3.UnitY, material);
                AddFace(new(-x,y,back), new(x,y,back), new(x,y,front), new(-x,y,front), Vector3.UnitY, material);
            }
            AddBox(18, 12, -6, 6, Color.FromRgb(151, 166, 184), true);
            /// @brief The original lens remains at positive Z; the rear display remains at negative Z.
            AddBox(7, 5, 6, 14, Color.FromRgb(76, 94, 118), false);
            faces.Sort((Left, Right) => Right.Depth.CompareTo(Left.Depth));
            void DrawCamera() {
                foreach (var face in faces) {
                    FillFace(face.Points, face.Fill);
                    if (!face.Rear) continue;
                    /// @brief Paint the display with its own rear face, never as a separately depth-sorted face.
                    FillFace([new(-14,-8,-6), new(8,-8,-6), new(8,8,-6), new(-14,8,-6)],
                        Display);
                    FillFace([new(-12,-6,-6), new(6,-6,-6), new(6,-4,-6), new(-12,-4,-6)],
                        DisplayHighlight);
                    context.DrawEllipse(Brushes.LightSlateGray, null, Project(new(13, -4, -6)), 1.5, 1.5);
                    context.DrawEllipse(Brushes.LightSlateGray, null, Project(new(13, 4, -6)), 1.5, 1.5);
                }
            }
            for (var index = 0; index < 3; ++index) {
                var direction = DirectionInIndicator(camera, Axes[index]);
                var projectedLength = MathF.Sqrt(direction.X * direction.X + direction.Y * direction.Y);
                var axisLength = projectedLength < .14f ? 32 : MathF.Max(32, 28 / projectedLength);
                var end = center + new Avalonia.Vector(direction.X * axisLength, direction.Y * axisLength);
                if (projectedLength < .14f) {
                    /// @brief Cross means away from the observer; dot means toward the observer.
                    var pen = AxisPens[index];
                    var marker = center + new Avalonia.Vector(-25, -25);
                    context.DrawEllipse(Background, pen, marker, 6, 6);
                    if (direction.Z > 0) {
                        context.DrawLine(pen, marker + new Avalonia.Vector(-3, -3), marker + new Avalonia.Vector(3, 3));
                        context.DrawLine(pen, marker + new Avalonia.Vector(-3, 3), marker + new Avalonia.Vector(3, -3));
                    } else context.DrawEllipse(Colors[index], null, marker, 2, 2);
                    end = marker + new Avalonia.Vector(7, 7);
                } else {
                    context.DrawLine(AxisPens[index], center, end);
                    DrawArrowHead(context, center, end, AxisPens[index]);
                }
                context.DrawText(_labels[index], end + new Avalonia.Vector(3, -12));
            }
            /// @brief Camera surfaces always cover overlapping axes, regardless of their relative geometric depth.
            DrawCamera();
        }
    }

    /// @brief Draws an arrow tip before the opaque camera covers overlapping pixels.
    private static void DrawArrowHead(DrawingContext context, Point start, Point end, Pen pen)
    {
        var direction = new Avalonia.Vector(end.X - start.X, end.Y - start.Y);
        direction /= direction.Length;
        var side = new Avalonia.Vector(-direction.Y, direction.X);
        context.DrawLine(pen, end, end - direction * 6 + side * 3);
        context.DrawLine(pen, end, end - direction * 6 - side * 3);
    }

}
