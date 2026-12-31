module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>

#include <cstdint>
#include <type_traits>

#include <array>

#include <optional>
#include <variant>

#include <string_view>

#include <ranges>
#include <span>

#include <stop_token>
#elif defined(__EMSCRIPTEN__)
#include <variant>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(FYUU_RHI_MEASURE_STORAGE)
import :measure_storage;
#endif // defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :core;
import :execution_plan;
import :instance;
import :instance_dispatching;
import :logical_device;
import :logical_device_dispatching;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
import :execution;
import :resource;
import :pipeline;
import :resource_dispatching;
import :resource_validation;
import :pipeline_dispatching;
import :pipeline_validation;
import :execution_dispatching;

import :webgpu_instance;
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
import :d3d12_instance;
#endif // defined(_WIN32)
#if defined(__APPLE__)
import :metal_instance;
import :metal_logical_device;
import :metal_resource;
import :metal_pipeline;
import :metal_execution;
#else
import :vulkan_instance;
#endif // defined(__APPLE__)
#if defined(_WIN32) || defined(__linux__)
import :opengl_instance;
#endif // defined(_WIN32) || defined(__linux__)
#endif // !defined(__EMSCRIPTEN__)
import :webgpu_logical_device;
import :webgpu_resource;
import :webgpu_pipeline;
import :webgpu_execution;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
import :vulkan_logical_device;
import :vulkan_resource;
import :vulkan_pipeline;
import :vulkan_execution;
#if defined(_WIN32)
import :d3d12_logical_device;
import :d3d12_resource;
import :d3d12_execution;
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
import :opengl_logical_device;
import :opengl_resource;
import :opengl_pipeline;
import :opengl_execution;
#endif // defined(_WIN32) || defined(__linux__)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
import :d3d12_pipeline;
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

/** @name Frontend handle storage */
/// @{
namespace fyuu_rhi::details {
	/** @brief Stores the backend instance in the public handle's inline buffer. */
	struct Instance {
		std::variant<
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
		    d3d12::Instance,
#endif // defined(_WIN32)
#if defined(__APPLE__)
		    metal::Instance,
#else
		    vulkan::Instance,
#endif // defined(__APPLE__)
#if defined(_WIN32) || defined(__linux__)
		    opengl::Instance,
#endif // defined(_WIN32) || defined(__linux__)
#endif // !defined(__EMSCRIPTEN__)
		    webgpu::Instance>
		    native;
	};

	/** @brief Stores the backend adapter in the public handle's inline buffer. */
	struct PhysicalDevice {
		std::variant<
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
		    d3d12::PhysicalDevice,
#endif // defined(_WIN32)
#if defined(__APPLE__)
		    metal::PhysicalDevice,
#else
		    vulkan::PhysicalDevice,
#endif // defined(__APPLE__)
#if defined(_WIN32) || defined(__linux__)
		    opengl::PhysicalDevice,
#endif // defined(_WIN32) || defined(__linux__)
#endif // !defined(__EMSCRIPTEN__)
		    webgpu::PhysicalDevice>
		    native;
	};

	/** @brief Holds the selected backend device in the public handle's inline storage. */
	struct LogicalDevice {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::LogicalDevice,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::LogicalDevice,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::LogicalDevice,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::LogicalDevice,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::LogicalDevice>
		    native;
	};

	/** @brief Stores only the native view. The resource owns the underlying allocation. */
	struct View {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::View,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::View,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::View,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::View,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::View,
		    DummyView>
		    native;
	};

	/** @brief Stores the backend resource in the public handle's inline storage. */
	struct Resource {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::Resource,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::Resource,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::Resource,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::Resource,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::Resource,
		    DummyResource>
		    native;
	};

	/** @brief Stores the owning backend handle in the sampler's inline storage. */
	struct Sampler {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::Sampler,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::Sampler,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::Sampler,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::Sampler,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::Sampler>
		    native;
	};

	/** @brief Owns the selected native pipeline in the public handle. */
	struct Pipeline {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::Pipeline,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::Pipeline,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::Pipeline,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::Pipeline,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::Pipeline,
		    DummyPipeline>
		    native;
	};

	/** @brief Holds the native resource group builder in the public handle's inline storage. */
	struct ResourceGroupBuilder {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::ResourceGroupBuilder,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::ResourceGroupBuilder,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::ResourceGroupBuilder,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::ResourceGroupBuilder,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::ResourceGroupBuilder,
		    DummyResourceGroupBuilder>
		    native;
	};

	/** @brief Holds the native resource group in the public handle's inline storage. */
	struct ResourceGroup {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::ResourceGroup,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::ResourceGroup,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::ResourceGroup,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::ResourceGroup,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::ResourceGroup,
		    DummyResourceGroup>
		    native;
	};

	/** @brief Stores the scheduler selected for graph submission. */
	struct CommandScheduler {
		std::variant<
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
		    d3d12::CommandScheduler,
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32) || defined(__linux__)
		    opengl::CommandScheduler,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::CommandScheduler,
#endif
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::CommandScheduler,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::CommandScheduler>
		    native;
	};

	/** @brief Owns the real native objects registered while building a command graph. */
	struct CommandExecutionBindings {
		std::variant<
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(_WIN32)
		    d3d12::CommandExecutionBindings,
#endif // defined(_WIN32)
#if defined(_WIN32) || defined(__linux__)
		    opengl::CommandExecutionBindings,
#endif // defined(_WIN32) || defined(__linux__)
		    vulkan::CommandExecutionBindings,
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    metal::CommandExecutionBindings,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    webgpu::CommandExecutionBindings>
		    native;
	};
} // namespace fyuu_rhi::details
/// @}

