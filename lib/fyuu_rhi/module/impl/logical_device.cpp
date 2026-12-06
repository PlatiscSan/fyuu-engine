module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <cstdint>

#include <variant>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :logical_device;
import :logical_device_dispatch;
import :logical_device_factory;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
import :d3d12_logical_device;
import :d3d12_data;
#endif // defined(_WIN32)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
import :metal_command_scheduler;
import :metal_logical_device;
#elif !defined(__EMSCRIPTEN__)
import :opengl_command_scheduler;
import :opengl_logical_device;
import :opengl_data;
import :vulkan_logical_device;
import :vulkan_data;
import :vulkan_command_scheduler;
#endif // defined(__APPLE__)
import :webgpu_logical_device;
import :webgpu_command_scheduler;

namespace fyuu_rhi {

	LogicalDevice::LogicalDevice() noexcept = default;
	LogicalDevice::LogicalDevice(ImplementationStorage&& impl) noexcept : m_impl(std::move(impl)) {
	}
	LogicalDevice::LogicalDevice(LogicalDevice&& other) noexcept = default;
	LogicalDevice& LogicalDevice::operator=(LogicalDevice&& other) noexcept = default;
	LogicalDevice::~LogicalDevice() noexcept = default;

	Resource LogicalDevice::CreateBuffer(std::size_t size_in_bytes, ResourceFlags const& flags) {
		if (!m_impl) {
			throw std::runtime_error("Cannot create a buffer from an empty logical device");
		}
		if (flags.Contains(ResourceFlagBits::AccelerationStructure)) {
			throw std::invalid_argument("Use the dedicated BLAS or TLAS creation method");
		}
		if (flags.Contains(ResourceFlagBits::AccelerationStructureInput) &&
		    flags.Contains(ResourceFlagBits::AccelerationStructureScratch)) {
			throw std::invalid_argument(
			    "Acceleration structure input and scratch require separate buffers"
			);
		}
		return std::visit(
		    [size_in_bytes, &flags]<class NativeLogicalDevice>(NativeLogicalDevice& native) {
			    return fyuu_rhi::CreateBuffer<NativeLogicalDevice>{&native}(size_in_bytes, flags);
		    },
		    m_impl->native
		);
	}

	AccelerationStructureBuildResources LogicalDevice::CreateBottomLevelAccelerationStructure(
	    std::uint32_t vertex_count
	) {
		if (!m_impl || vertex_count == 0u || vertex_count % 3u != 0u) {
			throw std::invalid_argument(
			    "A BLAS requires a valid device and a non-empty triangle list"
			);
		}
		return std::visit(
		    [vertex_count]<class Native>(Native& native) {
			    return CreateAccelerationStructure<Native>{&native}(vertex_count);
		    },
		    m_impl->native
		);
	}

