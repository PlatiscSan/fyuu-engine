using FyuuStudio.Interop;
using FyuuStudio.Startup;
using static FyuuStudio.Interop.NativeResult;

namespace FyuuStudio.Runtime;

/// @brief Owns Studio's active C Runtime and its Renderer on the desktop UI thread.
internal sealed unsafe class StudioRuntime : IDisposable
{
	private Fyuu_Runtime* _runtime;
	private Fyuu_Renderer* _renderer;

	internal bool HasRenderer => _renderer is not null;

	/// @brief Initializes the process Runtime synchronously before the desktop event loop starts.
	internal StudioRuntime()
	{
		/// @brief The UTF-8 literal lives in static storage and remains valid for the native Runtime.
		var name = "FyuuStudio"u8;
		fixed (byte* applicationName = name)
		{
			var descriptor = new Fyuu_RuntimeDescriptor
			{
				application_name = new Fyuu_StringView { str = (sbyte*)applicationName, len = (nuint)name.Length },
				subsystems = (uint)(Fyuu_Subsystem.FYUU_SUBSYSTEM_ANIMATION | Fyuu_Subsystem.FYUU_SUBSYSTEM_PHYSICS)
			};
			sbyte* message = stackalloc sbyte[ErrorCapacity];
			var error = new Fyuu_ErrorBuffer { data = message, capacity = ErrorCapacity };
			Fyuu_Runtime* runtime = null;
			Check(NativeMethods.Fyuu_CreateRuntime(&descriptor, &runtime, &error), error);
			_runtime = runtime;
		}
	}

	/// @brief Creates the renderer device once with the options selected for this session.
	internal void EnsureRenderer(StartupOptions options)
	{
		ObjectDisposedException.ThrowIf(_runtime is null, this);
		if (_renderer is not null)
		{
			return;
		}
		var selection = options.DeviceSelection;
		sbyte* message = stackalloc sbyte[ErrorCapacity];
		var error = new Fyuu_ErrorBuffer { data = message, capacity = ErrorCapacity };
		Fyuu_Renderer* renderer = null;
		Check(NativeMethods.Fyuu_RendererCreate(options.Backend, &selection, &renderer, &error), error);
		_renderer = renderer;
	}

	/// @brief Queries the engine build's backend list without initializing an API or device.
	internal static bool IsBackendBuiltIn(Fyuu_RenderBackend backend)
	{
		sbyte* message = stackalloc sbyte[ErrorCapacity];
		var error = new Fyuu_ErrorBuffer { data = message, capacity = ErrorCapacity };
		bool builtIn = false;
		Check(NativeMethods.Fyuu_RenderBackendIsBuiltIn(backend, &builtIn, &error), error);
		return builtIn;
	}

	/// @brief Releases the editor renderer while keeping the shared Runtime available.
	internal void ReleaseRenderer()
	{
		if (_renderer is not null)
		{
			NativeMethods.Fyuu_RendererDestroy(_renderer, null);
			_renderer = null;
		}
	}

	public void Dispose()
	{
		ReleaseRenderer();
		if (_runtime is not null)
		{
			NativeMethods.Fyuu_DestroyRuntime(_runtime, null);
			_runtime = null;
		}
	}
}