/** @name Instance creation and physical device selection */
/// @{
#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace {
	using PhysicalDevice = fyuu_rhi::Instance::PhysicalDevice;
	/** @brief Scores the reported device type for performance ordering. */
	std::uint8_t DeviceTypeRank(PhysicalDevice::Info::Type type) noexcept {
		using Type = PhysicalDevice::Info::Type;
		switch (type) {
			case Type::DiscreteGPU:
				return 4u;
			case Type::IntegratedGPU:
				return 3u;
			case Type::CPU:
				return 2u;
			case Type::Virtual:
				return 1u;
			default:
				return 0u;
		}
	}

	/** @brief Checks every requested capability against the adapter's reported capabilities. */
	bool HasCapabilities(
	    PhysicalDevice::Capabilities const& reported,
	    PhysicalDevice::Capabilities const& required
	) noexcept {
		return (!required.mesh_shader || reported.mesh_shader) &&
		    (!required.task_shader || reported.task_shader) &&
		    (!required.ray_tracing_pipeline || reported.ray_tracing_pipeline) &&
		    (!required.acceleration_structure || reported.acceleration_structure) &&
		    (!required.exclusive_fullscreen || reported.exclusive_fullscreen);
	}
} // namespace

namespace fyuu_rhi {

	Instance::Instance(Backend backend, InstanceDescriptor const& descriptor) :
	    m_impl([backend, &descriptor]() -> details::Instance {
		    switch (backend) {
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
			    case Backend::Default:
			    case Backend::DirectX12:
				    return {d3d12::CreateInstance(descriptor)};
#elif !defined(__APPLE__)
			    case Backend::Default:
#endif // defined(_WIN32)
#if defined(__APPLE__)
			    case Backend::Metal:
				    return {metal::CreateInstance(descriptor)};
#else
			    case Backend::Vulkan:
				    return {vulkan::CreateInstance(descriptor)};
#endif // defined(__APPLE__)
#if defined(_WIN32) || defined(__linux__)
			    case Backend::OpenGL:
				    return {opengl::CreateInstance(descriptor)};
#endif // defined(_WIN32) || defined(__linux__)
#endif // !defined(__EMSCRIPTEN__)
#if defined(__EMSCRIPTEN__) || defined(__APPLE__)
			    case Backend::Default:
#endif // defined(__EMSCRIPTEN__) || defined(__APPLE__)
			    case Backend::WebGPU:
				    return {webgpu::CreateInstance(descriptor)};
			    default:
				    throw std::invalid_argument("Requested RHI backend is not available");
		    }
	    }()) {
	}

	Instance::Instance(Instance&&) noexcept = default;

	Instance& Instance::operator=(Instance&& other) noexcept {
		if (this != &other) {
			m_impl = std::move(other.m_impl);
		}
		return *this;
	}

	Instance::~Instance() noexcept = default;

	Instance::operator bool() const noexcept {
		return static_cast<bool>(m_impl);
	}

	std::vector<Instance::PhysicalDevice> Instance::EnumeratePhysicalDevices(
	    PhysicalDeviceOrder order,
	    std::optional<PhysicalDevice::Capabilities> const& required,
	    std::optional<std::uint32_t> preferred_vendor
	) & {
		if (!m_impl) {
			throw std::logic_error("Cannot enumerate physical devices on an empty instance");
		}
		switch (order) {
			case PhysicalDeviceOrder::Native:
			case PhysicalDeviceOrder::BestPerformance:
			case PhysicalDeviceOrder::PreferIntegrated:
			case PhysicalDeviceOrder::MostDedicatedMemory:
			case PhysicalDeviceOrder::MostFeatures:
				break;
			default:
				throw std::invalid_argument("Invalid physical device order");
		}
		auto devices = std::visit(
		    [](auto const& native) {
			    auto adapters = fyuu_rhi::EnumeratePhysicalDevices{native}();
			    std::vector<PhysicalDevice> result;
			    result.reserve(std::ranges::size(adapters));
			    for (auto&& adapter : adapters) {
				    result.emplace_back(details::PhysicalDevice{std::move(adapter)});
			    }
			    return result;
		    },
		    m_impl->native
		);
		if (required && !HasCapabilities({}, *required)) {
			std::erase_if(devices, [&required](PhysicalDevice const& device) {
				return !HasCapabilities(device.GetCapabilities(), *required);
			});
		}
		if (devices.size() < 2 || (order == PhysicalDeviceOrder::Native && !preferred_vendor)) {
			return devices;
		}
		struct RankedDevice {
			PhysicalDevice device;
			std::optional<std::size_t> dedicated_memory;
			bool matches_preferred_vendor;
			bool is_integrated_gpu;
			std::uint8_t device_type_rank;
			std::uint8_t shader_feature_count;
		};
		std::vector<RankedDevice> ranked;
		ranked.reserve(devices.size());
		for (auto& device : devices) {
			auto const info = device.GetInfo();
			std::uint8_t shader_feature_count = 0;
			if (order == PhysicalDeviceOrder::MostFeatures) {
				auto const caps = device.GetCapabilities();
				shader_feature_count = static_cast<std::uint8_t>(
				    caps.mesh_shader + caps.task_shader + caps.ray_tracing_pipeline +
				    caps.acceleration_structure
				);
			}
			ranked.push_back(
			    {.device = std::move(device),
				 .dedicated_memory = info.dedicated_memory,
				 .matches_preferred_vendor = preferred_vendor && info.vendor_id == preferred_vendor,
				 .is_integrated_gpu = info.type == PhysicalDevice::Info::Type::IntegratedGPU,
				 .device_type_rank = DeviceTypeRank(info.type),
				 .shader_feature_count = shader_feature_count}
			);
		}
		std::ranges::stable_sort(
		    ranked,
		    [order](RankedDevice const& left, RankedDevice const& right) {
			    if (left.matches_preferred_vendor != right.matches_preferred_vendor) {
				    return left.matches_preferred_vendor;
			    }
			    switch (order) {
				    case PhysicalDeviceOrder::Native:
					    return false;
				    case PhysicalDeviceOrder::BestPerformance:
					    break;
				    case PhysicalDeviceOrder::PreferIntegrated:
					    if (left.is_integrated_gpu != right.is_integrated_gpu) {
						    return left.is_integrated_gpu;
					    }
					    break;
				    case PhysicalDeviceOrder::MostDedicatedMemory:
					    if (left.dedicated_memory != right.dedicated_memory) {
						    return left.dedicated_memory > right.dedicated_memory;
					    }
					    return left.device_type_rank > right.device_type_rank;
				    case PhysicalDeviceOrder::MostFeatures:
					    if (left.shader_feature_count != right.shader_feature_count) {
						    return left.shader_feature_count > right.shader_feature_count;
					    }
					    break;
			    }
			    if (left.device_type_rank != right.device_type_rank) {
				    return left.device_type_rank > right.device_type_rank;
			    }
			    if (order == PhysicalDeviceOrder::MostFeatures) {
				    return left.dedicated_memory > right.dedicated_memory;
			    }
			    return left.dedicated_memory.value_or(0u) > right.dedicated_memory.value_or(0u);
		    }
		);
		devices.clear();
		for (auto& entry : ranked) {
			devices.push_back(std::move(entry.device));
		}
		return devices;
	}

