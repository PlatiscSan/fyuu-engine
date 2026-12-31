module;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <string>

#include <cstdint>
#if defined(__linux__) && !defined(__ANDROID__)
#include <initializer_list>
#endif // defined(__linux__) && !defined(__ANDROID__)
#include <type_traits>

#include <array>

#include <mutex>

#include <shared_mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <ranges>
#include <span>

#include <format>

#if defined(__cpp_lib_inplace_vector)
#include <inplace_vector>
#endif // defined(__cpp_lib_inplace_vector)
#endif // !defined(__cpp_lib_modules)
#include <boost/container/small_vector.hpp>
#include <boost/scope/scope_fail.hpp>
#if !defined(NDEBUG)
#include <boost/scope/scope_exit.hpp>
#endif // !defined(NDEBUG)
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

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :core;
import :instance;
import :cache_directory;
import :instance_dispatching;
import :vulkan_instance;
import :vulkan_utility;

#if defined(FYUU_RHI_USE_VULKAN_HEADER)
extern "C++" {
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE
}
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)

namespace {
	/** @brief Resolves explicit device identity, or a message containing only instance-level objects.
	 * @note Validation layers may omit the device. An unclassified message must never reach
	 * another device's sinks or silently become an instance diagnostic.
	 */
	std::optional<std::uint64_t> MessageTarget(
	    vk::DebugUtilsMessengerCallbackDataEXT const& data
	) noexcept {
		if (!data.pObjects || data.objectCount == 0) {
			return std::nullopt;
		}
		std::uint64_t device = 0;
		bool instance_only = true;
		for (auto const& object : std::span(data.pObjects, data.objectCount)) {
			if (object.objectType == vk::ObjectType::eDevice) {
				if (!object.objectHandle || (device && device != object.objectHandle)) {
					return std::nullopt;
				}
				device = object.objectHandle;
			} else if (
			    object.objectType != vk::ObjectType::eInstance &&
			    object.objectType != vk::ObjectType::ePhysicalDevice &&
			    object.objectType != vk::ObjectType::eSurfaceKHR &&
			    object.objectType != vk::ObjectType::eDebugUtilsMessengerEXT
			) {
				instance_only = false;
			}
		}
		if (!device && !instance_only) {
			return std::nullopt;
		}
		return device;
	}

	/** @brief Formats and delivers a diagnostic to its selected sink registration. */
	void WriteDebugMessage(
	    fyuu_rhi::vulkan::SinkSystem* sinks,
	    std::uint64_t target,
	    vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
	    vk::DebugUtilsMessageTypeFlagsEXT types,
	    vk::DebugUtilsMessengerCallbackDataEXT const* data
	) noexcept {
		using fyuu_rhi::log::Level;
		using Severity = vk::DebugUtilsMessageSeverityFlagBitsEXT;
		using Type = vk::DebugUtilsMessageTypeFlagBitsEXT;
		auto const level = severity == Severity::eError ? Level::Error :
		    severity == Severity::eWarning              ? Level::Warning :
		    severity == Severity::eInfo                 ? Level::Info :
		                                                  Level::Debug;
		try {
			auto const message = std::format(
			    "Vulkan [{}{}{}] {} ({}): {}",
			    types & Type::eGeneral ? "General" : "",
			    types & Type::eValidation ? "Validation" : "",
			    types & Type::ePerformance ? "Performance" : "",
			    data->pMessageIdName ? data->pMessageIdName : "Unknown",
			    data->messageIdNumber,
			    data->pMessage ? data->pMessage : ""
			);
			sinks->WriteLog(target, level, message);
		} catch (...) {
			/// @brief Exceptions must never escape the Vulkan callback boundary.
		}
	}

#if !defined(NDEBUG)
	constinit thread_local fyuu_rhi::vulkan::SinkSystem* s_instance_lifecycle_sinks = nullptr;

