module;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <utility>

#include <vector>

#include <cstdint>

#include <shared_mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <boost/container/small_vector.hpp>
#include <vulkan/vulkan.h>
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#if defined(__linux__) && !defined(__ANDROID__)
#undef False
#undef None
#undef True
#endif // defined(__linux__) && !defined(__ANDROID__)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi:vulkan_instance;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :core;
import :instance;
import :instance_dispatching;

namespace fyuu_rhi::vulkan {

	/** @brief Routes synchronous diagnostics within one native Vulkan instance.
	 * @note Sinks are borrowed. A writer holds a shared lock through WriteLog, so a sink
	 * must not rebind or detach itself from this system during its callback.
	 */
	class SinkSystem {
		struct Binding {
			/// @brief Zero identifies the instance. Device keys match Vulkan's objectHandle.
			std::uint64_t device;
			log::Sink* sink;
		};

		mutable std::shared_mutex m_mutex;
		/// @brief Sink registrations can grow beyond their inline storage.
		boost::container::small_vector<Binding, 4> m_bindings;

		/** @brief Remove only the selected registration while holding the exclusive lock. */
		void Erase(std::uint64_t key) noexcept;

	public:
		SinkSystem() = default;

		/** @brief Transfers sink registrations before the factory publishes the instance. */
		SinkSystem(SinkSystem&& other);

		/** @brief Use the debug callback's 64-bit handle encoding without dereferencing a device. */
		static std::uint64_t DeviceKey(vk::Device device) noexcept;

		/** @brief Replaces one owner's list only after validation and capacity growth succeed. */
		void Rebind(vk::Device device, std::span<log::Sink* const> sinks);

		/** @brief Waits for all writes using this registration before releasing its sink pointers. */
		void Unbind(vk::Device device) noexcept;

		/** @brief Delivers a message to one exact registration without falling back to another owner. */
		void WriteLog(
		    std::uint64_t device,
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Writes diagnostics before the native handle is available. */
		template <class... Args>
		void WriteLog(
		    log::Level level,
		    std::source_location const& location,
		    std::format_string<Args...> format,
		    Args&&... args
		) const noexcept {
			try {
				WriteLog(0, level, std::format(format, std::forward<Args>(args)...), location);
			} catch (...) {
				/// @brief Preserve the original creation failure.
			}
		}
	};

	/** @brief Instance capabilities needed to resolve device extension dependencies. */
	struct InstanceCapabilities {
		std::uint32_t api_version{};
		bool properties2{};
		bool surface_capabilities2{};
		bool surface_maintenance1_khr{};
		bool surface_maintenance1_ext{};
	};

	/** @brief Keeps the dispatcher and the regular debug messenger's sink storage with the instance. */
	struct InstanceHeader {
		vk::detail::DispatchLoaderDynamic dispatcher;
		mutable SinkSystem sinks;
		std::filesystem::path cache_directory;
		InstanceCapabilities capabilities;

		/** @brief Vulkan-Hpp invokes this before releasing the last reference's control block. */
		static void internalDestroy(InstanceHeader const& header, vk::Instance instance) noexcept;
	};

