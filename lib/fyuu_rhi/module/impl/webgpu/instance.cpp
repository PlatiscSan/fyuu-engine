module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <string>

#include <limits>

#include <cstdint>

#include <array>

#include <mutex>

#include <shared_mutex>

#include <optional>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <boost/container/small_vector.hpp>
#if defined(_WIN32)
#include <Windows.h>
#endif // defined(_WIN32)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/native/DawnNative.h>
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :cache_directory;
import :instance_dispatching;
import :webgpu_shared_handle;
import :webgpu_instance;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(NDEBUG)
import :d3d12_utility;
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(NDEBUG)

namespace {
#if !defined(__EMSCRIPTEN__)
	constexpr std::array s_unsafe_apis{"allow_unsafe_apis"};
#endif // !defined(__EMSCRIPTEN__)

	fyuu_rhi::details::PhysicalDeviceInfo::Type GetPhysicalDeviceType(
	    wgpu::AdapterType type
	) noexcept {
		using Type = fyuu_rhi::details::PhysicalDeviceInfo::Type;
		switch (type) {
			case wgpu::AdapterType::DiscreteGPU:
				return Type::DiscreteGPU;
			case wgpu::AdapterType::IntegratedGPU:
				return Type::IntegratedGPU;
			case wgpu::AdapterType::CPU:
				return Type::CPU;
			default:
				return Type::Unknown;
		}
	}

	/** @brief Requests one adapter and reports errors from the synchronous wait. */
	wgpu::Adapter RequestAdapter(
	    fyuu_rhi::webgpu::Instance const& instance,
	    wgpu::RequestAdapterOptions const& options
	) {
		struct RequestResult {
			wgpu::Adapter adapter;
			std::string error;
			wgpu::RequestAdapterStatus status{wgpu::RequestAdapterStatus::CallbackCancelled};
		};
		RequestResult request;
		auto const future = instance->RequestAdapter(
		    &options,
		    wgpu::CallbackMode::WaitAnyOnly,
		    [](wgpu::RequestAdapterStatus status,
			   wgpu::Adapter adapter,
			   wgpu::StringView message,
			   RequestResult* result) noexcept {
			    /** @brief Shutdown can cancel a pending future after a failed wait. */
			    if (status == wgpu::RequestAdapterStatus::CallbackCancelled) {
				    return;
			    }
			    result->status = status;
			    if (status == wgpu::RequestAdapterStatus::Success) {
				    result->adapter = std::move(adapter);
				    return;
			    }
			    try {
				    if (message.data) {
					    result->error.assign(std::string_view(message));
				    }
			    } catch (...) {
				    /// @brief Preserve the request status if the message cannot be copied.
			    }
		    },
		    &request
		);
		auto const status = instance->WaitAny(future, (std::numeric_limits<std::uint64_t>::max)());
		if (status != wgpu::WaitStatus::Success) {
			instance.LogAndThrow(status, "Instance::WaitAny (RequestAdapter)");
		}
		if (request.status != wgpu::RequestAdapterStatus::Success) {
			instance.LogAndThrow(
			    request.status,
			    request.error.empty() ? "Instance::RequestAdapter" :
			                            std::format("Instance::RequestAdapter ({})", request.error)
			);
		}
		if (!request.adapter) {
			constexpr auto message = "WebGPU returned an empty adapter";
			instance.WriteLog(fyuu_rhi::log::Level::Error, message);
			throw std::runtime_error(message);
		}
		return std::move(request.adapter);
	}
} // namespace

namespace fyuu_rhi::webgpu {
	void SinkSystem::Validate(std::span<log::Sink* const> sinks) {
		for (auto it = sinks.begin(); it != sinks.end(); ++it) {
			if (!*it || std::find(sinks.begin(), it, *it) != it) {
				throw std::invalid_argument("WebGPU sinks must be non-null and distinct");
			}
		}
	}

	void SinkSystem::Rebind(std::span<log::Sink* const> sinks) {
		if (sinks.empty()) {
			Unbind();
			return;
		}
		Validate(sinks);
		decltype(m_sinks) replacement(sinks.begin(), sinks.end());
		std::unique_lock lock(m_mutex);
		m_sinks.swap(replacement);
	}