	/** @brief Vulkan invokes lifecycle callbacks on the thread making the native call. */
	decltype(auto) WithInstanceLifecycleSinks(
	    fyuu_rhi::vulkan::SinkSystem* sinks,
	    auto const& Invoke
	) noexcept(noexcept(Invoke())) {
		boost::scope::scope_exit restore_sinks{
		    [previous = std::exchange(s_instance_lifecycle_sinks, sinks)]() noexcept {
			    s_instance_lifecycle_sinks = previous;
		    }
		};
		return Invoke();
	}

	/** @brief Routes instance creation and destruction messages even without an object handle. */
	VKAPI_ATTR vk::Bool32 VKAPI_CALL InstanceLifecycleDebugCallback(
	    vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
	    vk::DebugUtilsMessageTypeFlagsEXT types,
	    vk::DebugUtilsMessengerCallbackDataEXT const* data,
	    void*
	) noexcept {
		if (s_instance_lifecycle_sinks && data) {
			WriteDebugMessage(s_instance_lifecycle_sinks, 0, severity, types, data);
		}
		return vk::False;
	}
#endif // !defined(NDEBUG)

	/** @brief Routes messenger diagnostics to the instance or device identified by the objects. */
	VKAPI_ATTR vk::Bool32 VKAPI_CALL DebugCallback(
	    vk::DebugUtilsMessageSeverityFlagBitsEXT severity,
	    vk::DebugUtilsMessageTypeFlagsEXT types,
	    vk::DebugUtilsMessengerCallbackDataEXT const* data,
	    void* user_data
	) noexcept {
		if (!user_data || !data) {
			return vk::False;
		}
		if (auto const target = MessageTarget(*data)) {
			WriteDebugMessage(
			    static_cast<fyuu_rhi::vulkan::SinkSystem*>(user_data),
			    *target,
			    severity,
			    types,
			    data
			);
		}
		return vk::False;
	}

	/** @brief Selects the message severities and types for a debug callback registration. */
	constexpr vk::DebugUtilsMessengerCreateInfoEXT DebugInfo(
	    decltype(vk::DebugUtilsMessengerCreateInfoEXT::pfnUserCallback) Callback,
	    fyuu_rhi::vulkan::SinkSystem* sinks
	) {
		using Severity = vk::DebugUtilsMessageSeverityFlagBitsEXT;
		using Type = vk::DebugUtilsMessageTypeFlagBitsEXT;
		return {
		    {},
		    Severity::eVerbose | Severity::eInfo | Severity::eWarning | Severity::eError,
		    Type::eGeneral | Type::eValidation | Type::ePerformance,
		    Callback,
		    sinks
		};
	}
} // namespace

namespace {

	fyuu_rhi::details::PhysicalDeviceInfo::Type GetPhysicalDeviceType(
	    vk::PhysicalDeviceType type
	) noexcept {
		using Type = fyuu_rhi::details::PhysicalDeviceInfo::Type;
		switch (type) {
			case vk::PhysicalDeviceType::eDiscreteGpu:
				return Type::DiscreteGPU;
			case vk::PhysicalDeviceType::eIntegratedGpu:
				return Type::IntegratedGPU;
			case vk::PhysicalDeviceType::eVirtualGpu:
				return Type::Virtual;
			case vk::PhysicalDeviceType::eCpu:
				return Type::CPU;
			default:
				return Type::Unknown;
		}
	}
} // namespace

namespace fyuu_rhi::vulkan {
	void SinkSystem::Erase(std::uint64_t key) noexcept {
		auto const removed = std::ranges::remove(m_bindings, key, &Binding::device);
		m_bindings.erase(removed.begin(), removed.end());
	}

	SinkSystem::SinkSystem(SinkSystem&& other) : m_bindings(std::move(other.m_bindings)) {
	}

	std::uint64_t SinkSystem::DeviceKey(vk::Device device) noexcept {
		return device ? reinterpret_cast<std::uint64_t>(static_cast<VkDevice>(device)) : 0;
	}

