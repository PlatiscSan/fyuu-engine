using System.Text;

namespace FyuuStudio.Interop;

/// @brief Converts C API diagnostics to managed exceptions.
internal static class NativeResult
{
    internal const int ErrorCapacity = 1024;

    internal static unsafe void Check(Fyuu_Result result, Fyuu_ErrorBuffer error)
    {
        if (result != Fyuu_Result.FYUU_RESULT_SUCCESS)
        {
            var length = (int)Math.Min(error.length, error.capacity - 1);
            var message = Encoding.UTF8.GetString(new ReadOnlySpan<byte>(error.data, length));
            throw new InvalidOperationException(length == 0 ? result.ToString() : message);
        }
    }
}