	/** @brief Shares the native instance independently of the host's sink registration. */
	class InstanceHandle final
	    : public vk::SharedHandleBase<vk::Instance, InstanceHeader, InstanceHeader> {
		using Base = vk::SharedHandleBase<vk::Instance, InstanceHeader, InstanceHeader>;

		/** @brief Restricts adoption to native creation, which initializes the dispatcher
		 * and destroys the handle if constructing the shared control block fails.
		 */
		friend InstanceHandle CreateNativeInstance(
		    vk::InstanceCreateInfo const& info,
		    InstanceHeader&& header
		);
		InstanceHandle(vk::Instance instance, InstanceHeader&& header);

	public:
		InstanceHandle() = default;

		[[nodiscard]] vk::detail::DispatchLoaderDynamic const& GetDispatcher() const noexcept;

		[[nodiscard]] SinkSystem& GetSinkSystem() const noexcept;

		/** @brief Writes instance diagnostics without interrupting Vulkan operations. */
		template <class... Args>
		void WriteLog(
		    log::Level level,
		    std::source_location const& location,
		    std::format_string<Args...> format,
		    Args&&... args
		) const noexcept {
			if (!get()) {
				return;
			}
			try {
				GetSinkSystem().WriteLog(
				    0,
				    level,
				    std::format(format, std::forward<Args>(args)...),
				    location
				);
			} catch (...) {
				/// @brief Preserve the result of the Vulkan operation.
			}
		}

		/** @brief Logs an instance or physical device failure and throws its Vulkan error. */
		[[noreturn]] void LogAndThrow(
		    vk::Result result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		[[nodiscard]] std::filesystem::path const& GetCacheDirectory() const noexcept;

		[[nodiscard]] InstanceCapabilities const& GetCapabilities() const noexcept;
	};

	/** @brief Keeps the instance, its dispatcher and callback target alive until the messenger is gone. */
	class DebugUtilsMessenger final
	    : public vk::
	          SharedHandleBase<vk::DebugUtilsMessengerEXT, InstanceHandle, DebugUtilsMessenger> {
		using Base =
		    vk::SharedHandleBase<vk::DebugUtilsMessengerEXT, InstanceHandle, DebugUtilsMessenger>;

	public:
		/** @brief Creates a debug messenger and retains its parent instance. */
		explicit DebugUtilsMessenger(InstanceHandle const& instance);

		[[nodiscard]] InstanceHandle GetInstance() const noexcept;

		static void internalDestroy(
		    InstanceHandle const& parent,
		    vk::DebugUtilsMessengerEXT messenger
		) noexcept;
	};

	using Instance = std::variant<InstanceHandle, DebugUtilsMessenger>;

	/** @brief Returns the shared instance retained by either owner, or an empty handle. */
	[[nodiscard]] InstanceHandle GetInstance(Instance const& parent) noexcept;
	/** @brief Resolves device extension prerequisites against the parent instance and core API. */
	struct DeviceExtensionSupport {
		std::vector<vk::ExtensionProperties> available;
		InstanceCapabilities instance;
		std::uint32_t api_version;

		[[nodiscard]] bool Has(std::string_view name) const noexcept;

		[[nodiscard]] bool SupportsSpirv14() const noexcept;

		[[nodiscard]] bool SupportsAccelerationStructure() const noexcept;
	};

	/** @brief A Vulkan adapter that retains its instance and optional debug messenger. */
	struct PhysicalDevice {
		vk::PhysicalDevice impl;
		Instance parent;

		/** @brief Validates the adapter and its parent before querying Vulkan. */
		[[nodiscard]] vk::detail::DispatchLoaderDynamic const& GetDispatcher() const;

		/** @brief Limits core commands to the version supported by both instance and adapter. */
		[[nodiscard]] std::uint32_t EffectiveApiVersion(
		    vk::PhysicalDeviceProperties const& properties
		) const;

		[[nodiscard]] DeviceExtensionSupport QueryExtensionSupport(
		    vk::PhysicalDeviceProperties const& properties
		) const;
	};

	/** @brief Creates the native instance and installs its debug messenger when available. */
	[[nodiscard]] Instance CreateInstance(InstanceDescriptor const& descriptor);
} // namespace fyuu_rhi::vulkan

namespace fyuu_rhi {
	/** @brief Enumerates native handles together with the owner that keeps them valid. */
	template <> struct EnumeratePhysicalDevices<vulkan::Instance> {
		vulkan::Instance const& instance;

		[[nodiscard]] std::vector<vulkan::PhysicalDevice> operator()() const;
	};

	template <> struct RebindSinks<vulkan::Instance> {
		vulkan::Instance& instance;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	template <> struct GetInfo<vulkan::PhysicalDevice> {
		vulkan::PhysicalDevice const& physical_device;

		details::PhysicalDeviceInfo operator()() const;
	};

	template <> struct GetCapabilities<vulkan::PhysicalDevice> {
		vulkan::PhysicalDevice const& physical_device;

		details::PhysicalDeviceCapabilities operator()() const;
	};

	template <> struct GetMeshShaderLimits<vulkan::PhysicalDevice> {
		vulkan::PhysicalDevice const& physical_device;

		std::optional<details::MeshShaderLimits> operator()() const;
	};
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