	void SinkSystem::Rebind(vk::Device device, std::span<log::Sink* const> sinks) {
		for (auto it = sinks.begin(); it != sinks.end(); ++it) {
			if (!*it || std::find(sinks.begin(), it, *it) != it) {
				throw std::invalid_argument("Vulkan sinks must be non-null and distinct");
			}
		}

		auto const key = DeviceKey(device);
		std::unique_lock lock(m_mutex);
		auto const retained = m_bindings.size() -
		    static_cast<std::size_t>(std::ranges::count(m_bindings, key, &Binding::device));
		if (sinks.size() > m_bindings.max_size() - retained) {
			throw std::length_error("Too many Vulkan sinks");
		}
		m_bindings.reserve(retained + sinks.size());
		Erase(key);
		for (auto* sink : sinks) {
			m_bindings.push_back({key, sink});
		}
	}

	void SinkSystem::Unbind(vk::Device device) noexcept {
		std::unique_lock lock(m_mutex);
		Erase(DeviceKey(device));
	}

	void SinkSystem::WriteLog(
	    std::uint64_t device,
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const {
		std::shared_lock lock(m_mutex);
		for (auto const& binding : m_bindings) {
			if (binding.device == device) {
				binding.sink->Write(level, message, location);
			}
		}
	}

	void InstanceHeader::internalDestroy(
	    InstanceHeader const& header,
	    vk::Instance instance
	) noexcept {
#if !defined(NDEBUG)
		WithInstanceLifecycleSinks(&header.sinks, [&]() noexcept {
			instance.destroy(nullptr, header.dispatcher);
		});
#else
		instance.destroy(nullptr, header.dispatcher);
#endif // !defined(NDEBUG)
	}

	InstanceHandle::InstanceHandle(vk::Instance instance, InstanceHeader&& header) :
	    Base(instance, std::move(header)) {
	}

	vk::detail::DispatchLoaderDynamic const& InstanceHandle::GetDispatcher() const noexcept {
		return getHeader().dispatcher;
	}

	SinkSystem& InstanceHandle::GetSinkSystem() const noexcept {
		return getHeader().sinks;
	}

	void InstanceHandle::LogAndThrow(
	    vk::Result result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		vk::SystemError error{vk::make_error_code(result), std::string{operation}};
		WriteLog(
		    log::Level::Error,
		    location,
		    "Vulkan (VkResult {}): {}",
		    static_cast<int>(result),
		    error.what()
		);
		throw error;
	}

	std::filesystem::path const& InstanceHandle::GetCacheDirectory() const noexcept {
		return getHeader().cache_directory;
	}

	InstanceCapabilities const& InstanceHandle::GetCapabilities() const noexcept {
		return getHeader().capabilities;
	}

	/** @brief Creates the native handle and adopts it with its initialized dispatcher. */
	[[nodiscard]] InstanceHandle CreateNativeInstance(
	    vk::InstanceCreateInfo const& info,
	    InstanceHeader&& header
	) {
		boost::scope::scope_fail log_failure{[&header]() noexcept {
			header.sinks.WriteLog(
			    log::Level::Error,
			    std::source_location::current(),
			    "Vulkan instance creation failed"
			);
		}};
#if !defined(NDEBUG)
		auto const handle = WithInstanceLifecycleSinks(&header.sinks, [&] {
			return vk::createInstance(info);
		});
#else
		auto const handle = vk::createInstance(info);
#endif // !defined(NDEBUG)
		header.dispatcher.init(handle, vkGetInstanceProcAddr);
		boost::scope::scope_fail destroy_instance{[&]() noexcept {
			InstanceHeader::internalDestroy(header, handle);
		}};
		return InstanceHandle{handle, std::move(header)};
	}

	DebugUtilsMessenger::DebugUtilsMessenger(InstanceHandle const& instance) :
	    Base([&instance] {
		    boost::scope::scope_fail log_failure{[&instance]() noexcept {
			    instance.WriteLog(
			        log::Level::Error,
			        std::source_location::current(),
			        "Vulkan debug messenger creation failed"
			    );
		    }};
		    auto const messenger = instance->createDebugUtilsMessengerEXT(
		        DebugInfo(&DebugCallback, &instance.GetSinkSystem()),
		        nullptr,
		        instance.GetDispatcher()
		    );
		    boost::scope::scope_fail destroy_messenger{[&]() noexcept {
			    internalDestroy(instance, messenger);
		    }};
		    return Base{messenger, instance};
	    }()) {
	}

	InstanceHandle DebugUtilsMessenger::GetInstance() const noexcept {
		return getHeader();
	}

	void DebugUtilsMessenger::internalDestroy(
	    InstanceHandle const& parent,
	    vk::DebugUtilsMessengerEXT messenger
	) noexcept {
		parent->destroyDebugUtilsMessengerEXT(messenger, nullptr, parent.GetDispatcher());
	}

	bool DeviceExtensionSupport::Has(std::string_view name) const noexcept {
		return std::ranges::any_of(available, [name](auto const& extension) {
			return name == extension.extensionName.data();
		});
	}

	bool DeviceExtensionSupport::SupportsSpirv14() const noexcept {
		return api_version >= vk::ApiVersion12 ||
		    (api_version >= vk::ApiVersion11 && Has(vk::KHRSpirv14ExtensionName) &&
			 Has(vk::KHRShaderFloatControlsExtensionName));
	}

	bool DeviceExtensionSupport::SupportsAccelerationStructure() const noexcept {
		return api_version >= vk::ApiVersion11 &&
		    (api_version >= vk::ApiVersion12 ||
			 (Has(vk::EXTDescriptorIndexingExtensionName) &&
			  Has(vk::KHRBufferDeviceAddressExtensionName))) &&
		    Has(vk::KHRDeferredHostOperationsExtensionName) &&
		    Has(vk::KHRAccelerationStructureExtensionName);
	}

	vk::detail::DispatchLoaderDynamic const& PhysicalDevice::GetDispatcher() const {
		auto instance = GetInstance(parent);
		if (!instance || !impl) {
			throw std::logic_error("Cannot query an empty Vulkan physical device");
		}
		return instance.GetDispatcher();
	}

	std::uint32_t PhysicalDevice::EffectiveApiVersion(
	    vk::PhysicalDeviceProperties const& properties
	) const {
		auto const instance = GetInstance(parent);
		return std::min(instance.GetCapabilities().api_version, properties.apiVersion);
	}

	DeviceExtensionSupport PhysicalDevice::QueryExtensionSupport(
	    vk::PhysicalDeviceProperties const& properties
	) const {
		auto const& dispatcher = GetDispatcher();
		auto const instance = GetInstance(parent);
		auto const& capabilities = instance.GetCapabilities();
		std::vector<vk::ExtensionProperties> available;
		for (;;) {
			std::uint32_t size{};
			auto result =
			    impl.enumerateDeviceExtensionProperties(nullptr, &size, nullptr, dispatcher);
			if (result != vk::Result::eSuccess) {
				instance.LogAndThrow(result, "vkEnumerateDeviceExtensionProperties");
			}
			available.resize(size);
			if (!size) {
				break;
			}
			result = impl.enumerateDeviceExtensionProperties(
			    nullptr,
			    &size,
			    available.data(),
			    dispatcher
			);
			if (result == vk::Result::eIncomplete) {
				continue;
			}
			if (result != vk::Result::eSuccess) {
				instance.LogAndThrow(result, "vkEnumerateDeviceExtensionProperties");
			}
			available.resize(size);
			break;
		}
		return {std::move(available), capabilities, EffectiveApiVersion(properties)};
	}

	InstanceHandle GetInstance(Instance const& parent) noexcept {
		if (parent.valueless_by_exception()) {
			return {};
		}
		return std::visit(
		    []<class Owner>(Owner const& owner) -> InstanceHandle {
			    if (!owner) {
				    return {};
			    }
			    if constexpr (std::is_same_v<Owner, InstanceHandle>) {
				    return owner;
			    } else {
				    return owner.GetInstance();
			    }
		    },
		    parent
		);
	}

	Instance CreateInstance(InstanceDescriptor const& descriptor) {
		static std::once_flag s_dispatcher_once;
		std::call_once(
		    s_dispatcher_once,
		    static_cast<
		        void (vk::detail::DispatchLoaderDynamic::*)(PFN_vkGetInstanceProcAddr) noexcept>(
		        &vk::detail::DispatchLoaderDynamic::init
		    ),
		    &vk::detail::defaultDispatchLoaderDynamic,
		    vkGetInstanceProcAddr
		);
		InstanceHeader header{.cache_directory = cache::PrepareCacheDirectory(descriptor)};
		header.sinks.Rebind({}, descriptor.sinks);
		auto const version = vk::detail::defaultDispatchLoaderDynamic.vkEnumerateInstanceVersion ?
		    vk::enumerateInstanceVersion() :
		    vk::ApiVersion10;

		auto const available = vk::enumerateInstanceExtensionProperties();
		auto IsAvailable = [&](std::string_view name) {
			return std::ranges::any_of(available, [name](auto const& property) {
				return name == property.extensionName.data();
			});
		};
		/// @brief Linux can enable both surface maintenance variants for different adapters.
#if defined(__cpp_lib_inplace_vector)
		std::inplace_vector<char const*, 13> extensions;
#else
		boost::container::small_vector<char const*, 13> extensions;
#endif // defined(__cpp_lib_inplace_vector)
		auto Require = [&](char const* name) {
			if (!IsAvailable(name)) {
				auto const message =
				    std::format("Mandatory Vulkan instance extension '{}' is unavailable", name);
				header.sinks.WriteLog(
				    log::Level::Error,
				    std::source_location::current(),
				    "{}",
				    message
				);
				throw std::runtime_error(message);
			}
			extensions.push_back(name);
		};
		auto Enable = [&](char const* name) {
			if (IsAvailable(name)) {
				extensions.push_back(name);
				return true;
			}
			header.sinks.WriteLog(
			    log::Level::Warning,
			    std::source_location::current(),
			    "Optional Vulkan instance extension '{}' is unavailable",
			    name
			);
			return false;
		};

		Require(vk::KHRSurfaceExtensionName);
#if defined(_WIN32)
		Require(vk::KHRWin32SurfaceExtensionName);
#elif defined(__ANDROID__)
		Require(vk::KHRAndroidSurfaceExtensionName);
#elif defined(__linux__)
		for (
		    auto const* name : {vk::KHRXlibSurfaceExtensionName, vk::KHRWaylandSurfaceExtensionName}
		) {
			if (IsAvailable(name)) {
				extensions.push_back(name);
			}
		}
		if (IsAvailable(vk::KHRDisplayExtensionName) &&
		    IsAvailable(vk::EXTDirectModeDisplayExtensionName) &&
		    IsAvailable(vk::EXTAcquireDrmDisplayExtensionName)) {
			extensions.push_back(vk::KHRDisplayExtensionName);
			extensions.push_back(vk::EXTDirectModeDisplayExtensionName);
			extensions.push_back(vk::EXTAcquireDrmDisplayExtensionName);
		}
#endif
		auto& capabilities = header.capabilities;
		capabilities.api_version = version;
		capabilities.properties2 =
		    version >= vk::ApiVersion11 || Enable(vk::KHRGetPhysicalDeviceProperties2ExtensionName);
		capabilities.surface_capabilities2 = Enable(vk::KHRGetSurfaceCapabilities2ExtensionName);
		if (capabilities.surface_capabilities2) {
			if (IsAvailable(vk::KHRSurfaceMaintenance1ExtensionName)) {
				extensions.push_back(vk::KHRSurfaceMaintenance1ExtensionName);
				capabilities.surface_maintenance1_khr = true;
			}
			if (!capabilities.surface_maintenance1_khr ||
			    IsAvailable(vk::EXTSurfaceMaintenance1ExtensionName)) {
				capabilities.surface_maintenance1_ext =
				    Enable(vk::EXTSurfaceMaintenance1ExtensionName);
			}
		}
		Enable(vk::EXTSwapchainColorSpaceExtensionName);

		auto APIVersion = [](Version const& value) {
			return vk::makeApiVersion(value.variant, value.major, value.minor, value.patch);
		};
		std::string const application_name(descriptor.application_name);
		std::string const engine_name(descriptor.engine_name);
		vk::ApplicationInfo const application{
		    application_name.c_str(),
		    APIVersion(descriptor.application_version),
		    engine_name.c_str(),
		    APIVersion(descriptor.engine_version),
		    version
		};
		std::span<char const* const> enabled_layers;
		void const* next = nullptr;
#if !defined(NDEBUG)
		auto const enable_debug_utils = Enable(vk::EXTDebugUtilsExtensionName);
		if (enable_debug_utils) {
			/// @brief Keep the translation-unit-local callback out of importing partitions.
			static constexpr auto s_instance_lifecycle_debug_info =
			    DebugInfo(&InstanceLifecycleDebugCallback, nullptr);
			next = &s_instance_lifecycle_debug_info;
		}

		constexpr char const* validation = "VK_LAYER_KHRONOS_validation";
		auto const layers = vk::enumerateInstanceLayerProperties();
		auto const has_validation = std::ranges::any_of(layers, [validation](auto const& layer) {
			return std::string_view(layer.layerName.data()) == validation;
		});
		if (has_validation) {
			enabled_layers = {&validation, 1};
		} else {
			header.sinks.WriteLog(
			    log::Level::Warning,
			    std::source_location::current(),
			    "Vulkan validation layer is unavailable"
			);
		}

		constexpr vk::Bool32 enabled = vk::True;
		auto Setting = [&](char const* name) {
			return vk::LayerSettingEXT{
			    validation,
			    name,
			    vk::LayerSettingTypeEXT::eBool32,
			    1,
			    &enabled
			};
		};
		std::array const settings{
		    Setting("lunarg_gpu_assisted"),
		    Setting("lunarg_gpu_assisted_reserve_binding_slot"),
		    Setting("lunarg_best_practices"),
		    Setting("printf"),
		    Setting("lunarg_synchronization")
		};
		vk::LayerSettingsCreateInfoEXT const layer_info{settings, next};
		if (has_validation && IsAvailable(vk::EXTLayerSettingsExtensionName)) {
			extensions.push_back(vk::EXTLayerSettingsExtensionName);
			next = &layer_info;
		}
#else
		constexpr bool enable_debug_utils = false;
#endif // !defined(NDEBUG)
		vk::InstanceCreateInfo const info({}, &application, enabled_layers, extensions, next);
		if (!descriptor.sinks.empty()) {
			header.sinks.WriteLog(
			    log::Level::Debug,
			    std::source_location::current(),
			    "Requesting Vulkan instance extensions [{}]",
			    FormatExtensions(extensions)
			);
		}
		auto instance = CreateNativeInstance(info, std::move(header));
		auto owner = enable_debug_utils ? Instance{DebugUtilsMessenger{instance}} :
		                                  Instance{std::move(instance)};
		GetInstance(owner).WriteLog(
		    log::Level::Info,
		    std::source_location::current(),
		    "Created Vulkan instance (API {}.{}.{}, {} extensions, validation {}, debug messenger "
		    "{})",
		    vk::apiVersionMajor(version),
		    vk::apiVersionMinor(version),
		    vk::apiVersionPatch(version),
		    extensions.size(),
		    info.enabledLayerCount ? "enabled" : "disabled",
		    enable_debug_utils ? "enabled" : "disabled"
		);
		return owner;
	}
} // namespace fyuu_rhi::vulkan

namespace fyuu_rhi {
	std::vector<vulkan::PhysicalDevice> EnumeratePhysicalDevices<
	    vulkan::Instance>::operator()() const {
		auto native = vulkan::GetInstance(instance);
		if (!native) {
			throw std::logic_error("Cannot enumerate physical devices on an empty Vulkan instance");
		}
		auto const& dispatcher = native.GetDispatcher();
		boost::scope::scope_fail log_failure{[&native]() noexcept {
			native.WriteLog(
			    log::Level::Error,
			    std::source_location::current(),
			    "Vulkan physical device enumeration failed"
			);
		}};
		auto const devices = native->enumeratePhysicalDevices(dispatcher);
		std::vector<vulkan::PhysicalDevice> adapters;
		adapters.reserve(devices.size());
		for (auto const device : devices) {
			auto const properties = device.getProperties(dispatcher);
			native.WriteLog(
			    log::Level::Info,
			    std::source_location::current(),
			    "Enumerated Vulkan adapter '{}' (vendor 0x{:04X}, device 0x{:04X}, API "
			    "{}.{}.{})",
			    properties.deviceName.data(),
			    properties.vendorID,
			    properties.deviceID,
			    vk::apiVersionMajor(properties.apiVersion),
			    vk::apiVersionMinor(properties.apiVersion),
			    vk::apiVersionPatch(properties.apiVersion)
			);
			adapters.push_back({device, instance});
		}
		native.WriteLog(
		    devices.empty() ? log::Level::Warning : log::Level::Info,
		    std::source_location::current(),
		    "Vulkan adapter enumeration found {} device(s)",
		    devices.size()
		);
		return adapters;
	}