	void Instance::RebindSinks(std::span<log::Sink* const> sinks) {
		if (!m_impl) {
			throw std::logic_error("Cannot rebind sinks on an empty instance");
		}
		std::visit(
		    [sinks](auto& native) {
			    using Native = std::remove_cvref_t<decltype(native)>;
			    fyuu_rhi::RebindSinks<Native>{native}(sinks);
		    },
		    m_impl->native
		);
	}

	Instance::PhysicalDevice::PhysicalDevice(details::PhysicalDevice&& native) noexcept :
	    m_impl(std::move(native)) {
	}

	Instance::PhysicalDevice::PhysicalDevice(PhysicalDevice&&) noexcept = default;
	Instance::PhysicalDevice& Instance::PhysicalDevice::operator=(PhysicalDevice&&) noexcept =
	    default;
	Instance::PhysicalDevice::~PhysicalDevice() noexcept = default;

	Instance::PhysicalDevice::Info Instance::PhysicalDevice::GetInfo() const {
		if (!m_impl) {
			return {};
		}
		return std::visit(
		    []<class Native>(Native const& native) {
			    return fyuu_rhi::GetInfo<Native>{native}();
		    },
		    m_impl->native
		);
	}

	Instance::PhysicalDevice::Capabilities Instance::PhysicalDevice::GetCapabilities() const {
		if (!m_impl) {
			return {};
		}
		return std::visit(
		    []<class Native>(Native const& native) {
			    return fyuu_rhi::GetCapabilities<Native>{native}();
		    },
		    m_impl->native
		);
	}

	std::optional<Instance::PhysicalDevice::MeshShaderLimits> Instance::PhysicalDevice::
	    GetMeshShaderLimits() const {
		if (!m_impl) {
			return std::nullopt;
		}
		return std::visit(
		    []<class Native>(Native const& native) {
			    return fyuu_rhi::GetMeshShaderLimits<Native>{native}();
		    },
		    m_impl->native
		);
	}

	LogicalDevice Instance::PhysicalDevice::CreateLogicalDevice(
	    std::span<log::Sink* const> sinks
	) const {
		if (!m_impl) {
			throw std::logic_error("Cannot create a logical device from an empty physical device");
		}
		return std::visit(
		    [sinks]<class Native>(Native const& native) -> LogicalDevice {
			    return LogicalDevice{
			        details::LogicalDevice{fyuu_rhi::CreateLogicalDevice<Native>{native}(sinks)}
			    };
		    },
		    m_impl->native
		);
	}

	std::span<Backend const> EnumerateBackends() noexcept {
		static constexpr std::array s_backends{
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
		    Backend::DirectX12,
#endif // defined(_WIN32)
#if !defined(__APPLE__)
		    Backend::Vulkan,
#endif // !defined(__APPLE__)
#if defined(_WIN32) || defined(__linux__)
		    Backend::OpenGL,
#endif // defined(_WIN32) || defined(__linux__)
#endif // !defined(__EMSCRIPTEN__)
		    Backend::WebGPU,
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    Backend::Metal,
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		};
		return s_backends;
	}

} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

#if defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi::details {
	extern "C" constinit const auto s_instance_layout = EncodeStorageLayout<Instance>("instance");
	extern "C" constinit const auto s_physical_device_layout =
	    EncodeStorageLayout<PhysicalDevice>("physical_device");
} // namespace fyuu_rhi::details
#endif // defined(FYUU_RHI_MEASURE_STORAGE)
/// @}

