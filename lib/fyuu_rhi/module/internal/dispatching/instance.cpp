module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)
module fyuu_rhi:instance_dispatching;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;

namespace fyuu_rhi {
	/** @brief Selects the adapter enumeration for the native instance type. */
	template <class NativeInstance> struct EnumeratePhysicalDevices {
		struct DummyPhysicalDevice {};
		NativeInstance const& instance;
		DummyPhysicalDevice operator()() const {
		}
	};

	/** @brief Replaces the diagnostics of one native instance. */
	template <class NativeInstance> struct RebindSinks {
		NativeInstance& instance;
		void operator()() const {
		}
	};

	/** @brief Queries the adapter's identity and dedicated memory. */
	template <class NativePhysicalDevice> struct GetInfo {
		NativePhysicalDevice const& physical_device;
		details::PhysicalDeviceInfo operator()() const {
		}
	};

	/** @brief Queries optional features supported by the adapter. */
	template <class NativePhysicalDevice> struct GetCapabilities {
		NativePhysicalDevice const& physical_device;
		details::PhysicalDeviceCapabilities operator()() const {
		}
	};

	/** @brief Queries mesh and task shader limits when available. */
	template <class NativePhysicalDevice> struct GetMeshShaderLimits {
		NativePhysicalDevice const& physical_device;
		std::optional<details::MeshShaderLimits> operator()() const {
		}
	};

	/** @brief Creates a backend logical device from its native physical device. */
	template <class NativePhysicalDevice> struct CreateLogicalDevice {
		struct DummyLogicalDevice {};
		NativePhysicalDevice const& physical_device;

		[[nodiscard]] DummyLogicalDevice operator()(std::span<log::Sink* const> sinks = {}) const {
			return {};
		}
	};

} // namespace fyuu_rhi