	void RebindSinks<vulkan::Instance>::operator()(std::span<log::Sink* const> sinks) const {
		auto native = vulkan::GetInstance(instance);
		if (!native) {
			throw std::logic_error("Cannot rebind sinks on an empty Vulkan instance");
		}
		if (sinks.empty()) {
			native.GetSinkSystem().Unbind({});
			return;
		}
		native.GetSinkSystem().Rebind({}, sinks);
	}

	details::PhysicalDeviceInfo GetInfo<vulkan::PhysicalDevice>::operator()() const {
		auto const& dispatcher = physical_device.GetDispatcher();
		auto properties = physical_device.impl.getProperties(dispatcher);
		auto memory_properties = physical_device.impl.getMemoryProperties(dispatcher);
		std::size_t dedicated_memory = 0u;
		auto heaps =
		    std::span(memory_properties.memoryHeaps.data(), memory_properties.memoryHeapCount) |
		    std::views::filter([](auto const& heap) {
			    return static_cast<bool>(heap.flags & vk::MemoryHeapFlagBits::eDeviceLocal);
		    });
		std::ranges::for_each(heaps, [&dedicated_memory](auto const& heap) {
			dedicated_memory += static_cast<std::size_t>(heap.size);
		});
		return {
		    .name = properties.deviceName.data(),
		    .vendor_id = properties.vendorID,
		    .device_id = properties.deviceID,
		    .dedicated_memory = dedicated_memory,
		    .type = GetPhysicalDeviceType(properties.deviceType)
		};
	}