/** @name Logical device and resource factories */
/// @{
#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	LogicalDevice::LogicalDevice() noexcept = default;

	LogicalDevice::LogicalDevice(details::LogicalDevice&& impl) noexcept : m_impl(std::move(impl)) {
	}

	LogicalDevice::LogicalDevice(LogicalDevice&&) noexcept = default;
	LogicalDevice& LogicalDevice::operator=(LogicalDevice&&) noexcept = default;
	LogicalDevice::~LogicalDevice() noexcept = default;

	void LogicalDevice::RebindSinks(std::span<log::Sink* const> sinks) {
		if (!m_impl) {
			throw std::logic_error("Cannot rebind sinks on an empty logical device");
		}
		std::visit(
		    [sinks]<class Native>(Native& native) {
			    fyuu_rhi::RebindSinks<Native>{native}(sinks);
		    },
		    m_impl->native
		);
	}

	execution::CommandScheduler LogicalDevice::CreateScheduler() {
		if (!m_impl) {
			throw std::logic_error("Cannot create a scheduler on an empty logical device");
		}
		return std::visit(
		    []<class Native>(Native& native) -> execution::CommandScheduler {
			    return execution::CommandScheduler{
			        details::CommandScheduler{fyuu_rhi::CreateScheduler<Native>{native}()}
			    };
		    },
		    m_impl->native
		);
	}

	Resource LogicalDevice::CreateBuffer(std::size_t size_in_bytes, ResourceFlags const& flags) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a buffer on an empty logical device");
		}
		return std::visit(
		    [size_in_bytes, &flags]<class Native>(Native& native) -> Resource {
			    return Resource{
			        details::Resource{fyuu_rhi::CreateBuffer<Native>{native}(size_in_bytes, flags)}
			    };
		    },
		    m_impl->native
		);
	}

	Resource LogicalDevice::CreateTexture(
	    std::size_t width,
	    std::size_t height,
	    std::size_t depth_arr_layers,
	    std::size_t mip_lvl_cnt,
	    ResourceFlags const& flags,
	    TextureClearValue const& clear_value
	) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a texture on an empty logical device");
		}
		return std::visit(
		    [&]<class Native>(Native& native) -> Resource {
			    return Resource{details::Resource{fyuu_rhi::CreateTexture<Native>{
			        native
			    }(width, height, depth_arr_layers, mip_lvl_cnt, flags, clear_value)}};
		    },
		    m_impl->native
		);
	}

	Resource LogicalDevice::CreateBottomLevelAccelerationStructure(std::uint32_t vertex_count) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a BLAS on an empty logical device");
		}
		return std::visit(
		    [vertex_count]<class Native>(Native const& native) -> Resource {
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			    if constexpr (std::is_same_v<Native, metal::LogicalDevice>) {
				    throw std::logic_error("Metal BLAS creation is not implemented");
			    } else
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			    {
				    return Resource{
				        details::Resource{fyuu_rhi::CreateBottomLevelAccelerationStructure<Native>{
				            native
				        }(vertex_count)}
				    };
			    }
		    },
		    m_impl->native
		);
	}

	Resource LogicalDevice::CreateTopLevelAccelerationStructure(
	    std::span<AccelerationStructureInstance const> instances
	) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a TLAS on an empty logical device");
		}
		return std::visit(
		    [instances]<class Native>(Native const& native) -> Resource {
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			    if constexpr (std::is_same_v<Native, metal::LogicalDevice>) {
				    throw std::logic_error("Metal TLAS creation is not implemented");
			    } else
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			    {
				    return Resource{details::Resource{
				        fyuu_rhi::CreateTopLevelAccelerationStructure<Native>{native}(instances)
				    }};
			    }
		    },
		    m_impl->native
		);
	}

	Sampler LogicalDevice::CreateSampler(SamplerDescriptor const& descriptor) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a sampler on an empty logical device");
		}
		return std::visit(
		    [&descriptor]<class Native>(Native& native) -> Sampler {
			    return Sampler{
			        details::Sampler{fyuu_rhi::CreateSampler<Native>{native}(descriptor)}
			    };
		    },
		    m_impl->native
		);
	}

	Pipeline LogicalDevice::CreateGraphicsPipeline(
	    pipeline::GraphicsPipelineDescriptor const& descriptor
	) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a graphics pipeline on an empty logical device");
		}
		return std::visit(
		    [&descriptor]<class Native>(Native& native) -> Pipeline {
			    return Pipeline{
			        details::Pipeline{fyuu_rhi::CreateGraphicsPipeline<Native>{native}(descriptor)}
			    };
		    },
		    m_impl->native
		);
	}

	Pipeline LogicalDevice::CreateComputePipeline(
	    pipeline::ComputePipelineDescriptor const& descriptor
	) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a compute pipeline on an empty logical device");
		}
		return std::visit(
		    [&descriptor]<class Native>(Native& native) -> Pipeline {
			    return Pipeline{
			        details::Pipeline{fyuu_rhi::CreateComputePipeline<Native>{native}(descriptor)}
			    };
		    },
		    m_impl->native
		);
	}

	Pipeline LogicalDevice::CreateRayTracingPipeline(
	    pipeline::RayTracingPipelineDescriptor const& descriptor
	) {
		if (!m_impl) {
			throw std::logic_error(
			    "Cannot create a ray tracing pipeline on an empty logical device"
			);
		}
		return std::visit(
		    [&descriptor]<class Native>(Native const& native) -> Pipeline {
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			    if constexpr (std::is_same_v<Native, metal::LogicalDevice>) {
				    throw std::logic_error(
				        "Metal ray tracing pipeline creation is not implemented"
				    );
			    } else
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			    {
				    return Pipeline{details::Pipeline{
				        fyuu_rhi::CreateRayTracingPipeline<Native>{native}(descriptor)
				    }};
			    }
		    },
		    m_impl->native
		);
	}
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

#if defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi::details {
	extern "C" constinit const auto s_logical_device_layout =
	    EncodeStorageLayout<LogicalDevice>("logical_device");
} // namespace fyuu_rhi::details
#endif // defined(FYUU_RHI_MEASURE_STORAGE)
/// @}

