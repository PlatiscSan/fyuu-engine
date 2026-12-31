module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:execution_dispatching;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :execution;

namespace fyuu_rhi {
	/** @brief Unmatched command bindings leave the native binding store unchanged. */
	template <class NativeBindings, class NativeObject> struct AppendCommandBinding {
		NativeBindings& bindings;

		void operator()(std::size_t, NativeObject const&) const {
		}
	};

#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/**
	 * @brief Enqueues an operation for completion by the selected backend's shared poller.
	 * @note Copy the readback selection before returning. The operation owns the scheduler,
	 * bindings and batches until notification. Check cancellation before GPU submission.
	 * @note Throw only before accepting the operation. Once accepted, detach it from the
	 * poller before notifying the receiver exactly once. Notification may destroy the operation.
	 */
	template <class NativeScheduler, class NativeBindings>
	struct EnqueueOperation {
		void operator()(
		    execution::details::IOperation*,
		    NativeScheduler const&,
		    NativeBindings const&,
		    std::span<execution::details::ExecutionBatch const>,
		    std::optional<execution::ReadbackOutput> const&
		) const {
			throw std::logic_error("No backend supports this scheduler and execution plan");
		}
	};
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
} // namespace fyuu_rhi