	details::PhysicalDeviceCapabilities GetCapabilities<
	    vulkan::PhysicalDevice>::operator()() const {
		auto const& device = physical_device.impl;
		auto const& dispatcher = physical_device.GetDispatcher();
		auto const support =
		    physical_device.QueryExtensionSupport(device.getProperties(dispatcher));
		vk::PhysicalDeviceMeshShaderFeaturesEXT mesh_features{};
		vk::PhysicalDeviceRayTracingPipelineFeaturesKHR ray_features{};
		vk::PhysicalDeviceAccelerationStructureFeaturesKHR acceleration_features{};
		vk::PhysicalDeviceBufferDeviceAddressFeatures address_features{};
		vk::PhysicalDeviceFeatures2 features{};
		if (support.SupportsSpirv14() && support.Has(vk::EXTMeshShaderExtensionName)) {
			features.pNext = &mesh_features;
		}
		if (support.SupportsAccelerationStructure()) {
			acceleration_features.pNext = features.pNext;
			address_features.pNext = &acceleration_features;
			features.pNext = &address_features;
			if (support.SupportsSpirv14() && support.Has(vk::KHRRayTracingPipelineExtensionName)) {
				ray_features.pNext = features.pNext;
				features.pNext = &ray_features;
			}
		}
		if (features.pNext) {
			device.getFeatures2(&features, dispatcher);
		}
		bool const mesh = mesh_features.meshShader == vk::True;
		bool const acceleration =
		    acceleration_features.accelerationStructure && address_features.bufferDeviceAddress;
		return {
		    .mesh_shader = mesh,
		    .task_shader = mesh && mesh_features.taskShader == vk::True,
		    .ray_tracing_pipeline = acceleration && ray_features.rayTracingPipeline,
		    .acceleration_structure = acceleration,
#if defined(_WIN32)
		    .exclusive_fullscreen = support.instance.properties2 &&
		        support.instance.surface_capabilities2 &&
		        support.Has(vk::EXTFullScreenExclusiveExtensionName)
#elif defined(__linux__) && !defined(__ANDROID__)
		    .exclusive_fullscreen = dispatcher.vkAcquireDrmDisplayEXT != nullptr
#endif
		};
	}