	void SinkSystem::Unbind() noexcept {
		std::unique_lock lock(m_mutex);
		m_sinks.clear();
	}

	void SinkSystem::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		std::shared_lock lock(m_mutex);
		for (auto* sink : m_sinks) {
			sink->Write(level, message, location);
		}
	}

#if !defined(__EMSCRIPTEN__)
	void SinkSystem::SetDawnCallback(dawn::native::DawnInstanceDescriptor& descriptor) noexcept {
		descriptor.SetLoggingCallback(
		    [](wgpu::LoggingType type, wgpu::StringView message, SinkSystem* sinks) noexcept {
			    auto const level = type == wgpu::LoggingType::Error ? log::Level::Error :
			        type == wgpu::LoggingType::Warning              ? log::Level::Warning :
			        type == wgpu::LoggingType::Info                 ? log::Level::Info :
			                                                          log::Level::Debug;
			    sinks->WriteLog(level, std::string_view(message));
		    },
		    this
		);
	}
#endif // !defined(__EMSCRIPTEN__)

	SinkSystem& Instance::GetSinkSystem() noexcept {
		return GetHeader().sinks;
	}

	void Instance::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		if (*this) {
			GetHeader().sinks.WriteLog(level, message, location);
		}
	}

	[[noreturn]] void Instance::LogAndThrow(
	    wgpu::Status result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		auto const message = std::format(
		    "{} failed (Status {})",
		    operation,
		    static_cast<std::uint32_t>(result)
		);
		WriteLog(log::Level::Error, message, location);
		throw std::runtime_error(message);
	}

	[[noreturn]] void Instance::LogAndThrow(
	    wgpu::WaitStatus result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		auto const message = std::format(
		    "{} failed (WaitStatus {})",
		    operation,
		    static_cast<std::uint32_t>(result)
		);
		WriteLog(log::Level::Error, message, location);
		throw std::runtime_error(message);
	}

	[[noreturn]] void Instance::LogAndThrow(
	    wgpu::RequestAdapterStatus result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		auto const message = std::format(
		    "{} failed (RequestAdapterStatus {})",
		    operation,
		    static_cast<std::uint32_t>(result)
		);
		WriteLog(log::Level::Error, message, location);
		throw std::runtime_error(message);
	}

	[[noreturn]] void Instance::LogAndThrow(
	    wgpu::RequestDeviceStatus result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		auto const message = std::format(
		    "{} failed (RequestDeviceStatus {})",
		    operation,
		    static_cast<std::uint32_t>(result)
		);
		WriteLog(log::Level::Error, message, location);
		throw std::runtime_error(message);
	}

	std::filesystem::path const& Instance::GetCacheDirectory() const noexcept {
		return GetHeader().cache_directory;
	}

	Instance PhysicalDevice::GetInstance() const noexcept {
		return GetHeader().instance;
	}

	Instance CreateInstance(InstanceDescriptor const& descriptor) {
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(NDEBUG)
		d3d12::InitializeDebugLayer();
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(NDEBUG)
		if (!wgpu::HasInstanceFeature(wgpu::InstanceFeatureName::TimedWaitAny)) {
			throw std::runtime_error("The WebGPU implementation does not support timed WaitAny");
		}
		constexpr std::array required_features{wgpu::InstanceFeatureName::TimedWaitAny};
#if !defined(__EMSCRIPTEN__)
		/// @brief Dawn gates texel_buffers on the instance. Exclude the other unsafe WGSL features.
		constexpr std::array blocked_features{
		    "sized_binding_array",
		    "multisampled_array_textures",
		    "fragment_depth",
		    "chromium_print"
		};
		wgpu::DawnWGSLBlocklist blocklist{wgpu::DawnWGSLBlocklist::Init{
		    .blocklistedFeatureCount = blocked_features.size(),
		    .blocklistedFeatures = blocked_features.data()
		}};
		wgpu::DawnTogglesDescriptor toggles{wgpu::DawnTogglesDescriptor::Init{
		    .nextInChain = &blocklist,
		    .enabledToggleCount = s_unsafe_apis.size(),
		    .enabledToggles = s_unsafe_apis.data()
		}};
		dawn::native::DawnInstanceDescriptor dawn_descriptor;
		dawn_descriptor.nextInChain = &toggles;
#endif // !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
		std::array<TCHAR, MAX_PATH> system_directory;
		auto const directory_size =
		    GetSystemDirectory(system_directory.data(), static_cast<UINT>(system_directory.size()));
		if (directory_size == 0u || directory_size >= system_directory.size()) {
			throw std::runtime_error("Failed to locate the Windows system directory");
		}
		auto runtime_search_path = std::filesystem::path(system_directory.data()).string();
		runtime_search_path.push_back('\\');
		std::string_view runtime_search_paths[]{runtime_search_path};
		dawn_descriptor.additionalRuntimeSearchPaths = runtime_search_paths;
#endif // defined(_WIN32)
		wgpu::InstanceDescriptor const native_descriptor{
#if !defined(__EMSCRIPTEN__)
		    .nextInChain = &dawn_descriptor,
#endif // !defined(__EMSCRIPTEN__)
		    .requiredFeatureCount = required_features.size(),
		    .requiredFeatures = required_features.data()
		};
		auto CreateNative = [&](InstanceHeader& header) {
			header.sinks.Rebind(descriptor.sinks);
#if !defined(__EMSCRIPTEN__)
			header.sinks.SetDawnCallback(dawn_descriptor);
#endif // !defined(__EMSCRIPTEN__)
			auto instance = wgpu::CreateInstance(&native_descriptor);
			if (!instance) {
				throw std::runtime_error("Failed to create a WebGPU instance");
			}
			return instance;
		};
		return Instance{CreateNative, cache::PrepareCacheDirectory(descriptor)};
	}
} // namespace fyuu_rhi::webgpu

