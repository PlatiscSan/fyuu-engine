module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <vector>

#include <shared_mutex>

#include <string_view>

#include <source_location>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#endif // defined(__APPLE__)

module fyuu_rhi:metal_logical_device;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :execution;
import :instance_dispatching;
import :metal_shared_handle;
import :metal_instance;

namespace fyuu_rhi::metal {
	/**
	 * @brief Stores the instance and log sinks on the graphics queue so all device copies see log changes.
	 */
	struct LogicalDeviceHeader {
		Instance instance;
		std::vector<log::Sink*> sinks;
		mutable std::shared_mutex mutex{};
	};

	struct LogicalDeviceChild {
		NS::SharedPtr<MTL::CommandQueue> compute;
		NS::SharedPtr<MTL::CommandQueue> transfer;
	};

	class LogicalDevice final
	    : public SharedHandle<MTL::CommandQueue, LogicalDeviceHeader, LogicalDeviceChild> {
	public:
		using SharedHandle::SharedHandle;

		[[nodiscard]] NS::SharedPtr<MTL::Device> GetDevice() const noexcept;
		[[nodiscard]] NS::SharedPtr<MTL::CommandQueue> GetQueue(execution::QueueType type) const;
		[[nodiscard]] Instance GetInstance() const noexcept;

		/** @brief Replace the bindings after all active deliveries finish. */
		void RebindSinks(std::span<log::Sink* const> sinks);

		[[noreturn]] void LogAndThrow(
		    NS::Error const* error,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/**
		 * @brief Calls the current sinks while holding a read lock.
		 * Rebinding from Write() would wait for the same callback to finish.
		 */
		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;
	};
} // namespace fyuu_rhi::metal

namespace fyuu_rhi {
	template <> struct CreateLogicalDevice<metal::PhysicalDevice> {
		metal::PhysicalDevice const& physical_device;

		/**
		 * @brief Creates separate queues for drawing, computation and data transfers.
		 */
		[[nodiscard]] metal::LogicalDevice operator()(std::span<log::Sink* const> sinks = {}) const;
	};

	template <> struct RebindSinks<metal::LogicalDevice> {
		metal::LogicalDevice& native;

		void operator()(std::span<log::Sink* const> sinks) const;
	};
} // namespace fyuu_rhi
#endif // defined(__APPLE__)
