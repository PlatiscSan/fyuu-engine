module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <string>

#include <limits>

#include <cstdint>

#include <array>

#include <string_view>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance_dispatching;
import :webgpu_shared_handle;
import :webgpu_instance;
import :cache_disk;
import :webgpu_logical_device;

namespace {
	std::string_view MessageView(wgpu::StringView message) noexcept {
		if (!message.data) {
			return {};
		}
		return {message.data, message.length};
	}

	char const* DeviceLostReasonName(wgpu::DeviceLostReason reason) noexcept {
		switch (reason) {
			case wgpu::DeviceLostReason::Unknown:
				return "Unknown";
			case wgpu::DeviceLostReason::Destroyed:
				return "Destroyed";
			case wgpu::DeviceLostReason::CallbackCancelled:
				return "CallbackCancelled";
			case wgpu::DeviceLostReason::FailedCreation:
				return "FailedCreation";
			default:
				return "Unexpected";
		}
	}

	char const* ErrorTypeName(wgpu::ErrorType type) noexcept {
		switch (type) {
			case wgpu::ErrorType::NoError:
				return "NoError";
			case wgpu::ErrorType::Validation:
				return "Validation";
			case wgpu::ErrorType::OutOfMemory:
				return "OutOfMemory";
			case wgpu::ErrorType::Internal:
				return "Internal";
			default:
				return "Unknown";
		}
	}

	void OnDeviceLost(
	    wgpu::Device const& device,
	    wgpu::DeviceLostReason reason,
	    wgpu::StringView message,
	    fyuu_rhi::webgpu::SinkSystem* sinks
	) noexcept {
		if (!device) {
			return;
		}
		try {
			sinks->WriteLog(
			    fyuu_rhi::log::Level::Fatal,
			    std::format(
			        "[WebGPU] Device lost. Reason: {}. Additional message: {}",
			        DeviceLostReasonName(reason),
			        MessageView(message)
			    )
			);
		} catch (...) {
			sinks->WriteLog(fyuu_rhi::log::Level::Fatal, "[WebGPU] Device lost");
		}
	}

	void OnUncapturedError(
	    wgpu::Device const& device,
	    wgpu::ErrorType type,
	    wgpu::StringView message,
	    fyuu_rhi::webgpu::SinkSystem* sinks
	) noexcept {
		if (!device) {
			return;
		}
		auto const level =
		    type == wgpu::ErrorType::Validation || type == wgpu::ErrorType::Internal ?
		    fyuu_rhi::log::Level::Error :
		    fyuu_rhi::log::Level::Warning;
		try {
			sinks->WriteLog(
			    level,
			    std::format(
			        "[WebGPU] Uncaptured error ({}): {}",
			        ErrorTypeName(type),
			        MessageView(message)
			    )
			);
		} catch (...) {
			sinks->WriteLog(fyuu_rhi::log::Level::Error, "[WebGPU] Uncaptured error");
		}
	}

	bool HasFeature(wgpu::SupportedFeatures const& supported, wgpu::FeatureName name) noexcept {
		auto const features = std::span(supported.features, supported.featureCount);
		return std::ranges::find(features, name) != features.end();
	}
} // namespace

namespace fyuu_rhi::webgpu {
	[[nodiscard]] Instance LogicalDevice::GetInstance() const noexcept {
		return GetHeader().instance;
	}

	[[nodiscard]] cache::DiskCache& LogicalDevice::GetDiskCache() const noexcept {
		return GetHeader().disk_cache;
	}

	void LogicalDevice::RebindSinks(std::span<log::Sink* const> sinks) {
		if (!*this) {
			throw std::logic_error("Cannot rebind sinks on an empty WebGPU logical device");
		}
		GetHeader().sinks.Rebind(sinks);
	}