/** @name Resources, views, mapping and samplers */
/// @{
#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	View::View() noexcept = default;
	View::View(details::View&& impl) noexcept : m_impl(std::move(impl)) {
	}
	View::View(View&&) noexcept = default;
	View& View::operator=(View&&) noexcept = default;
	View::~View() noexcept = default;

	Resource::Resource() noexcept = default;

	Resource::Resource(details::Resource&& impl) noexcept : m_impl(std::move(impl)) {
	}

	Resource::Resource(Resource&&) noexcept = default;
	Resource& Resource::operator=(Resource&&) noexcept = default;
	Resource::~Resource() noexcept = default;

	std::uintptr_t Resource::GetBottomLevelAddress() const {
		if (!m_impl) {
			throw std::logic_error("Cannot query a BLAS address on an empty resource");
		}
		return std::visit(
		    []<class Native>(Native const& native) {
			    return fyuu_rhi::GetBottomLevelAddress<Native>{native}();
		    },
		    m_impl->native
		);
	}

	View Resource::CreateBufferView(
	    std::size_t offset,
	    std::size_t range,
	    ResourceFlags const& flags
	) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a view from an empty resource");
		}
		if (!range) {
			throw std::invalid_argument("A buffer view requires a nonempty byte range");
		}
		return std::visit(
		    [&]<class Native>(Native const& native) {
			    return View{
			        details::View{fyuu_rhi::CreateBufferView<Native>{native}(offset, range, flags)}
			    };
		    },
		    m_impl->native
		);
	}

	View Resource::CreateTextureView(
	    std::size_t base_mip_lvl,
	    std::size_t mip_lvl_cnt,
	    std::size_t base_arr_layer,
	    std::size_t arr_layer_cnt,
	    ResourceFlags const& flags
	) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a view from an empty resource");
		}
		if (!mip_lvl_cnt || !arr_layer_cnt) {
			throw std::invalid_argument("A texture view requires nonempty mip and layer ranges");
		}
		return std::visit(
		    [&]<class Native>(Native const& native) {
			    return View{details::View{fyuu_rhi::CreateTextureView<Native>{
			        native
			    }(base_mip_lvl, mip_lvl_cnt, base_arr_layer, arr_layer_cnt, flags)}};
		    },
		    m_impl->native
		);
	}

	ResourceMapScope Resource::Map(ResourceDataRange range) {
		if (!m_impl) {
			throw std::logic_error("Cannot map an empty resource");
		}
		if (range.offset % MapOffsetAlignment || (range.size && range.size % MapSizeAlignment)) {
			throw std::invalid_argument(
			    "Map requires an eight-byte-aligned offset and a four-byte-aligned size"
			);
		}
		auto mapping = std::visit(
		    [range]<class Native>(Native& native) -> ResourceMapping {
			    return MapResource<Native>{native}(range);
		    },
		    m_impl->native
		);
		return ResourceMapScope{
		    mapping.m_context,
		    mapping.m_data.data(),
		    mapping.m_offset,
		    mapping.m_data.size(),
		    mapping.m_writable && !mapping.m_data.empty(),
		    std::exchange(mapping.Unmap, nullptr)
		};
	}

	void ResourceMapScope::Reset() noexcept {
		if (Unmap) {
			Unmap(m_context, {m_offset, m_size}, m_writable);
			Unmap = nullptr;
			m_context = nullptr;
			m_data = nullptr;
			m_offset = 0u;
			m_size = 0u;
			m_writable = false;
		}
	}

	ResourceMapScope::ResourceMapScope(ResourceMapScope&& other) noexcept :
	    m_context(std::exchange(other.m_context, nullptr)),
	    m_data(std::exchange(other.m_data, nullptr)), m_offset(std::exchange(other.m_offset, 0u)),
	    m_size(std::exchange(other.m_size, 0u)), m_writable(std::exchange(other.m_writable, false)),
	    Unmap(std::exchange(other.Unmap, nullptr)) {
	}

	ResourceMapScope& ResourceMapScope::operator=(ResourceMapScope&& other) noexcept {
		if (this != &other) {
			Reset();
			m_context = std::exchange(other.m_context, nullptr);
			m_data = std::exchange(other.m_data, nullptr);
			m_offset = std::exchange(other.m_offset, 0u);
			m_size = std::exchange(other.m_size, 0u);
			m_writable = std::exchange(other.m_writable, false);
			Unmap = std::exchange(other.Unmap, nullptr);
		}
		return *this;
	}

	ResourceMapScope::~ResourceMapScope() noexcept {
		Reset();
	}

	void ResourceMapScope::Write(std::span<std::byte const> data) {
		if (!m_writable) {
			throw std::logic_error("Writing requires an active HostVisible mapping");
		}
		if (data.size() > m_size) {
			throw std::out_of_range("The write exceeds the mapped interval");
		}
		if (!data.empty()) {
			std::memmove(m_data, data.data(), data.size());
		}
	}

} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi {
#if !defined(FYUU_RHI_MEASURE_STORAGE)
	Sampler::Sampler() noexcept = default;

	Sampler::Sampler(details::Sampler&& impl) noexcept : m_impl(std::move(impl)) {
	}

	Sampler::Sampler(Sampler&&) noexcept = default;
	Sampler& Sampler::operator=(Sampler&&) noexcept = default;
	Sampler::~Sampler() noexcept = default;

#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
} // namespace fyuu_rhi

#if defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi::details {
	extern "C" constinit const auto s_resource_layout = EncodeStorageLayout<Resource>("resource");
	extern "C" constinit const auto s_view_layout = EncodeStorageLayout<View>("view");
	extern "C" constinit const auto s_sampler_layout = EncodeStorageLayout<Sampler>("sampler");
} // namespace fyuu_rhi::details
#endif // defined(FYUU_RHI_MEASURE_STORAGE)
/// @}

