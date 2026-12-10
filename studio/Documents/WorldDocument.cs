#nullable enable

using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using FyuuStudio.Interop;
using static FyuuStudio.Interop.NativeResult;

namespace FyuuStudio.Documents;

internal sealed class WorldDocument : IDisposable
{
	private unsafe Fyuu_World* _world;
	private byte[]? _editorData;

	internal string? FilePath { get; set; }
	internal string Name => FilePath is null ? "Untitled World" : Path.GetFileNameWithoutExtension(FilePath);

	private WorldDocument(string? path)
	{
		FilePath = path;
	}

	/// @brief Creates or loads a World in Studio's active Runtime.
	internal static unsafe WorldDocument Create(string? path, byte[]? archive)
	{
		var document = new WorldDocument(path);
		sbyte* message = stackalloc sbyte[ErrorCapacity];
		var error = new Fyuu_ErrorBuffer { data = message, capacity = ErrorCapacity };

		try
		{
			Fyuu_World* world = null;
			if (archive is null)
			{
				var descriptor = new Fyuu_WorldDescriptor { chunk_size = 32 };
				descriptor.gravity[2] = -9.81f;
				descriptor.environment.hemisphere.sky_radiance[0] = 0.35f;
				descriptor.environment.hemisphere.sky_radiance[1] = 0.45f;
				descriptor.environment.hemisphere.sky_radiance[2] = 0.65f;
				Check(NativeMethods.Fyuu_WorldCreate(&descriptor, &world, &error), error);
				document._world = world;
			}
			else
			{
				fixed (byte* bytes = archive)
				{
					Check(NativeMethods.Fyuu_WorldDeserialize(bytes, (nuint)archive.Length, 1, &world, &error), error);
				}
				document._world = world;

				Fyuu_WorldData* editorData = null;
				Check(NativeMethods.Fyuu_WorldTakeEditorData(world, &editorData, &error), error);
				if (editorData is not null)
				{
					document._editorData = CopyWorldData(editorData);
				}
			}

			return document;
		}
		catch
		{
			document.Dispose();
			throw;
		}
	}

	internal unsafe Task<byte[]> SerializeAsync()
	{
		var completion = new TaskCompletionSource<byte[]>(TaskCreationOptions.RunContinuationsAsynchronously);
		var context = GCHandle.Alloc(completion);
		sbyte* message = stackalloc sbyte[ErrorCapacity];
		var error = new Fyuu_ErrorBuffer { data = message, capacity = ErrorCapacity };

		try
		{
			fixed (byte* editorData = _editorData)
			{
				Check(NativeMethods.Fyuu_WorldSerialize(
					_world, editorData, (nuint)(_editorData?.Length ?? 0),
					&OnSerialized, (void*)GCHandle.ToIntPtr(context), &error), error);
			}

			return completion.Task;
		}
		catch
		{
			context.Free();
			throw;
		}
	}

	[UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
	private static unsafe void OnSerialized(Fyuu_WorldSerialization* operation, void* userData)
	{
		var context = GCHandle.FromIntPtr((IntPtr)userData);
		var completion = (TaskCompletionSource<byte[]>)context.Target!;
		try
		{
			Fyuu_WorldData* data = null;
			sbyte* message = stackalloc sbyte[ErrorCapacity];
			var error = new Fyuu_ErrorBuffer { data = message, capacity = ErrorCapacity };
			try
			{
				Check(NativeMethods.Fyuu_WorldSerializationGetResult(operation, &data, &error), error);
			}
			finally
			{
				NativeMethods.Fyuu_WorldSerializationDestroy(operation, null);
			}

			completion.SetResult(CopyWorldData(data));
		}
		catch (Exception exception)
		{
			completion.TrySetException(exception);
		}
		finally
		{
			context.Free();
		}
	}

	/// @brief Copies owned World bytes before releasing their native buffer.
	private static unsafe byte[] CopyWorldData(Fyuu_WorldData* data)
	{
		try
		{
			byte* bytes = null;
			nuint length = 0;
			sbyte* message = stackalloc sbyte[ErrorCapacity];
			var error = new Fyuu_ErrorBuffer { data = message, capacity = ErrorCapacity };
			Check(NativeMethods.Fyuu_WorldDataGetBytes(data, &bytes, &length, &error), error);
			return new ReadOnlySpan<byte>(bytes, checked((int)length)).ToArray();
		}
		finally
		{
			NativeMethods.Fyuu_WorldDataDestroy(data, null);
		}
	}

	public unsafe void Dispose()
	{
		if (_world is not null)
		{
			NativeMethods.Fyuu_WorldDestroy(_world, null);
			_world = null;
		}
	}
}
