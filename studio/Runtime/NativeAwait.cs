using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;

namespace FyuuStudio.Runtime;

/// @brief Converts one native completion notification into a managed Task without occupying a waiting thread.
internal static class NativeAwait
{
    private interface ICompletion { void Complete(nint operation); }

    /// @brief The actual task completion source owns result conversion and native operation retirement.
    private sealed class Completion<T>(Func<nint, T> Read, Action<nint> Destroy, Action? Notify)
        : TaskCompletionSource<T>(TaskCreationOptions.RunContinuationsAsynchronously), ICompletion
    {
        public void Complete(nint operation)
        {
            try
            {
                T result;
                try { result = Read(operation); }
                finally { Destroy(operation); }
                TrySetResult(result);
            }
            catch (Exception error) { TrySetException(error); }
            finally { Notify?.Invoke(); }
        }
    }

    /// @brief Roots the managed task until native delivery; start failure guarantees no callback or operation.
    internal static unsafe Task<T> Start<T>(Func<nint, nint, nint, FyuuResult> Start, Func<nint, T> Read, Action<nint> Destroy, Action? Notify = null)
    {
        var completion = new Completion<T>(Read, Destroy, Notify);
        var registration = GCHandle.Alloc(completion);
        try
        {
            var callback = (nint)(delegate* unmanaged[Cdecl]<nint, nint, void>)&Completed;
            NativeCall.Check(Error => Start(callback, GCHandle.ToIntPtr(registration), Error));
        }
        catch (Exception error)
        {
            registration.Free();
            completion.TrySetException(error);
            Notify?.Invoke();
        }
        return completion.Task;
    }

    /// @brief Native code supplies its real operation pointer even when delivery precedes the start call's return.
    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvCdecl)])]
    private static void Completed(nint operation, nint context)
    {
        var registration = GCHandle.FromIntPtr(context);
        try { ((ICompletion)registration.Target!).Complete(operation); }
        finally { registration.Free(); }
    }
}
