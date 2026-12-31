module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <cstdint>

#include <atomic>

#include <string_view>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <boost/scope/defer.hpp>
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_logical_device;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance_dispatching;
import :webgpu_shared_handle;
import :webgpu_instance;
import :cache_disk;

namespace fyuu_rhi::webgpu {
	/** @brief All handles for one device share its native-call synchronization. */
	enum class DeviceAccess : std::uint32_t { Concurrent, Idle, Busy };

	struct LogicalDeviceHeader {
		Instance instance;
		mutable std::atomic<DeviceAccess> access;
		mutable cache::DiskCache disk_cache{instance.GetCacheDirectory()};
		SinkSystem sinks{};
	};

	/** @brief Shares one native device, cache, synchronization state and sink list. */
	class LogicalDevice final : public WebGPUHandle<wgpu::Device, LogicalDeviceHeader> {
	public:
		using WebGPUHandle::WebGPUHandle;

		[[nodiscard]] Instance GetInstance() const noexcept;

		[[nodiscard]] cache::DiskCache& GetDiskCache() const noexcept;

		void RebindSinks(std::span<log::Sink* const> sinks);

		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;

		/** @brief Logs a WebGPU ErrorType failure and throws at the call site. */
		[[noreturn]] void LogAndThrow(
		    wgpu::ErrorType result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Logs a WebGPU Status failure and throws at the call site. */
		[[noreturn]] void LogAndThrow(
		    wgpu::Status result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Logs a WebGPU PopErrorScopeStatus failure and throws at the call site. */
		[[noreturn]] void LogAndThrow(
		    wgpu::PopErrorScopeStatus result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		template <class... Args>
		void WriteLog(
		    log::Level level,
		    std::source_location const& location,
		    std::format_string<Args...> format,
		    Args&&... args
		) const noexcept {
			try {
				WriteLog(level, std::format(format, std::forward<Args>(args)...), location);
			} catch (...) {
				/// @brief Preserve the operation result if formatting fails.
			}
		}

		/** @brief Serializes native calls only when Dawn does not synchronize this device. */
		decltype(auto) WithDevice(auto const& Invoke) const {
			if (!*this) {
				throw std::logic_error("Cannot access an empty WebGPU logical device");
			}
			auto& state = GetHeader().access;
			if (state.load(std::memory_order_relaxed) == DeviceAccess::Concurrent) {
				return Invoke(Get());
			}
			while (state.exchange(DeviceAccess::Busy, std::memory_order_acquire) == DeviceAccess::Busy) {
				state.wait(DeviceAccess::Busy, std::memory_order_relaxed);
			}
			boost::scope::defer_guard release{[&state]() noexcept {
				state.store(DeviceAccess::Idle, std::memory_order_release);
				state.notify_one();
			}};
			return Invoke(Get());
		}
	};
} // namespace fyuu_rhi::webgpu

namespace fyuu_rhi {
	template <> struct RebindSinks<webgpu::LogicalDevice> {
		webgpu::LogicalDevice& native;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	template <> struct CreateLogicalDevice<webgpu::PhysicalDevice> {
		webgpu::PhysicalDevice const& physical_device;

		[[nodiscard]] webgpu::LogicalDevice operator()(
		    std::span<log::Sink* const> sinks = {}
		) const;
	};
} // namespace fyuu_rhi