	std::optional<details::MeshShaderLimits> GetMeshShaderLimits<
	    vulkan::PhysicalDevice>::operator()() const {
		auto const capabilities = GetCapabilities<vulkan::PhysicalDevice>{physical_device}();
		if (!capabilities.mesh_shader) {
			return std::nullopt;
		}
		vk::PhysicalDeviceMeshShaderPropertiesEXT mesh;
		vk::PhysicalDeviceProperties2 properties{{}, &mesh};
		auto const& dispatcher = physical_device.GetDispatcher();
		physical_device.impl.getProperties2(&properties, dispatcher);
		return details::MeshShaderLimits{
		    .work_group =
		        {mesh.maxMeshWorkGroupInvocations,
				 {mesh.maxMeshWorkGroupSize[0],
				  mesh.maxMeshWorkGroupSize[1],
				  mesh.maxMeshWorkGroupSize[2]},
				 mesh.maxMeshSharedMemorySize},
		    .max_output_vertices = mesh.maxMeshOutputVertices,
		    .max_output_primitives = mesh.maxMeshOutputPrimitives,
		    .max_output_memory_size = mesh.maxMeshOutputMemorySize,
		    .max_payload_and_shared_memory_size = mesh.maxMeshPayloadAndSharedMemorySize,
		    .max_payload_and_output_memory_size = mesh.maxMeshPayloadAndOutputMemorySize,
		    .task = capabilities.task_shader ? std::optional{details::TaskShaderLimits{
		                                           {mesh.maxTaskWorkGroupInvocations,
												    {mesh.maxTaskWorkGroupSize[0],
												     mesh.maxTaskWorkGroupSize[1],
												     mesh.maxTaskWorkGroupSize[2]},
												    mesh.maxTaskSharedMemorySize},
		                                           mesh.maxTaskPayloadSize,
		                                           mesh.maxTaskPayloadAndSharedMemorySize
		                                       }} :
		                                       std::nullopt
		};
	}
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