/** @name Pipelines and resource groups */
/// @{
#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	ResourceGroup::ResourceGroup() noexcept = default;

	ResourceGroup::ResourceGroup(details::ResourceGroup&& impl) noexcept : m_impl(std::move(impl)) {
	}

	ResourceGroup::ResourceGroup(ResourceGroup&&) noexcept = default;
	ResourceGroup& ResourceGroup::operator=(ResourceGroup&&) noexcept = default;
	ResourceGroup::~ResourceGroup() noexcept = default;

	std::string_view ResourceGroup::GetName() const noexcept {
		if (!m_impl) {
			return {};
		}
		return std::visit(
		    []<class Native>(Native const& native) noexcept {
			    return fyuu_rhi::GetResourceGroupName<Native>{native}();
		    },
		    m_impl->native
		);
	}

	ResourceGroupBuilder::ResourceGroupBuilder() noexcept = default;

	ResourceGroupBuilder::ResourceGroupBuilder(details::ResourceGroupBuilder&& impl) noexcept :
	    m_impl(std::move(impl)) {
	}

	ResourceGroupBuilder::ResourceGroupBuilder(ResourceGroupBuilder&&) noexcept = default;
	ResourceGroupBuilder& ResourceGroupBuilder::operator=(ResourceGroupBuilder&&) noexcept =
	    default;
	ResourceGroupBuilder::~ResourceGroupBuilder() noexcept = default;

	void ResourceGroupBuilder::BindBuffer(
	    std::string_view path,
	    Resource const& buffer,
	    std::size_t offset,
	    std::size_t size,
	    std::uint32_t array_element
	) {
		VisitNative(
		    [&]<class Builder, class NativeResource>(
		        Builder& builder,
		        NativeResource const& native
		    ) {
			    auto Bind = fyuu_rhi::BindBuffer<Builder, NativeResource>{builder};
			    return Bind(path, native, offset, size, array_element);
		    },
		    buffer
		);
	}

	void ResourceGroupBuilder::BindView(
	    std::string_view path,
	    View const& view,
	    std::uint32_t array_element
	) {
		VisitNative(
		    [&]<class Builder, class NativeView>(Builder& builder, NativeView const& native) {
			    auto Bind = fyuu_rhi::BindView<Builder, NativeView>{builder};
			    return Bind(path, native, array_element);
		    },
		    view
		);
	}

	void ResourceGroupBuilder::BindSampler(
	    std::string_view path,
	    Sampler const& sampler,
	    std::uint32_t array_element
	) {
		VisitNative(
		    [&]<class Builder, class NativeSampler>(Builder& builder, NativeSampler const& native) {
			    auto Bind = fyuu_rhi::BindSampler<Builder, NativeSampler>{builder};
			    return Bind(path, native, array_element);
		    },
		    sampler
		);
	}

	void ResourceGroupBuilder::BindCombined(
	    std::string_view path,
	    View const& view,
	    Sampler const& sampler,
	    std::uint32_t array_element
	) {
		VisitNative(
		    [&]<class Builder, class NativeView, class NativeSampler>(
		        Builder& builder,
		        NativeView const& native_view,
		        NativeSampler const& native_sampler
		    ) {
			    auto Bind = fyuu_rhi::BindCombined<Builder, NativeView, NativeSampler>{builder};
			    return Bind(path, native_view, native_sampler, array_element);
		    },
		    view,
		    sampler
		);
	}

	void ResourceGroupBuilder::BindAccelerationStructure(
	    std::string_view path,
	    Resource const& structure,
	    std::uint32_t array_element
	) {
		VisitNative(
		    [&]<class Builder, class NativeResource>(
		        Builder& builder,
		        NativeResource const& native
		    ) {
			    auto Bind = fyuu_rhi::BindAccelerationStructure<Builder, NativeResource>{builder};
			    return Bind(path, native, array_element);
		    },
		    structure
		);
	}

	ResourceGroup ResourceGroupBuilder::Build() {
		if (!m_impl) {
			throw std::logic_error("Cannot build an empty resource group builder");
		}
		auto group = std::visit(
		    []<class Native>(Native& native) {
			    return ResourceGroup{
			        details::ResourceGroup{fyuu_rhi::BuildResourceGroup<Native>{native}()}
			    };
		    },
		    m_impl->native
		);
		m_impl = {};
		return group;
	}

	Pipeline::Pipeline() noexcept = default;

	Pipeline::Pipeline(details::Pipeline&& impl) noexcept : m_impl(std::move(impl)) {
	}

	Pipeline::Pipeline(Pipeline&&) noexcept = default;
	Pipeline& Pipeline::operator=(Pipeline&&) noexcept = default;
	Pipeline::~Pipeline() noexcept = default;

	std::vector<pipeline::GlobalVariableMetadata> Pipeline::GetGlobalVariables() const {
		if (!m_impl) {
			throw std::logic_error("Cannot reflect global variables of an empty pipeline");
		}
		return std::visit(
		    []<class Native>(Native const& native) {
			    return fyuu_rhi::GetGlobalVariables<Native>{native}();
		    },
		    m_impl->native
		);
	}

	ResourceGroupBuilder Pipeline::CreateResourceGroupBuilder(std::string_view name) {
		if (!m_impl) {
			throw std::logic_error("Cannot create a resource group on an empty pipeline");
		}
		return std::visit(
		    [name]<class Native>(Native& native) {
			    return ResourceGroupBuilder{details::ResourceGroupBuilder{
			        fyuu_rhi::CreateResourceGroupBuilder<Native>{native}(name)
			    }};
		    },
		    m_impl->native
		);
	}
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

#if defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi::details {
	extern "C" constinit const auto s_pipeline_layout = EncodeStorageLayout<Pipeline>("pipeline");
	extern "C" constinit const auto s_resource_group_builder_layout =
	    EncodeStorageLayout<ResourceGroupBuilder>("resource_group_builder");
	extern "C" constinit const auto s_resource_group_layout =
	    EncodeStorageLayout<ResourceGroup>("resource_group");
} // namespace fyuu_rhi::details
#endif // defined(FYUU_RHI_MEASURE_STORAGE)
/// @}

#if !defined(FYUU_RHI_MEASURE_STORAGE)