	void LogicalDevice::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		if (*this) {
			GetHeader().sinks.WriteLog(level, message, location);
		}
	}

	[[noreturn]] void LogicalDevice::LogAndThrow(
	    wgpu::ErrorType result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		auto const message = std::format(
		    "{} failed (ErrorType {} {})",
		    operation,
		    ErrorTypeName(result),
		    static_cast<std::uint32_t>(result)
		);
		WriteLog(log::Level::Error, message, location);
		if (result == wgpu::ErrorType::Validation) {
			throw std::invalid_argument(message);
		}
		throw std::runtime_error(message);
	}

	[[noreturn]] void LogicalDevice::LogAndThrow(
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

	[[noreturn]] void LogicalDevice::LogAndThrow(
	    wgpu::PopErrorScopeStatus result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		auto const message = std::format(
		    "{} failed (PopErrorScopeStatus {})",
		    operation,
		    static_cast<std::uint32_t>(result)
		);
		WriteLog(log::Level::Error, message, location);
		throw std::runtime_error(message);
	}
} // namespace fyuu_rhi::webgpu

namespace fyuu_rhi {
	void RebindSinks<webgpu::LogicalDevice>::operator()(std::span<log::Sink* const> sinks) const {
		native.RebindSinks(sinks);
	}

	[[nodiscard]] webgpu::LogicalDevice CreateLogicalDevice<webgpu::PhysicalDevice>::operator()(
	    std::span<log::Sink* const> sinks
	) const {
		webgpu::SinkSystem::Validate(sinks);
		auto const LogCreation = [&]<class... Args>(
		                             log::Level level,
		                             std::source_location const& location,
		                             std::format_string<Args...> format,
		                             Args&&... args
		                         ) noexcept {
			try {
				auto const message = std::format(format, std::forward<Args>(args)...);
				if (physical_device) {
					physical_device.GetInstance().WriteLog(level, message, location);
					return;
				}
				for (auto* sink : sinks) {
					sink->Write(level, message, location);
				}
			} catch (...) {
				/// @brief Preserve the device creation result if formatting fails.
			}
		};
		if (!physical_device) {
			constexpr auto message = "Cannot create a WebGPU device from an empty adapter";
			LogCreation(log::Level::Error, std::source_location::current(), "{}", message);
			throw std::logic_error(message);
		}

		wgpu::SupportedFeatures supported_features;
		physical_device->GetFeatures(&supported_features);
		struct FeatureRequest {
			wgpu::FeatureName name;
			std::string_view label;
		};
		static constexpr std::array s_feature_requests{
#if !defined(__EMSCRIPTEN__)
		    FeatureRequest{
		        wgpu::FeatureName::ImplicitDeviceSynchronization,
		        "ImplicitDeviceSynchronization"
		    },
#endif // !defined(__EMSCRIPTEN__)
		    FeatureRequest{wgpu::FeatureName::CoreFeaturesAndLimits, "CoreFeaturesAndLimits"},
		    FeatureRequest{wgpu::FeatureName::TextureCompressionBC, "TextureCompressionBC"},
		    FeatureRequest{wgpu::FeatureName::TextureFormatsTier1, "TextureFormatsTier1"},
#if !defined(__EMSCRIPTEN__)
		    FeatureRequest{wgpu::FeatureName::Unorm16TextureFormats, "Unorm16TextureFormats"},
		    FeatureRequest{wgpu::FeatureName::Unorm16Filterable, "Unorm16Filterable"},
#endif // !defined(__EMSCRIPTEN__)
		    FeatureRequest{wgpu::FeatureName::TextureFormatsTier2, "TextureFormatsTier2"},
		    FeatureRequest{wgpu::FeatureName::RG11B10UfloatRenderable, "RG11B10UfloatRenderable"},
		    FeatureRequest{wgpu::FeatureName::Depth32FloatStencil8, "Depth32FloatStencil8"},
		    FeatureRequest{wgpu::FeatureName::TimestampQuery, "TimestampQuery"},
		    FeatureRequest{wgpu::FeatureName::IndirectFirstInstance, "IndirectFirstInstance"},
		    FeatureRequest{wgpu::FeatureName::ShaderF16, "ShaderF16"},
		    FeatureRequest{wgpu::FeatureName::DualSourceBlending, "DualSourceBlending"},
		    FeatureRequest{wgpu::FeatureName::Float32Filterable, "Float32Filterable"},
		    FeatureRequest{wgpu::FeatureName::Subgroups, "Subgroups"}
		};
		std::vector<wgpu::FeatureName> required_features;
		required_features.reserve(s_feature_requests.size());
		for (auto const& request : s_feature_requests) {
			if (HasFeature(supported_features, request.name)) {
				required_features.push_back(request.name);
				continue;
			}
			LogCreation(
			    log::Level::Warning,
			    std::source_location::current(),
			    "[WebGPU] Device feature {} is unavailable and will be skipped",
			    request.label
			);
		}

		wgpu::Limits limits;
		wgpu::DeviceDescriptor descriptor{wgpu::DeviceDescriptor::Init{
		    .label = "fyuu-rhi",
		    .requiredFeatureCount = required_features.size(),
		    .requiredFeatures = required_features.data(),
		    .requiredLimits =
		        physical_device->GetLimits(&limits) == wgpu::Status::Success ? &limits : nullptr
		}};
#if defined(__EMSCRIPTEN__)
		constexpr auto access = webgpu::DeviceAccess::Idle;
#else
		auto const access =
		    HasFeature(supported_features, wgpu::FeatureName::ImplicitDeviceSynchronization) ?
		    webgpu::DeviceAccess::Concurrent :
		    webgpu::DeviceAccess::Idle;
#endif // defined(__EMSCRIPTEN__)
		auto CreateNative = [&](webgpu::LogicalDeviceHeader& header) {
			header.sinks.Rebind(sinks);
			header.sinks.SetDeviceCallbacks(descriptor, &OnDeviceLost, &OnUncapturedError);
#if defined(__EMSCRIPTEN__)
			struct RequestResult {
				wgpu::Device device;
				std::string error;
				wgpu::RequestDeviceStatus status{wgpu::RequestDeviceStatus::CallbackCancelled};
			};
			RequestResult request;
			auto const future = physical_device->RequestDevice(
			    &descriptor,
			    wgpu::CallbackMode::WaitAnyOnly,
			    [](wgpu::RequestDeviceStatus status,
				   wgpu::Device result,
				   wgpu::StringView message,
				   RequestResult* Request) noexcept {
				    if (status == wgpu::RequestDeviceStatus::CallbackCancelled) {
					    return;
				    }
				    Request->status = status;
				    if (status == wgpu::RequestDeviceStatus::Success) {
					    Request->device = std::move(result);
					    return;
				    }
				    try {
					    Request->error.assign(MessageView(message));
				    } catch (...) {
				    }
			    },
			    &request
			);
			auto const status = header.instance->WaitAny(
			    future, (std::numeric_limits<std::uint64_t>::max)()
			);
			if (status != wgpu::WaitStatus::Success) {
				header.instance.LogAndThrow(status, "Instance::WaitAny (RequestDevice)");
			}
			if (request.status != wgpu::RequestDeviceStatus::Success) {
				header.instance.LogAndThrow(
				    request.status,
				    request.error.empty() ? "Adapter::RequestDevice" :
				                            std::format("Adapter::RequestDevice ({})", request.error)
				);
			}
			if (!request.device) {
				constexpr auto message = "WebGPU returned an empty device";
				header.instance.WriteLog(log::Level::Error, message);
				throw std::runtime_error(message);
			}
			return std::move(request.device);
#else
			auto device = physical_device->CreateDevice(&descriptor);
			if (!device) {
				constexpr auto message = "WebGPU device creation failed";
				header.instance.WriteLog(log::Level::Error, message);
				throw std::runtime_error(message);
			}
			return device;
#endif // defined(__EMSCRIPTEN__)
		};
		webgpu::LogicalDevice result{CreateNative, physical_device.GetInstance(), access};
		result.WriteLog(log::Level::Info, "Created WebGPU logical device");
		return result;
	}
} // namespace fyuu_rhi
