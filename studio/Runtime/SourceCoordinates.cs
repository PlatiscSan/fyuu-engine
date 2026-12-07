using System.Numerics;

namespace FyuuStudio.Runtime;

/// @brief Explicit source basis interpreted by Studio's model adapter, independently of object placement.
internal enum SourceAxisConvention { YUp, ZUp }

/// @brief Maps source Y-up/+Z-forward to engine Z-up/+X-forward using the right-handed permutation (z,x,y).
internal static class SourceCoordinates
{
    internal static Vector3 Map(Vector3 source, SourceAxisConvention convention)
        => convention switch {
            SourceAxisConvention.YUp => new(source.Z, source.X, source.Y),
            SourceAxisConvention.ZUp => source,
            _ => throw new ArgumentOutOfRangeException(nameof(convention))
        };

    /// @brief Changes both input and output bases of a row-major affine transform: C M C⁻¹.
    internal static float[] MapMatrix(ReadOnlySpan<float> source, SourceAxisConvention convention)
    {
        if (source.Length != 16) throw new ArgumentException("A source matrix needs sixteen elements.");
        ReadOnlySpan<int> order = convention switch {
            SourceAxisConvention.YUp => [2, 0, 1, 3],
            SourceAxisConvention.ZUp => [0, 1, 2, 3],
            _ => throw new ArgumentOutOfRangeException(nameof(convention))
        };
        var result = new float[16];
        for (var row = 0; row < 4; ++row)
            for (var column = 0; column < 4; ++column)
                result[row * 4 + column] = source[order[row] * 4 + order[column]];
        return result;
    }


}