/** @name Execution plans, command bindings and submission handles */
/// @{
namespace fyuu_rhi::execution::details {
	ExecutionPlan::ExecutionPlan() noexcept = default;

	ExecutionPlan::ExecutionPlan(
	    CommandExecutionBindings const& bindings,
	    std::vector<ExecutionBatch>&& batches,
	    std::vector<std::vector<ExecutionBoundaryAccess>>&& first_accesses,
	    std::vector<std::vector<ExecutionBoundaryAccess>>&& last_accesses
	) :
	    m_bindings(bindings), m_batches(std::move(batches)),
	    m_first_accesses(std::move(first_accesses)), m_last_accesses(std::move(last_accesses)) {
	}

	ExecutionPlan::ExecutionPlan(ExecutionPlan&&) noexcept = default;
	ExecutionPlan& ExecutionPlan::operator=(ExecutionPlan&&) noexcept = default;
	ExecutionPlan::~ExecutionPlan() noexcept = default;

	CommandExecutionBindings::CommandExecutionBindings() noexcept :
	    m_impl(fyuu_rhi::details::CommandExecutionBindings{}) {
	}

	CommandExecutionBindings::CommandExecutionBindings(CommandScheduler const& scheduler) noexcept :
	    CommandExecutionBindings() {
#if !defined(__EMSCRIPTEN__)
		if (scheduler != CommandScheduler{}) {
			scheduler.VisitNative({}, [this]<class Native>(Native const&) {
#if defined(__APPLE__)
				if constexpr (std::is_same_v<Native, metal::CommandScheduler>) {
					m_impl->native.emplace<metal::CommandExecutionBindings>();
				}
#else
#if defined(_WIN32) || defined(__linux__)
				if constexpr (std::is_same_v<Native, opengl::CommandScheduler>) {
					m_impl->native.emplace<opengl::CommandExecutionBindings>();
				}
#endif // defined(_WIN32) || defined(__linux__)
				if constexpr (std::is_same_v<Native, vulkan::CommandScheduler>) {
					m_impl->native.emplace<vulkan::CommandExecutionBindings>();
				}
#endif // defined(__APPLE__)
				if constexpr (std::is_same_v<Native, webgpu::CommandScheduler>) {
					m_impl->native.emplace<webgpu::CommandExecutionBindings>();
				}
			});
		}
#endif
	}

	/** @brief Copies the binding slots while retaining the registered native handles. */
	CommandExecutionBindings::CommandExecutionBindings(CommandExecutionBindings const& other) :
	    m_impl(std::as_const(*other.m_impl.get())) {
	}

	CommandExecutionBindings::CommandExecutionBindings(CommandExecutionBindings&&) noexcept =
	    default;
	CommandExecutionBindings& CommandExecutionBindings::operator=(
	    CommandExecutionBindings&&
	) noexcept = default;
	CommandExecutionBindings::~CommandExecutionBindings() noexcept = default;

	void CommandExecutionBindings::Bind(std::size_t index, Resource const& resource) {
		execution::CommandGraphBindingPassKey key;
		resource.VisitNative(
		    key,
		    [&]<class NativeBindings, class NativeObject>(
		        NativeBindings& bindings,
		        NativeObject const& native
		    ) {
			    fyuu_rhi::AppendCommandBinding<NativeBindings, NativeObject>{
			        bindings
			    }(index, native);
		    },
		    m_impl->native
		);
	}

	void CommandExecutionBindings::Bind(std::size_t index, View const& view) {
		execution::CommandGraphBindingPassKey key;
		view.VisitNative(
		    key,
		    [&]<class NativeBindings, class NativeObject>(
		        NativeBindings& bindings,
		        NativeObject const& native
		    ) {
			    fyuu_rhi::AppendCommandBinding<NativeBindings, NativeObject>{
			        bindings
			    }(index, native);
		    },
		    m_impl->native
		);
	}

	void CommandExecutionBindings::Bind(std::size_t index, Pipeline const& pipeline) {
		execution::CommandGraphBindingPassKey key;
		pipeline.VisitNative(
		    key,
		    [&]<class NativeBindings, class NativeObject>(
		        NativeBindings& bindings,
		        NativeObject const& native
		    ) {
			    fyuu_rhi::AppendCommandBinding<NativeBindings, NativeObject>{
			        bindings
			    }(index, native);
		    },
		    m_impl->native
		);
	}

	void CommandExecutionBindings::Bind(std::size_t index, ResourceGroup const& group) {
		execution::CommandGraphBindingPassKey key;
		group.VisitNative(
		    key,
		    [&]<class NativeBindings, class NativeObject>(
		        NativeBindings& bindings,
		        NativeObject const& native
		    ) {
			    fyuu_rhi::AppendCommandBinding<NativeBindings, NativeObject>{
			        bindings
			    }(index, native);
		    },
		    m_impl->native
		);
	}

	std::size_t CommandExecutionBindings::AddPresentationTarget(PlatformHandle&& target) {
		return std::visit(
		    [&](auto& bindings) {
			    auto const index = bindings.presentation_targets.size();
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
			    if constexpr (std::is_same_v<
			                      std::remove_cvref_t<decltype(bindings)>, opengl::CommandExecutionBindings>) {
				    if (std::holds_alternative<WaylandPlatformHandle>(target)) {
					    bindings.presentation_targets.emplace_back(
					        std::in_place_type<opengl::SharedWaylandTarget>,
					        std::get<WaylandPlatformHandle>(target)
					    );
					    return index;
				    }
			    }
#endif
			    bindings.presentation_targets.emplace_back(std::move(target));
			    return index;
		    },
		    m_impl->native
		);
	}