namespace fyuu_rhi {
	std::array<webgpu::PhysicalDevice, 2> EnumeratePhysicalDevices<
	    webgpu::Instance>::operator()() const {
		auto DiscoverAdapter = [this](wgpu::RequestAdapterOptions const& options) {
			auto CreateNative = [&options](webgpu::PhysicalDeviceHeader const& header) {
				return RequestAdapter(header.instance, options);
			};
			return webgpu::PhysicalDevice{CreateNative, instance};
		};
#if !defined(__EMSCRIPTEN__)
		/// @brief Keep the instance's unsafe API toggle off adapters and their devices.
		wgpu::DawnTogglesDescriptor const toggles{wgpu::DawnTogglesDescriptor::Init{
		    .disabledToggleCount = s_unsafe_apis.size(),
		    .disabledToggles = s_unsafe_apis.data()
		}};
#endif // !defined(__EMSCRIPTEN__)
		wgpu::RequestAdapterOptions options{
#if !defined(__EMSCRIPTEN__)
		    .nextInChain = &toggles,
#endif // !defined(__EMSCRIPTEN__)
		    .featureLevel = wgpu::FeatureLevel::Compatibility,
		    .powerPreference = wgpu::PowerPreference::LowPower
		};
		auto low_power = DiscoverAdapter(options);
		options.powerPreference = wgpu::PowerPreference::HighPerformance;
		return {std::move(low_power), DiscoverAdapter(options)};
	}

	void RebindSinks<webgpu::Instance>::operator()(std::span<log::Sink* const> sinks) const {
		instance.GetSinkSystem().Rebind(sinks);
	}

	details::PhysicalDeviceInfo GetInfo<webgpu::PhysicalDevice>::operator()() const {
		wgpu::AdapterInfo info;
		auto const status = physical_device->GetInfo(&info);
		if (status != wgpu::Status::Success) {
			physical_device.GetInstance().LogAndThrow(status, "Adapter::GetInfo");
		}
		return {
		    .name = std::string(std::string_view(info.description)),
		    .vendor_id = info.vendorID,
		    .device_id = info.deviceID,
		    .dedicated_memory = std::nullopt,
		    .type = GetPhysicalDeviceType(info.adapterType)
		};
	}

	details::PhysicalDeviceCapabilities GetCapabilities<
	    webgpu::PhysicalDevice>::operator()() const noexcept {
		return {};
	}

	std::optional<details::MeshShaderLimits> GetMeshShaderLimits<
	    webgpu::PhysicalDevice>::operator()() const noexcept {
		return std::nullopt;
	}
} // namespace fyuu_rhi