	AccelerationStructureBuildResources LogicalDevice::CreateTopLevelAccelerationStructure(
	    std::span<AccelerationStructureInstance const> instances
	) {
		if (!m_impl || instances.empty() || instances.size() > ~std::uint32_t{0}) {
			throw std::invalid_argument("A TLAS requires a valid device and at least one instance");
		}
		for (auto const& instance : instances) {
			if (!instance.bottom_level || instance.instance_id >= (1u << 24u) ||
			    instance.hit_group_offset >= (1u << 24u)) {
				throw std::invalid_argument("Invalid TLAS instance");
			}
		}
		return std::visit(
		    [instances]<class Native>(Native& native) {
			    return fyuu_rhi::CreateTopLevelAccelerationStructure(&native, instances);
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
			throw std::runtime_error("Cannot create a texture from an empty logical device");
		}
		if (flags.Contains(ResourceFlagBits::AccelerationStructure) ||
		    flags.Contains(ResourceFlagBits::AccelerationStructureInput) ||
		    flags.Contains(ResourceFlagBits::AccelerationStructureScratch)) {
			throw std::invalid_argument("Acceleration structure flags require a buffer");
		}
		return std::visit(
		    [&]<class NativeLogicalDevice>(NativeLogicalDevice& native) {
			    return fyuu_rhi::CreateTexture<NativeLogicalDevice>{
			        &native
			    }(width, height, depth_arr_layers, mip_lvl_cnt, flags, clear_value);
		    },
		    m_impl->native
		);
	}

	Sampler LogicalDevice::CreateSampler(SamplerDescriptor const& descriptor) {
		if (!m_impl) {
			throw std::runtime_error("Cannot create a sampler from an empty logical device");
		}
		return std::visit(
		    [&descriptor]<class NativeLogicalDevice>(NativeLogicalDevice& native) {
			    return fyuu_rhi::CreateSampler<NativeLogicalDevice>{&native}(descriptor);
		    },
		    m_impl->native
		);
	}

	Pipeline LogicalDevice::CreateGraphicsPipeline(
	    pipeline::GraphicsPipelineDescriptor const& descriptor
	) {
		if (!m_impl) {
			throw std::runtime_error(
			    "Cannot create a graphics pipeline from an empty logical device"
			);
		}
		using Stage = pipeline::Stage;
		using EntryPoint = pipeline::SlangPipelineProgramDescriptor::EntryPoint;
		auto entries = descriptor.program.entry_points;
		auto mesh_count = std::ranges::count(entries, Stage::Mesh, &EntryPoint::stage);
		auto task_count = std::ranges::count(entries, Stage::Task, &EntryPoint::stage);
		if (std::ranges::any_of(entries, [](EntryPoint const& entry) {
			    return entry.stage >= Stage::RayGeneration;
		    })) {
			throw std::invalid_argument("Graphics pipelines cannot contain ray tracing stages");
		}
		if (mesh_count || task_count) {
			if (mesh_count != 1 || task_count > 1 ||
			    std::ranges::count(entries, Stage::Fragment, &EntryPoint::stage) > 1 ||
			    std::ranges::any_of(
			        entries,
			        [](EntryPoint const& entry) {
				        return entry.stage != Stage::Mesh && entry.stage != Stage::Task &&
				            entry.stage != Stage::Fragment;
			        }
			    ) ||
			    !descriptor.vertex.buffers.empty() || !descriptor.vertex.attributes.empty() ||
			    descriptor.primitive.strip_index_format) {
				throw std::invalid_argument(
				    "A mesh pipeline requires one mesh stage, optional task and fragment stages, "
					"and no vertex input"
				);
			}
			bool mesh_supported_backend = false;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
			mesh_supported_backend = std::holds_alternative<d3d12::LogicalDevice>(m_impl->native);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			mesh_supported_backend |= std::holds_alternative<vulkan::LogicalDevice>(m_impl->native);
			mesh_supported_backend |= std::holds_alternative<opengl::LogicalDevice>(m_impl->native);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			if (!mesh_supported_backend) {
				throw std::runtime_error("Mesh graphics pipelines are unsupported by this backend");
			}
		}
		return std::visit(
		    [&descriptor]<class NativeLogicalDevice>(NativeLogicalDevice& native) {
			    return fyuu_rhi::CreateGraphicsPipeline<NativeLogicalDevice>{&native}(descriptor);
		    },
		    m_impl->native
		);
	}

	Pipeline LogicalDevice::CreateRayTracingPipeline(
	    pipeline::RayTracingPipelineDescriptor const& descriptor
	) {
		if (!m_impl) {
			throw std::runtime_error(
			    "Cannot create a ray tracing pipeline from an empty logical device"
			);
		}
		using Stage = pipeline::Stage;
		using Entry = pipeline::SlangPipelineProgramDescriptor::EntryPoint;
		auto const entries = descriptor.program.entry_points;
		if (std::ranges::count(entries, Stage::RayGeneration, &Entry::stage) != 1 ||
		    std::ranges::any_of(entries, [](Entry const& entry) {
			    return entry.stage < Stage::RayGeneration || entry.stage > Stage::Callable;
		    })) {
			throw std::invalid_argument(
			    "A ray tracing pipeline requires one ray generation entry and only ray tracing "
				"stages"
			);
		}
		auto MatchesStage = [entries](auto const& index, Stage stage) {
			return !index || (*index < entries.size() && entries[*index].stage == stage);
		};
		for (auto const& group : descriptor.hit_groups) {
			if ((!group.closest_hit && !group.any_hit && !group.intersection) ||
			    !MatchesStage(group.closest_hit, Stage::ClosestHit) ||
			    !MatchesStage(group.any_hit, Stage::AnyHit) ||
			    !MatchesStage(group.intersection, Stage::Intersection)) {
				throw std::invalid_argument(
				    "A ray tracing hit group requires valid shader entry indices"
				);
			}
		}
		return std::visit(
		    [&descriptor]<class NativeLogicalDevice>(NativeLogicalDevice& native) {
			    return fyuu_rhi::CreateRayTracingPipeline<NativeLogicalDevice>{&native}(descriptor);
		    },
		    m_impl->native
		);
	}

	Pipeline LogicalDevice::CreateComputePipeline(
	    pipeline::ComputePipelineDescriptor const& descriptor
	) {
		if (!m_impl) {
			throw std::runtime_error(
			    "Cannot create a compute pipeline from an empty logical device"
			);
		}
		return std::visit(
		    [&descriptor]<class NativeLogicalDevice>(NativeLogicalDevice& native) {
			    return fyuu_rhi::CreateComputePipeline<NativeLogicalDevice>{&native}(descriptor);
		    },
		    m_impl->native
		);
	}

	execution::CommandScheduler LogicalDevice::CreateScheduler() {
		if (!m_impl) {
			throw std::runtime_error("Cannot create a scheduler from an empty logical device");
		}
		return std::visit(
		    []<class NativeLogicalDevice>(NativeLogicalDevice& native) {
			    return fyuu_rhi::CreateScheduler<NativeLogicalDevice>{&native}();
		    },
		    m_impl->native
		);
	}

} // namespace fyuu_rhi
