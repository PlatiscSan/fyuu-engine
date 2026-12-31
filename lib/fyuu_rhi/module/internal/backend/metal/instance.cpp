module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <vector>

#include <cstdint>

#include <system_error>

#include <optional>

#include <string_view>

#include <filesystem>

#include <source_location>
#include <span>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#endif // defined(__APPLE__)

module fyuu_rhi:metal_instance;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :instance_dispatching;
import :metal_shared_handle;

namespace fyuu_rhi::metal {
	using Instance = NS::SharedPtr<NS::Object>;

	/** @brief Copies share both the native device and one instance registration. */
	class PhysicalDevice final : private SharedHandle<MTL::Device, NoHeader, InstanceRegistration> {
	public:
		PhysicalDevice(Instance const& instance, NS::SharedPtr<MTL::Device>&& device);

		/** @brief Acquire the originating instance while its registration is still held. */
		[[nodiscard]] Instance GetInstance() const;
		[[nodiscard]] NS::SharedPtr<MTL::Device> GetDevice() const noexcept;
	};

	/** @brief Adopt the retained Objective-C instance and its initial diagnostic bindings. */
	[[nodiscard]] Instance CreateInstance(InstanceDescriptor const& descriptor);

	/** @brief Return the ID shared by all handles to this instance, or zero for an empty handle. */
	[[nodiscard]] std::uint64_t GetInstanceID(Instance const& instance) noexcept;

	/** @brief Borrow the immutable cache directory for the lifetime of the instance. */
	[[nodiscard]] std::filesystem::path const& GetCacheDirectory(Instance const& instance) noexcept;

	/**
	 * @brief Calls each sink before returning. Rebinding waits for active callbacks to finish.
	 */
	void WriteLog(
	    Instance const& instance,
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location = std::source_location::current()
	) noexcept;

	[[nodiscard]] std::system_error MakeSystemError(NS::Error const* error, std::string_view operation);

	/** @brief Log the failed operation and throw std::system_error with available native details. */
	[[noreturn]] void LogAndThrow(
	    Instance const& instance,
	    NS::Error const* error,
	    std::string_view operation,
	    std::source_location const& location = std::source_location::current()
	);
} // namespace fyuu_rhi::metal

namespace fyuu_rhi {
	template <> struct EnumeratePhysicalDevices<metal::Instance> {
		metal::Instance const& instance;

		/** @brief Preserve Metal's native order and retain each borrowed array member. */
		[[nodiscard]] std::vector<metal::PhysicalDevice> operator()() const;
	};

	template <> struct GetInfo<metal::PhysicalDevice> {
		metal::PhysicalDevice const& physical_device;

		/** @brief Copy the device name and leave unavailable PCI IDs and VRAM size unset. */
		[[nodiscard]] details::PhysicalDeviceInfo operator()() const;
	};

	template <> struct GetCapabilities<metal::PhysicalDevice> {
		metal::PhysicalDevice const& physical_device;

		/** @brief Report only optional features implemented by the Metal backend. */
		[[nodiscard]] details::PhysicalDeviceCapabilities operator()() const noexcept;
	};

	template <> struct GetMeshShaderLimits<metal::PhysicalDevice> {
		metal::PhysicalDevice const& physical_device;

		/** @brief No mesh pipeline is exposed by the Metal backend. */
		[[nodiscard]] std::optional<details::MeshShaderLimits> operator()() const noexcept;
	};

	template <> struct RebindSinks<metal::Instance> {
		metal::Instance& instance;

		/** @brief Validate the replacement before changing any active bindings. */
		void operator()(std::span<log::Sink* const> sinks) const;
	};
} // namespace fyuu_rhi
#endif // defined(__APPLE__)
