using System.Runtime.InteropServices;
using System.Text;

namespace FyuuStudio.Runtime;

/// <summary>Retains the native standard-exception category and original message.</summary>
internal sealed class NativeApiException(FyuuResult result, string message) : InvalidOperationException($"{result}: {message}")
{
	internal FyuuResult Result { get; } = result;
}

/// <summary>Each invocation owns its UTF-8 diagnostics; no global last-error state.</summary>
internal static unsafe class NativeCall
{
	internal static void Check(Func<nint, FyuuResult> Call)
		=> Check(Call, static (Invoke, error) => Invoke(error));

	/// @brief Supplies value state to a cached static callback, avoiding per-frame closure and delegate allocation.
	internal static void Check<TState>(TState state, Func<TState, nint, FyuuResult> Call)
	{
		byte* message = stackalloc byte[4096];
		var error = new FyuuErrorBuffer { Data = (nint)message, Capacity = 4096 };
		var result = Call(state, (nint)(&error));
		if (result != FyuuResult.Success)
			throw new NativeApiException(result, ReadError((nint)(&error)));
	}

	internal static string ReadError(nint pointer)
	{
		if (pointer == 0) return string.Empty;
		var error = (FyuuErrorBuffer*)pointer;
		return error->Data == 0 || error->Capacity == 0 ? string.Empty :
			Marshal.PtrToStringUTF8(error->Data, checked((int)Math.Min(error->Length, error->Capacity - 1))) ?? string.Empty;
	}

	/// <summary>Never lets managed exceptions cross an unmanaged callback boundary.</summary>
	internal static uint Fail(nint pointer, Exception failure)
	{
		if (pointer != 0)
		{
			var error = (FyuuErrorBuffer*)pointer;
			var bytes = Encoding.UTF8.GetBytes(failure.Message);
			error->Length = (nuint)bytes.Length;
			if (error->Data != 0 && error->Capacity != 0)
			{
				var count = (int)Math.Min((nuint)bytes.Length, error->Capacity - 1);
				while (count > 0 && count < bytes.Length && (bytes[count] & 0xc0) == 0x80) --count;
				bytes.AsSpan(0, count).CopyTo(new Span<byte>((void*)error->Data, count));
				((byte*)error->Data)[count] = 0;
			}
		}
		return (uint)FyuuResult.Exception;
	}
}

/// @brief Studio backend labels; availability is checked during engine initialization.
internal static class RenderBackendNames
{
	/// <summary>Display name of one backend value.</summary>
	internal static string Name(FyuuRenderBackend backend) => backend switch
	{
		FyuuRenderBackend.Direct3D12 => "Direct3D 12",
		FyuuRenderBackend.Vulkan => "Vulkan",
		FyuuRenderBackend.OpenGL => "OpenGL",
		FyuuRenderBackend.WebGPU => "WebGPU",
		FyuuRenderBackend.Metal => "Metal",
		_ => "Automatic"
	};


}

