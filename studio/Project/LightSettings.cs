namespace FyuuStudio.Project;

/// @brief Serializable, immutable light settings; RGB is linear, angles are radians.
internal sealed record LightSettings(
    int Type = 0, float Red = 1, float Green = 1, float Blue = 1,
    float Intensity = 1, float Range = 10, float InnerAngle = 0.35f,
    float OuterAngle = 0.65f, bool Enabled = true)
{
    /// @brief Rejects values outside Runtime's light contract before a native edit or file write.
    internal void Validate()
    {
        if (Type is < 0 or > 2) throw new ArgumentException("Choose a directional, point or spot light.");
        if (!float.IsFinite(Red) || !float.IsFinite(Green) || !float.IsFinite(Blue) || Red < 0 || Green < 0 || Blue < 0)
            throw new ArgumentException("Linear RGB components must be finite and nonnegative.");
        if (!float.IsFinite(Intensity) || Intensity < 0) throw new ArgumentException("Intensity must be finite and nonnegative.");
        if (Type != 0 && (!float.IsFinite(Range) || Range <= 0)) throw new ArgumentException("Light range must be positive.");
        if (Type == 2 && (!float.IsFinite(InnerAngle) || !float.IsFinite(OuterAngle) ||
            InnerAngle < 0 || OuterAngle < InnerAngle || OuterAngle >= MathF.PI / 2))
            throw new ArgumentException("Spot angles need 0 ≤ inner ≤ outer < 90 degrees.");
    }
}