	std::size_t CommandExecutionBindings::ResourceCount() const noexcept {
		return std::visit(
		    [](auto const& bindings) noexcept {
			    return bindings.resources.size();
		    },
		    m_impl->native
		);
	}

	std::size_t CommandExecutionBindings::ViewCount() const noexcept {
		return std::visit(
		    [](auto const& bindings) noexcept {
			    return bindings.views.size();
		    },
		    m_impl->native
		);
	}

	std::size_t CommandExecutionBindings::PipelineCount() const noexcept {
		return std::visit(
		    [](auto const& bindings) noexcept {
			    return bindings.pipelines.size();
		    },
		    m_impl->native
		);
	}

	std::size_t CommandExecutionBindings::ResourceGroupCount() const noexcept {
		return std::visit(
		    [](auto const& bindings) noexcept {
			    return bindings.resource_groups.size();
		    },
		    m_impl->native
		);
	}

	std::size_t CommandExecutionBindings::PresentationTargetCount() const noexcept {
		return std::visit(
		    [](auto const& bindings) noexcept {
			    return bindings.presentation_targets.size();
		    },
		    m_impl->native
		);
	}

	void EnqueueOperation(
	    IOperation* op,
	    CommandScheduler const& scheduler,
	    ExecutionPlan const& plan,
	    std::optional<ReadbackOutput> const& output
	) {
		scheduler.VisitNative({}, [&]<class NativeScheduler>(NativeScheduler const& native) {
			plan.VisitNative([&]<class NativeBindings>(
			                     NativeBindings const& bindings,
			                     std::span<ExecutionBatch const> batches
			                 ) {
				fyuu_rhi::EnqueueOperation<NativeScheduler, NativeBindings>{}(
				    op,
				    native,
				    bindings,
				    batches,
				    output
				);
			});
		});
	}
} // namespace fyuu_rhi::execution::details
/// @}

/** @name Command scheduling and graph construction */
/// @{
namespace fyuu_rhi::execution {
	CommandScheduler::CommandScheduler() noexcept = default;

	CommandScheduler::CommandScheduler(fyuu_rhi::details::CommandScheduler&& impl) noexcept :
	    m_impl(std::move(impl)) {
	}

	CommandScheduler::CommandScheduler(CommandScheduler const& other) noexcept {
		if (other.m_impl) {
			m_impl = decltype(m_impl){std::as_const(*other.m_impl.get())};
		}
	}

	CommandScheduler& CommandScheduler::operator=(CommandScheduler const& other) noexcept {
		if (this != &other) {
			*this = CommandScheduler{other};
		}
		return *this;
	}

	CommandScheduler::CommandScheduler(CommandScheduler&&) noexcept = default;
	CommandScheduler& CommandScheduler::operator=(CommandScheduler&&) noexcept = default;
	CommandScheduler::~CommandScheduler() noexcept = default;

	bool CommandScheduler::operator==(CommandScheduler const& other) const noexcept {
		if (!m_impl || !other.m_impl) {
			return !m_impl && !other.m_impl;
		}
		return m_impl->native == other.m_impl->native;
	}

	CommandGraphBuilder CommandScheduler::schedule() const noexcept {
		return CommandGraphBuilder{{}, *this};
	}

	details::ExecutionNode& CommandGraphBuilder::GetNode(std::size_t id) {
		if (id >= m_graph.nodes.size() || m_graph.nodes[id].id != id) {
			throw std::out_of_range("Command graph node does not exist");
		}
		return m_graph.nodes[id];
	}

	CommandGraphBuilder::Node CommandGraphBuilder::CreateNode(
	    QueueType queue,
	    std::optional<Node> const& dependency
	) {
		auto id = m_graph.nodes.size();
		m_graph.nodes.push_back({.id = id, .queue = queue});
		Node node{this, id};
		if (dependency) {
			node.DependsOn(*dependency);
		}
		return node;
	}

	CommandGraphBuilder::Node& CommandGraphBuilder::Node::DependsOn(Node const& dependency) {
		if (m_builder != dependency.m_builder) {
			throw std::invalid_argument("Command graph dependency belongs to another builder");
		}
		m_builder->GetNode(m_index).dependencies.emplace_back(dependency.m_index);
		return *this;
	}

	CommandGraphBuilder::Node& CommandGraphBuilder::Node::Access(ResourceAccess const& access) {
		m_builder->GetNode(m_index).accesses.emplace_back(access);
		return *this;
	}

	std::size_t CommandGraphBuilder::RegisterResource(Resource const& resource) {
		auto const index = m_graph.bindings.ResourceCount();
		m_graph.bindings.Bind(index, resource);
		return index;
	}

	std::size_t CommandGraphBuilder::RegisterView(View const& view) {
		auto const index = m_graph.bindings.ViewCount();
		m_graph.bindings.Bind(index, view);
		return index;
	}

	std::size_t CommandGraphBuilder::RegisterPipeline(Pipeline const& pipeline) {
		auto const index = m_graph.bindings.PipelineCount();
		m_graph.bindings.Bind(index, pipeline);
		return index;
	}

	std::size_t CommandGraphBuilder::RegisterResourceGroup(ResourceGroup const& resource_group) {
		auto const index = m_graph.bindings.ResourceGroupCount();
		m_graph.bindings.Bind(index, resource_group);
		return index;
	}
} // namespace fyuu_rhi::execution
/// @}
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

/** @name Execution handle storage measurements */
/// @{
#if defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi::details {
	extern "C" constinit const auto s_command_execution_bindings_layout =
	    EncodeStorageLayout<CommandExecutionBindings>("command_execution_bindings");
	extern "C" constinit const auto s_command_scheduler_layout =
	    EncodeStorageLayout<CommandScheduler>("command_scheduler");
} // namespace fyuu_rhi::details
#endif // defined(FYUU_RHI_MEASURE_STORAGE)
/// @}
