module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <array>

#include <shared_mutex>

#include <optional>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <boost/container/small_vector.hpp>
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/native/DawnNative.h>
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_instance;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :instance_dispatching;
import :webgpu_shared_handle;

namespace fyuu_rhi::webgpu {
	/** @brief Owns the borrowed sink list of one instance or logical device. */
	class SinkSystem {
		mutable std::shared_mutex m_mutex;
		boost::container::small_vector<log::Sink*, 4> m_sinks;

	public:
		static void Validate(std::span<log::Sink* const> sinks);
		void Rebind(std::span<log::Sink* const> sinks);
		void Unbind() noexcept;

		/** @note A sink must not rebind itself from inside its synchronous callback. */
		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;

#if !defined(__EMSCRIPTEN__)
		void SetDawnCallback(dawn::native::DawnInstanceDescriptor& descriptor) noexcept;
#endif // !defined(__EMSCRIPTEN__)

		void SetDeviceCallbacks(
		    wgpu::DeviceDescriptor& descriptor,
		    auto OnDeviceLost,
		    auto OnUncapturedError
		) {
#if defined(__EMSCRIPTEN__)
			constexpr auto mode = wgpu::CallbackMode::AllowSpontaneous;
#else
			constexpr auto mode = wgpu::CallbackMode::AllowProcessEvents;
#endif // defined(__EMSCRIPTEN__)
			descriptor.SetDeviceLostCallback(mode, OnDeviceLost, this);
			descriptor.SetUncapturedErrorCallback(OnUncapturedError, this);
		}
	};

	struct InstanceHeader {
		std::filesystem::path cache_directory;
		SinkSystem sinks{};
	};

	class Instance final : public WebGPUHandle<wgpu::Instance, InstanceHeader> {
	public:
		using WebGPUHandle::WebGPUHandle;

		[[nodiscard]] SinkSystem& GetSinkSystem() noexcept;
		[[nodiscard]] std::filesystem::path const& GetCacheDirectory() const noexcept;

		/** @brief Writes an instance diagnostic when the handle is nonempty. */
		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;

		/** @brief Logs a WebGPU Status failure and throws at the call site. */
		[[noreturn]] void LogAndThrow(
		    wgpu::Status result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Logs a WebGPU WaitStatus failure and throws at the call site. */
		[[noreturn]] void LogAndThrow(
		    wgpu::WaitStatus result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Logs a WebGPU RequestAdapterStatus failure and throws at the call site. */
		[[noreturn]] void LogAndThrow(
		    wgpu::RequestAdapterStatus result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Logs a WebGPU RequestDeviceStatus failure and throws at the call site. */
		[[noreturn]] void LogAndThrow(
		    wgpu::RequestDeviceStatus result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;
	};

	struct PhysicalDeviceHeader {
		Instance instance;
	};

	/** @brief Retains the parent instance alongside the native adapter. */
	class PhysicalDevice final : public WebGPUHandle<wgpu::Adapter, PhysicalDeviceHeader> {
	public:
		using WebGPUHandle::WebGPUHandle;

		[[nodiscard]] Instance GetInstance() const noexcept;
	};

	/** @brief Creates the native instance and binds the initial sinks. */
	[[nodiscard]] Instance CreateInstance(InstanceDescriptor const& descriptor);
} // namespace fyuu_rhi::webgpu

namespace fyuu_rhi {
	template <> struct EnumeratePhysicalDevices<webgpu::Instance> {
		webgpu::Instance const& instance;

		[[nodiscard]] std::array<webgpu::PhysicalDevice, 2> operator()() const;
	};

	template <> struct RebindSinks<webgpu::Instance> {
		webgpu::Instance& instance;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	template <> struct GetInfo<webgpu::PhysicalDevice> {
		webgpu::PhysicalDevice const& physical_device;

		details::PhysicalDeviceInfo operator()() const;
	};

	template <> struct GetCapabilities<webgpu::PhysicalDevice> {
		webgpu::PhysicalDevice const& physical_device;

		details::PhysicalDeviceCapabilities operator()() const noexcept;
	};

	template <> struct GetMeshShaderLimits<webgpu::PhysicalDevice> {
		webgpu::PhysicalDevice const& physical_device;

		std::optional<details::MeshShaderLimits> operator()() const noexcept;
	};
} // namespace fyuu_rhi
