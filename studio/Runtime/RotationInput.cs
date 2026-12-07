using System.Numerics;

namespace FyuuStudio.Runtime;

/// @brief Converts editable Studio quaternion components to Runtime's unit-quaternion contract.
internal static class RotationInput
{
    /// @brief Default XY headings measured from world +X toward +Y, around world +Z.
    internal const float ModelHeading = MathF.PI / 4;
    internal const float CameraHeading = 5 * MathF.PI / 4;

    /// @brief Placement rotations only: engine-native model +X faces 45 degrees; cameras face 225 degrees with local Y down.
    internal static Quaternion InitialRotation(bool camera, bool light = false)
        => light ? Quaternion.Identity : Quaternion.Normalize(
            camera ? Quaternion.CreateFromAxisAngle(Vector3.UnitZ, CameraHeading - MathF.PI / 2) *
                Quaternion.CreateFromAxisAngle(Vector3.UnitX, -MathF.PI / 2)
                : Quaternion.CreateFromAxisAngle(Vector3.UnitZ, ModelHeading));

    /// @brief Places the camera opposite its forward heading, at the requested distance from the framing center.
    internal static float[] CameraPosition(Vector3 center, float distance)
        => [center.X - MathF.Cos(CameraHeading) * distance, center.Y - MathF.Sin(CameraHeading) * distance, center.Z, 1];

    /// @brief Rescales before normalization to avoid overflow and underflow for finite input.
    internal static Quaternion Normalize(float x, float y, float z, float w)
    {
        if (!float.IsFinite(x) || !float.IsFinite(y) || !float.IsFinite(z) || !float.IsFinite(w))
            throw new ArgumentException("Every rotation component must be finite.");
        var maximum = MathF.Max(MathF.Max(MathF.Abs(x), MathF.Abs(y)), MathF.Max(MathF.Abs(z), MathF.Abs(w)));
        if (maximum == 0) throw new ArgumentException("A rotation needs a non-zero quaternion.");
        return Quaternion.Normalize(new(x / maximum, y / maximum, z / maximum, w / maximum));
    }

    /// @brief Returns owned normalized XYZW components for placement or document restoration.
    internal static float[] Components(float[] value)
    {
        if (value.Length != 4) throw new ArgumentException("Rotation needs four XYZW components.");
        var q = Normalize(value[0], value[1], value[2], value[3]);
        return [q.X, q.Y, q.Z, q.W];
    }
}
