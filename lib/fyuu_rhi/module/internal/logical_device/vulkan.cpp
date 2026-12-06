module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <vector>

#include <algorithm>
#include <iterator>

#include <cstdint>
#include <array>

#include <optional>
#include <string_view>
#include <variant>

#include <ranges>
#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <slang.h>

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:vulkan_logical_device;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :native_operations;
import :cache;
import :log;
import :command_scheduler_factory;
import :logical_device_dispatch;
import :memory_pressure;
import :pipeline;
import :pipeline_factory;
import :resource_factory;
import :sampler;
import :sampler_factory;
import :slang;
import :vulkan_data;
import :vulkan_utility;

namespace fyuu_rhi::vulkan {

	/**
	 * @brief Translates RHI buffer creation flags into Vulkan buffer usage bits.
	 * @note Not file-local on purpose: the specializations below are emitted in the
	 * translation units that import this partition, and a helper with internal linkage
	 * would leave those emitted bodies with an unresolved reference.
	 */
	inline vk::BufferUsageFlags BufferUsage(ResourceFlags const& flags) noexcept {
		using Bits = fyuu_rhi::ResourceFlagBits;
		vk::BufferUsageFlags result;
		if (flags.Contains(Bits::CopySRC)) {
			result |= vk::BufferUsageFlagBits::eTransferSrc;
		}
		if (flags.Contains(Bits::CopyDST)) {
			result |= vk::BufferUsageFlagBits::eTransferDst;
		}
		if (flags.Contains(Bits::UniformTexelBuffer)) {
			result |= vk::BufferUsageFlagBits::eUniformTexelBuffer;
		}
		if (flags.Contains(Bits::StorageTexelBuffer)) {
			result |= vk::BufferUsageFlagBits::eStorageTexelBuffer;
		}
		if (flags.Contains(Bits::UniformBuffer)) {
			result |= vk::BufferUsageFlagBits::eUniformBuffer;
		}
		if (flags.Contains(Bits::StorageBuffer)) {
			result |= vk::BufferUsageFlagBits::eStorageBuffer;
		}
		if (flags.Contains(Bits::IndexBuffer)) {
			result |= vk::BufferUsageFlagBits::eIndexBuffer;
		}
		if (flags.Contains(Bits::VertexBuffer)) {
			result |= vk::BufferUsageFlagBits::eVertexBuffer;
		}
		if (flags.Contains(Bits::IndirectBuffer)) {
			result |= vk::BufferUsageFlagBits::eIndirectBuffer;
		}
		if (flags.Contains(Bits::AccelerationStructureInput)) {
			result |= vk::BufferUsageFlagBits::eAccelerationStructureBuildInputReadOnlyKHR |
			    vk::BufferUsageFlagBits::eShaderDeviceAddress;
		}
		if (flags.Contains(Bits::AccelerationStructureScratch)) {
			result |= vk::BufferUsageFlagBits::eStorageBuffer |
			    vk::BufferUsageFlagBits::eShaderDeviceAddress;
		}
		return result;
	}

} // namespace fyuu_rhi::vulkan

namespace {

	using namespace fyuu_rhi;
	using namespace fyuu_rhi::pipeline;

	std::string_view SPIRVProfile(std::uint32_t api_version) noexcept {
		if (api_version >= vk::ApiVersion13) {
			return "spirv_1_6";
		}
		if (api_version >= vk::ApiVersion12) {
			return "spirv_1_5";
		}
		if (api_version >= vk::ApiVersion11) {
			return "spirv_1_3";
		}
		return "spirv_1_0";
	}

	vk::ShaderStageFlagBits ShaderStage(Stage stage) {
		switch (stage) {
			case Stage::Vertex:
				return vk::ShaderStageFlagBits::eVertex;
			case Stage::Fragment:
				return vk::ShaderStageFlagBits::eFragment;
			case Stage::TessellationControl:
				return vk::ShaderStageFlagBits::eTessellationControl;
			case Stage::TessellationEvaluation:
				return vk::ShaderStageFlagBits::eTessellationEvaluation;
			case Stage::Geometry:
				return vk::ShaderStageFlagBits::eGeometry;
			case Stage::Compute:
				return vk::ShaderStageFlagBits::eCompute;
			case Stage::Task:
				return vk::ShaderStageFlagBits::eTaskEXT;
			case Stage::Mesh:
				return vk::ShaderStageFlagBits::eMeshEXT;
			case Stage::RayGeneration:
				return vk::ShaderStageFlagBits::eRaygenKHR;
			case Stage::Miss:
				return vk::ShaderStageFlagBits::eMissKHR;
			case Stage::ClosestHit:
				return vk::ShaderStageFlagBits::eClosestHitKHR;
			case Stage::AnyHit:
				return vk::ShaderStageFlagBits::eAnyHitKHR;
			case Stage::Intersection:
				return vk::ShaderStageFlagBits::eIntersectionKHR;
			case Stage::Callable:
				return vk::ShaderStageFlagBits::eCallableKHR;
			default:
				throw std::invalid_argument("Unsupported Vulkan shader stage");
		}
	}

	vk::ShaderStageFlags ShaderStages(std::uint32_t visibility) noexcept {
		vk::ShaderStageFlags result;
		for (
		    auto stage :
		    {Stage::Vertex,
			 Stage::Fragment,
			 Stage::TessellationControl,
			 Stage::TessellationEvaluation,
			 Stage::Geometry,
			 Stage::Compute,
			 Stage::Task,
			 Stage::Mesh,
			 Stage::RayGeneration,
			 Stage::Miss,
			 Stage::ClosestHit,
			 Stage::AnyHit,
			 Stage::Intersection,
			 Stage::Callable}
		) {
			if (visibility & (1u << static_cast<std::uint32_t>(stage))) {
				result |= ShaderStage(stage);
			}
		}
		return result;
	}

	vk::DescriptorType DescriptorType(ResourceFlags const& flags) {
		using Bits = ResourceFlagBits;
		if (flags.Contains(Bits::AccelerationStructure)) {
			return vk::DescriptorType::eAccelerationStructureKHR;
		}
		if (flags.Contains(Bits::SamplerBinding)) {
			return flags.Contains(Bits::TextureBinding) ?
			    vk::DescriptorType::eCombinedImageSampler :
			    vk::DescriptorType::eSampler;
		}
		if (flags.Contains(Bits::UniformBuffer)) {
			return vk::DescriptorType::eUniformBufferDynamic;
		}
		if (flags.Contains(Bits::StorageBuffer)) {
			return vk::DescriptorType::eStorageBufferDynamic;
		}
		if (flags.Contains(Bits::StorageBinding)) {
			return vk::DescriptorType::eStorageImage;
		}
		if (flags.Contains(Bits::TextureBinding)) {
			return vk::DescriptorType::eSampledImage;
		}
		throw std::invalid_argument("Unsupported Vulkan pipeline binding flags");
	}

	vk::CompareOp NativeCompareOperation(CompareOperation operation) noexcept {
		return static_cast<vk::CompareOp>(static_cast<std::uint32_t>(operation));
	}

	vk::StencilOp NativeStencilOperation(StencilOperation operation) noexcept {
		constexpr std::array values{
		    vk::StencilOp::eKeep,
		    vk::StencilOp::eZero,
		    vk::StencilOp::eReplace,
		    vk::StencilOp::eInvert,
		    vk::StencilOp::eIncrementAndClamp,
		    vk::StencilOp::eDecrementAndClamp,
		    vk::StencilOp::eIncrementAndWrap,
		    vk::StencilOp::eDecrementAndWrap
		};
		return values[static_cast<std::size_t>(operation)];
	}

	vk::StencilOpState StencilFace(StencilFaceState const& face) noexcept {
		return {
		    NativeStencilOperation(face.fail_operation),
		    NativeStencilOperation(face.pass_operation),
		    NativeStencilOperation(face.depth_fail_operation),
		    NativeCompareOperation(face.compare)
		};
	}

	vk::BlendFactor NativeBlendFactor(BlendFactor factor) noexcept {
		switch (factor) {
			case BlendFactor::Zero:
				return vk::BlendFactor::eZero;
			case BlendFactor::One:
				return vk::BlendFactor::eOne;
			case BlendFactor::SourceColor:
				return vk::BlendFactor::eSrcColor;
			case BlendFactor::OneMinusSourceColor:
				return vk::BlendFactor::eOneMinusSrcColor;
			case BlendFactor::SourceAlpha:
				return vk::BlendFactor::eSrcAlpha;
			case BlendFactor::OneMinusSourceAlpha:
				return vk::BlendFactor::eOneMinusSrcAlpha;
			case BlendFactor::DestinationColor:
				return vk::BlendFactor::eDstColor;
			case BlendFactor::OneMinusDestinationColor:
				return vk::BlendFactor::eOneMinusDstColor;
			case BlendFactor::DestinationAlpha:
				return vk::BlendFactor::eDstAlpha;
			case BlendFactor::OneMinusDestinationAlpha:
				return vk::BlendFactor::eOneMinusDstAlpha;
			case BlendFactor::SourceAlphaSaturated:
				return vk::BlendFactor::eSrcAlphaSaturate;
			case BlendFactor::Constant:
				return vk::BlendFactor::eConstantColor;
			case BlendFactor::OneMinusConstant:
				return vk::BlendFactor::eOneMinusConstantColor;
			default:
				return vk::BlendFactor::eOne;
		}
	}

	vk::BlendOp NativeBlendOperation(BlendOperation operation) noexcept {
		switch (operation) {
			case BlendOperation::Add:
				return vk::BlendOp::eAdd;
			case BlendOperation::Subtract:
				return vk::BlendOp::eSubtract;
			case BlendOperation::ReverseSubtract:
				return vk::BlendOp::eReverseSubtract;
			case BlendOperation::Min:
				return vk::BlendOp::eMin;
			case BlendOperation::Max:
				return vk::BlendOp::eMax;
			default:
				return vk::BlendOp::eAdd;
		}
	}

	vk::PrimitiveTopology NativePrimitiveTopology(PrimitiveTopology topology) noexcept {
		switch (topology) {
			case PrimitiveTopology::PointList:
				return vk::PrimitiveTopology::ePointList;
			case PrimitiveTopology::LineList:
				return vk::PrimitiveTopology::eLineList;
			case PrimitiveTopology::LineStrip:
				return vk::PrimitiveTopology::eLineStrip;
			case PrimitiveTopology::TriangleStrip:
				return vk::PrimitiveTopology::eTriangleStrip;
			default:
				return vk::PrimitiveTopology::eTriangleList;
		}
	}

	vulkan::Pipeline CreatePipelineInterface(
	    vulkan::LogicalDevice* logical_device,
	    shader::SlangProgram const& program
	) {
		vulkan::Pipeline result;
		result.dispatcher = logical_device->dispatcher;
		result.bindings = MakePipelineBindingMetadata(program.GetInterface());
		result.constant_ranges.reserve(program.GetInterface().push_constants.size());
		std::ranges::transform(
		    program.GetInterface().push_constants,
		    std::back_inserter(result.constant_ranges),
		    [](auto const& range) {
			    return vulkan::Pipeline::ConstantRange{
			        .abi_slot = range.abi_slot,
			        .abi_space = range.abi_space,
			        .offset = range.offset,
			        .size = range.size,
			        .stages = ShaderStages(range.visibility)
			    };
		    }
		);

		std::uint32_t max_space = 0u;
		for (auto const& binding : program.GetInterface().bindings) {
			max_space = std::max(max_space, binding.space);
		}
		std::vector<std::vector<vk::DescriptorSetLayoutBinding>> set_bindings(
		    program.GetInterface().bindings.empty() ? 0u : max_space + 1u
		);
		std::ranges::for_each(
		    std::views::iota(std::size_t{0u}, set_bindings.size()),
		    [&](std::size_t space) {
			    auto bindings = program.GetInterface().bindings |
			        std::views::filter([space](auto const& binding) {
				                    return binding.space == space;
			                    });
			    std::ranges::transform(
			        bindings,
			        std::back_inserter(set_bindings[space]),
			        [](auto const& binding) {
				        return vk::DescriptorSetLayoutBinding(
				            binding.slot,
				            DescriptorType(binding.flags),
				            binding.count,
				            ShaderStages(binding.visibility)
				        );
			        }
			    );
		    }
		);

		result.descriptor_set_layouts.reserve(set_bindings.size());
		std::ranges::transform(
		    set_bindings,
		    std::back_inserter(result.descriptor_set_layouts),
		    [logical_device](auto& bindings) {
			    std::ranges::sort(bindings, {}, &vk::DescriptorSetLayoutBinding::binding);
			    auto raw_layout = logical_device->impl->createDescriptorSetLayout(
			        vk::DescriptorSetLayoutCreateInfo({}, bindings),
			        nullptr,
			        *logical_device->dispatcher
			    );
			    return vk::SharedDescriptorSetLayout(
			        raw_layout,
			        logical_device->impl,
			        {nullptr, *logical_device->dispatcher}
			    );
		    }
		);
		std::vector<vk::DescriptorSetLayout> raw_layouts;
		raw_layouts.reserve(result.descriptor_set_layouts.size());
		std::ranges::transform(
		    result.descriptor_set_layouts,
		    std::back_inserter(raw_layouts),
		    [](auto const& layout) {
			    return *layout;
		    }
		);

		std::vector<vk::PushConstantRange> push_constants;
		push_constants.reserve(result.constant_ranges.size());
		std::ranges::transform(
		    result.constant_ranges,
		    std::back_inserter(push_constants),
		    [](auto const& range) {
			    return vk::PushConstantRange(range.stages, range.offset, range.size);
		    }
		);
		auto raw_pipeline_layout = logical_device->impl->createPipelineLayout(
		    vk::PipelineLayoutCreateInfo({}, raw_layouts, push_constants),
		    nullptr,
		    *logical_device->dispatcher
		);
		result.layout = vk::SharedPipelineLayout(
		    raw_pipeline_layout,
		    logical_device->impl,
		    {nullptr, *logical_device->dispatcher}
		);
		return result;
	}

	std::vector<vk::SharedShaderModule> CreateShaderModules(
	    vulkan::LogicalDevice* logical_device,
	    shader::SlangProgram const& program,
	    std::vector<vk::PipelineShaderStageCreateInfo>& stages
	) {
		std::vector<vk::SharedShaderModule> modules;
		modules.reserve(program.GetEntryPoints().size());
		stages.reserve(program.GetEntryPoints().size());
		std::ranges::transform(
		    program.GetEntryPoints(),
		    std::back_inserter(modules),
		    [logical_device](auto const& entry) {
			    if (entry.code.size() % sizeof(std::uint32_t) != 0u) {
				    throw std::runtime_error("Slang returned misaligned SPIR-V bytecode");
			    }
			    auto raw_module = logical_device->impl->createShaderModule(
			        vk::ShaderModuleCreateInfo(
			            {},
			            entry.code.size(),
			            reinterpret_cast<std::uint32_t const*>(entry.code.data())
			        ),
			        nullptr,
			        *logical_device->dispatcher
			    );
			    return vk::SharedShaderModule(
			        raw_module,
			        logical_device->impl,
			        {nullptr, *logical_device->dispatcher}
			    );
		    }
		);
		std::ranges::transform(
		    std::views::iota(std::size_t{0u}, modules.size()),
		    std::back_inserter(stages),
		    [&](std::size_t index) {
			    return vk::PipelineShaderStageCreateInfo(
			        vk::PipelineShaderStageCreateFlags{},
			        ShaderStage(program.GetEntryPoints()[index].stage),
			        *modules[index],
			        "main"
			    );
		    }
		);
		return modules;
	}

} // namespace

namespace fyuu_rhi {

	template <> struct CreateBuffer<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		Resource operator()(std::size_t size_in_bytes, ResourceFlags const& flags) const {
			if ((flags.Contains(ResourceFlagBits::AccelerationStructureInput) ||
			     flags.Contains(ResourceFlagBits::AccelerationStructureScratch)) &&
			    (!std::ranges::contains(
			         logical_device->enabled_features,
			         vk::StructureType::ePhysicalDeviceAccelerationStructureFeaturesKHR
			     ) ||
			     !std::ranges::contains(
			         logical_device->enabled_features,
			         vk::StructureType::ePhysicalDeviceBufferDeviceAddressFeatures
			     ))) {
				throw std::runtime_error(
				    "Vulkan acceleration structure buffers are unsupported by this device"
				);
			}
			return MakeResource(
			    vulkan::Resource(
			        logical_device->dispatcher,
			        logical_device->memory_allocator.AllocateBuffer(
			            {{},
						 size_in_bytes,
						 vulkan::BufferUsage(flags),
						 vk::SharingMode::eExclusive,
						 0u,
						 nullptr},
			            flags
			        )
			    ),
			    size_in_bytes,
			    flags
			);
		}
	};

	template <> struct CreateAccelerationStructure<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		AccelerationStructureBuildResources Allocate(
		    vk::AccelerationStructureTypeKHR type,
		    std::uint32_t count,
		    vk::Buffer instance_input = {}
		) const {
			auto const& dispatcher = *logical_device->dispatcher;
			auto const& device = *logical_device->impl;
			vk::PhysicalDeviceAccelerationStructurePropertiesKHR limits{};
			vk::PhysicalDeviceProperties2 properties{};
			properties.pNext = &limits;
			logical_device->physical_device->getProperties2(&properties, dispatcher);
			if (count > (type == vk::AccelerationStructureTypeKHR::eBottomLevel ?
			                 limits.maxPrimitiveCount :
			                 limits.maxInstanceCount)) {
				throw std::out_of_range(
				    "Acceleration structure count exceeds the Vulkan device limit"
				);
			}
			auto geometry = vulkan::AccelerationGeometry(type, 0u, count);
			vk::AccelerationStructureBuildGeometryInfoKHR build{};
			build.type = type;
			build.flags = vk::BuildAccelerationStructureFlagBitsKHR::ePreferFastTrace;
			build.geometryCount = 1u;
			build.pGeometries = &geometry;
			auto sizes = device.getAccelerationStructureBuildSizesKHR(
			    vk::AccelerationStructureBuildTypeKHR::eDevice,
			    build,
			    count,
			    dispatcher
			);
			ResourceFlags flags{
			    ResourceFlagBits::DeviceLocal,
			    ResourceFlagBits::AccelerationStructure
			};
			vulkan::Resource resource{
			    logical_device->dispatcher,
			    logical_device->memory_allocator.AllocateBuffer(
			        vk::BufferCreateInfo(
			            {},
			            sizes.accelerationStructureSize,
			            vk::BufferUsageFlagBits::eAccelerationStructureStorageKHR |
			                vk::BufferUsageFlagBits::eShaderDeviceAddress
			        ),
			        flags
			    )
			};
			vk::AccelerationStructureCreateInfoKHR info{};
			info.buffer = resource.allocation.GetBuffer();
			info.size = sizes.accelerationStructureSize;
			info.type = type;
			resource.acceleration = vulkan::Resource::AccelerationState{
			    vk::SharedAccelerationStructureKHR(
			        device.createAccelerationStructureKHR(info, nullptr, dispatcher),
			        logical_device->impl,
			        {nullptr, dispatcher}
			    ),
			    type,
			    count,
			    instance_input,
			    sizes.buildScratchSize,
			    limits.minAccelerationStructureScratchOffsetAlignment
			};
			auto scratch = CreateBuffer<vulkan::LogicalDevice>{logical_device}(
			    sizes.buildScratchSize + limits.minAccelerationStructureScratchOffsetAlignment - 1u,
			    ResourceFlags{
			        ResourceFlagBits::DeviceLocal,
			        ResourceFlagBits::AccelerationStructureScratch
			    }
			);
			return {
			    MakeResource(std::move(resource), sizes.accelerationStructureSize, flags),
			    std::move(scratch),
			    {}
			};
		}

		void RequireSupport() const {
			if (!std::ranges::contains(
			        logical_device->enabled_features,
			        vk::StructureType::ePhysicalDeviceAccelerationStructureFeaturesKHR
			    ) ||
			    !std::ranges::contains(
			        logical_device->enabled_features,
			        vk::StructureType::ePhysicalDeviceBufferDeviceAddressFeatures
			    ) ||
			    !logical_device->dispatcher->vkGetBufferDeviceAddress) {
				throw std::runtime_error(
				    "Vulkan acceleration structures are unsupported by this device"
				);
			}
		}

		AccelerationStructureBuildResources operator()(std::uint32_t vertex_count) const {
			RequireSupport();
			return Allocate(vk::AccelerationStructureTypeKHR::eBottomLevel, vertex_count / 3u);
		}

	};
	/** @brief Validates same-device BLAS instances and creates their packed vulkan TLAS resources. */
	AccelerationStructureBuildResources CreateTopLevelAccelerationStructure(
	    vulkan::LogicalDevice* logical_device,
	    std::span<AccelerationStructureInstance const> instances
	) {
		if (!logical_device || instances.empty() || instances.size() > ~std::uint32_t{0}) {
			throw std::invalid_argument("A TLAS requires a valid device and non-empty instances");
		}
		for (auto const& instance : instances) {
			if (!instance.bottom_level || instance.instance_id >= (1u << 24u) ||
			    instance.hit_group_offset >= (1u << 24u)) {
				throw std::invalid_argument("Invalid TLAS instance");
			}
		}
		CreateAccelerationStructure<vulkan::LogicalDevice> Create{logical_device};
		Create.RequireSupport();
		auto const& device = *logical_device->impl;
		auto const& dispatcher = *logical_device->dispatcher;
		std::vector<vk::AccelerationStructureInstanceKHR> packed;
		packed.reserve(instances.size());
		for (auto const& instance : instances) {
			auto const* resource = instance.bottom_level;
			auto const* native = resource && resource->m_impl ?
			    std::get_if<vulkan::Resource>(&resource->m_impl->native) :
			    nullptr;
			if (!native || !native->acceleration ||
			    native->acceleration->type != vk::AccelerationStructureTypeKHR::eBottomLevel ||
			    native->allocation.GetLogicalDevice().get() != logical_device->impl.get()) {
				throw std::invalid_argument(
				    "A Vulkan TLAS instance requires a BLAS from the same device"
				);
			}
			vk::AccelerationStructureInstanceKHR entry{};
			for (std::size_t row = 0; row < 3; ++row) {
				for (std::size_t col = 0; col < 4; ++col) {
					entry.transform.matrix[row][col] = instance.transform[row * 4 + col];
				}
			}
			entry.setInstanceCustomIndex(instance.instance_id)
			    .setMask(instance.mask)
			    .setInstanceShaderBindingTableRecordOffset(instance.hit_group_offset)
			    .setFlags(vk::GeometryInstanceFlagBitsKHR::eTriangleFacingCullDisable);
			entry.accelerationStructureReference = device.getAccelerationStructureAddressKHR(
			    vk::AccelerationStructureDeviceAddressInfoKHR{
			        native->acceleration->structure.get()
			    },
			    dispatcher
			);
			packed.push_back(entry);
		}
		auto bytes = std::as_bytes(std::span(packed));
		ResourceFlags flags{
		    ResourceFlagBits::HostVisible,
		    ResourceFlagBits::AccelerationStructureInput
		};
		auto input = logical_device->memory_allocator.AllocateBuffer(
		    vk::BufferCreateInfo({}, bytes.size(), vulkan::BufferUsage(flags)),
		    flags
		);
		input.Write(0u, bytes);
		auto result = Create.Allocate(
		    vk::AccelerationStructureTypeKHR::eTopLevel,
		    static_cast<std::uint32_t>(instances.size()),
		    input.GetBuffer()
		);
		result.instance_input = MakeResource(
		    vulkan::Resource{logical_device->dispatcher, std::move(input)},
		    bytes.size(),
		    flags
		);
		return result;

	}

	template <> struct CreateTexture<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const {
			auto default_clear_value = ResolveTextureClearValue(flags, clear_value);
			auto image_type = vulkan::ImageType(flags);
			auto format = vulkan::ResourceFormat(flags);
			return MakeResource(
			    vulkan::Resource(
			        logical_device->dispatcher,
			        logical_device->memory_allocator.AllocateImage(
			            {{},
						 image_type,
						 format,
						 {static_cast<std::uint32_t>(width),
						  static_cast<std::uint32_t>(height),
						  image_type == vk::ImageType::e3D ?
						      static_cast<std::uint32_t>(depth_or_array_layers) :
						      1u},
						 static_cast<std::uint32_t>(mip_levels),
						 image_type == vk::ImageType::e3D ?
						     1u :
						     static_cast<std::uint32_t>(depth_or_array_layers),
						 vulkan::SampleCount(flags),
						 vulkan::ImageTiling(flags),
						 vulkan::ImageUsage(flags, format),
						 vk::SharingMode::eExclusive,
						 0u,
						 nullptr,
						 vk::ImageLayout::eUndefined},
			            flags
			        )
			    ),
			    ResourceTextureExtent{
			        .width = static_cast<std::uint32_t>(width),
			        .height = static_cast<std::uint32_t>(height),
			        .depth_or_array_layers = static_cast<std::uint32_t>(depth_or_array_layers),
			        .mip_levels = static_cast<std::uint32_t>(mip_levels)
			    },
			    flags,
			    default_clear_value
			);
		}
	};

	template <> struct CreateSampler<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		Sampler operator()(SamplerDescriptor const& descriptor) const {
			// VUID-VkSamplerCreateInfo-anisotropyEnable-01070 only allows an enabled
			// anisotropy when the device was created with the samplerAnisotropy
			// feature, and 01071 caps maxAnisotropy at the device limit. The feature is
			// requested together with the other core 1.0 features, so a device that
			// supports it has it enabled here; one that does not keeps isotropic
			// filtering and says so, rather than issuing an invalid sampler.
			bool const anisotropy_available =
			    logical_device->core_features.samplerAnisotropy == vk::True;
			bool const anisotropy_requested = descriptor.max_anisotropy > 1u;
			if (anisotropy_requested && !anisotropy_available) {
				if (auto* log = logical_device->log) {
					log->Warning(
					    "The Vulkan device does not enable samplerAnisotropy; the sampler falls "
					    "back to isotropic filtering"
					);
				}
			}
			bool const anisotropic = anisotropy_requested && anisotropy_available;
			float const max_anisotropy = anisotropic ?
			    (std::min)(static_cast<float>(descriptor.max_anisotropy),
				           logical_device->max_sampler_anisotropy) :
			    1.0f;
			vk::Sampler raw = logical_device->impl->createSampler(
			    {{},
				 vulkan::Filter(descriptor.mag_filter),
				 vulkan::Filter(descriptor.min_filter),
				 vulkan::MipmapMode(descriptor.mipmap_filter),
				 vulkan::SamplerAddressMode(descriptor.address_mode_u),
				 vulkan::SamplerAddressMode(descriptor.address_mode_v),
				 vulkan::SamplerAddressMode(descriptor.address_mode_w),
				 0.0f,
				 anisotropic ? vk::True : vk::False,
				 max_anisotropy,
				 descriptor.compare_function != CompareFunction::Unknown ? vk::True : vk::False,
				 vulkan::ComparisonOperation(descriptor.compare_function),
				 descriptor.min_lod,
				 descriptor.max_lod,
				 vk::BorderColor::eFloatTransparentBlack,
				 vk::False},
			    nullptr,
			    *logical_device->dispatcher
			);
			vk::SharedSampler shared(
			    raw,
			    logical_device->impl,
			    {nullptr, *logical_device->dispatcher}
			);
			return MakeSampler(vulkan::Sampler{std::move(shared)});
		}
	};

	template <> struct CreateGraphicsPipeline<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		Pipeline operator()(GraphicsPipelineDescriptor const& descriptor) const {
			using EntryPoint = SlangPipelineProgramDescriptor::EntryPoint;
			auto entries = descriptor.program.entry_points;
			bool const mesh = std::ranges::contains(entries, Stage::Mesh, &EntryPoint::stage);
			bool const task = std::ranges::contains(entries, Stage::Task, &EntryPoint::stage);
			if (std::ranges::contains(entries, Stage::Compute, &EntryPoint::stage)) {
				throw std::invalid_argument(
				    "A Vulkan graphics pipeline cannot contain a compute entry point"
				);
			}
			vk::PhysicalDeviceMeshShaderPropertiesEXT mesh_limits;
			if (mesh) {
				if (!std::ranges::contains(
				        logical_device->enabled_features,
				        vk::StructureType::ePhysicalDeviceMeshShaderFeaturesEXT
				    )) {
					throw std::runtime_error("Vulkan mesh shaders are unsupported by this device");
				}
				if (task) {
					vk::PhysicalDeviceMeshShaderFeaturesEXT mesh_features;
					vk::PhysicalDeviceFeatures2 features;
					features.pNext = &mesh_features;
					logical_device->physical_device->getFeatures2(
					    &features,
					    *logical_device->dispatcher
					);
					if (!mesh_features.taskShader) {
						throw std::runtime_error(
						    "Vulkan task shaders are unsupported by this device"
						);
					}
				}
				vk::PhysicalDeviceProperties2 mesh_properties;
				mesh_properties.pNext = &mesh_limits;
				logical_device->physical_device->getProperties2(
				    &mesh_properties,
				    *logical_device->dispatcher
				);
			}
			bool dynamic_rendering_enabled = std::ranges::contains(
			    logical_device->enabled_features,
			    vk::StructureType::ePhysicalDeviceDynamicRenderingFeatures
			);

			auto properties =
			    logical_device->physical_device->getProperties(*logical_device->dispatcher);
			auto spirv_profile = mesh && properties.apiVersion < vk::ApiVersion12 ?
			    std::string_view{"spirv_1_4"} :
			    SPIRVProfile(properties.apiVersion);
			slang::TargetDesc target{.format = SLANG_SPIRV};
			auto cache_tag = std::format(
			    "vulkan-{:04x}-{:04x}-{:08x}-api-{:08x}-{}",
			    properties.vendorID,
			    properties.deviceID,
			    properties.driverVersion,
			    properties.apiVersion,
			    spirv_profile
			);
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    cache_tag,
			    spirv_profile.data()
			);
			auto pipeline = CreatePipelineInterface(logical_device, program);
			if (mesh) {
				auto const& limits =
				    task ? mesh_limits.maxTaskWorkGroupCount : mesh_limits.maxMeshWorkGroupCount;
				std::ranges::copy(limits, pipeline.mesh_limits.group_count.begin());
				pipeline.mesh_limits.total = task ? mesh_limits.maxTaskWorkGroupTotalCount :
				                                    mesh_limits.maxMeshWorkGroupTotalCount;
			}

			std::vector<vk::PipelineShaderStageCreateInfo> stages;
			auto modules = CreateShaderModules(logical_device, program, stages);

			std::vector<vk::VertexInputBindingDescription> vertex_bindings;
			vertex_bindings.reserve(descriptor.vertex.buffers.size());
			std::ranges::transform(
			    descriptor.vertex.buffers,
			    std::back_inserter(vertex_bindings),
			    [](auto const& binding) {
				    auto input_rate = vk::VertexInputRate::eInstance;
				    if (binding.input_rate == VertexInputRate::Vertex) {
					    input_rate = vk::VertexInputRate::eVertex;
				    }
				    return vk::VertexInputBindingDescription(
				        binding.slot,
				        binding.stride,
				        input_rate
				    );
			    }
			);
			std::vector<vk::VertexInputAttributeDescription> vertex_attributes;
			vertex_attributes.reserve(descriptor.vertex.attributes.size());
			std::ranges::transform(
			    descriptor.vertex.attributes,
			    std::back_inserter(vertex_attributes),
			    [](auto const& attribute) {
				    return vk::VertexInputAttributeDescription(
				        attribute.location,
				        attribute.slot,
				        attribute.format == ResourceFlagBits::R32G32B32Float ?
				            vk::Format::eR32G32B32Sfloat :
				            vulkan::ResourceFormat(ResourceFlags{attribute.format}),
				        attribute.offset
				    );
			    }
			);
			vk::PipelineVertexInputStateCreateInfo vertex_input(
			    {},
			    vertex_bindings,
			    vertex_attributes
			);
			vk::PipelineInputAssemblyStateCreateInfo input_assembly(
			    {},
			    NativePrimitiveTopology(descriptor.primitive.topology),
			    static_cast<bool>(descriptor.primitive.strip_index_format)
			);
			vk::PipelineViewportStateCreateInfo viewport({}, 1u, nullptr, 1u, nullptr);
			vk::CullModeFlags cull_mode = vk::CullModeFlagBits::eNone;
			if (descriptor.rasterization.cull_mode == CullMode::Front) {
				cull_mode = vk::CullModeFlagBits::eFront;
			} else if (descriptor.rasterization.cull_mode == CullMode::Back) {
				cull_mode = vk::CullModeFlagBits::eBack;
			}
			auto front_face = vk::FrontFace::eClockwise;
			if (descriptor.rasterization.front_face == FrontFace::CounterClockwise) {
				front_face = vk::FrontFace::eCounterClockwise;
			}
			vk::PipelineRasterizationStateCreateInfo rasterization(
			    {},
			    vk::False,
			    vk::False,
			    vk::PolygonMode::eFill,
			    cull_mode,
			    front_face,
			    descriptor.rasterization.depth_bias.constant != 0 ||
			        descriptor.rasterization.depth_bias.slope_scale != 0.0f,
			    static_cast<float>(descriptor.rasterization.depth_bias.constant),
			    descriptor.rasterization.depth_bias.clamp,
			    descriptor.rasterization.depth_bias.slope_scale,
			    1.0f
			);
			auto sample_count =
			    vulkan::SampleCount(ResourceFlags{descriptor.multisample.sample_count});
			vk::PipelineMultisampleStateCreateInfo multisample(
			    {},
			    sample_count,
			    vk::False,
			    0.0f,
			    &descriptor.multisample.mask,
			    descriptor.multisample.alpha_to_coverage_enabled,
			    vk::False
			);

			vk::PipelineDepthStencilStateCreateInfo depth_stencil;
			vk::Format depth_format = vk::Format::eUndefined;
			if (descriptor.depth_stencil) {
				depth_format =
				    vulkan::ResourceFormat(ResourceFlags{descriptor.depth_stencil->format});
				auto front = StencilFace(descriptor.depth_stencil->stencil_front);
				auto back = StencilFace(descriptor.depth_stencil->stencil_back);
				front.compareMask = descriptor.depth_stencil->stencil_read_mask;
				front.writeMask = descriptor.depth_stencil->stencil_write_mask;
				back.compareMask = descriptor.depth_stencil->stencil_read_mask;
				back.writeMask = descriptor.depth_stencil->stencil_write_mask;
				depth_stencil = vk::PipelineDepthStencilStateCreateInfo(
				    {},
				    descriptor.depth_stencil->depth_test_enabled,
				    descriptor.depth_stencil->depth_write_enabled,
				    NativeCompareOperation(descriptor.depth_stencil->depth_compare),
				    vk::False,
				    descriptor.depth_stencil->stencil_enabled,
				    front,
				    back,
				    0.0f,
				    1.0f
				);
			}

			std::vector<vk::PipelineColorBlendAttachmentState> blend_attachments;
			std::vector<vk::Format> color_formats;
			blend_attachments.reserve(descriptor.color_targets.size());
			color_formats.reserve(descriptor.color_targets.size());
			std::ranges::transform(
			    descriptor.color_targets,
			    std::back_inserter(color_formats),
			    [](auto const& target_state) {
				    return vulkan::ResourceFormat(ResourceFlags{target_state.format});
			    }
			);
			std::ranges::transform(
			    descriptor.color_targets,
			    std::back_inserter(blend_attachments),
			    [](auto const& target_state) {
				    vk::PipelineColorBlendAttachmentState attachment;
				    attachment.colorWriteMask = static_cast<vk::ColorComponentFlags>(
				        static_cast<std::uint8_t>(target_state.write_mask)
				    );
				    if (target_state.blend) {
					    attachment.blendEnable = vk::True;
					    attachment.srcColorBlendFactor =
					        NativeBlendFactor(target_state.blend->color.source_factor);
					    attachment.dstColorBlendFactor =
					        NativeBlendFactor(target_state.blend->color.destination_factor);
					    attachment.colorBlendOp =
					        NativeBlendOperation(target_state.blend->color.operation);
					    attachment.srcAlphaBlendFactor =
					        NativeBlendFactor(target_state.blend->alpha.source_factor);
					    attachment.dstAlphaBlendFactor =
					        NativeBlendFactor(target_state.blend->alpha.destination_factor);
					    attachment.alphaBlendOp =
					        NativeBlendOperation(target_state.blend->alpha.operation);
				    }
				    return attachment;
			    }
			);
			vk::PipelineColorBlendStateCreateInfo
			    color_blend({}, vk::False, vk::LogicOp::eCopy, blend_attachments);
			constexpr std::array dynamic_states{
			    vk::DynamicState::eViewport,
			    vk::DynamicState::eScissor
			};
			vk::PipelineDynamicStateCreateInfo dynamic_state({}, dynamic_states);
			vk::Format stencil_format = vk::Format::eUndefined;
			if (depth_format == vk::Format::eD24UnormS8Uint ||
			    depth_format == vk::Format::eD32SfloatS8Uint) {
				stencil_format = depth_format;
			}
			vk::PipelineRenderingCreateInfo
			    rendering({}, color_formats, depth_format, stencil_format);
			vk::RenderPass compatible_render_pass;
			if (!dynamic_rendering_enabled) {
				std::vector<vk::AttachmentDescription> attachments;
				std::vector<vk::AttachmentReference> color_references;
				attachments.reserve(
				    color_formats.size() + (depth_format == vk::Format::eUndefined ? 0u : 1u)
				);
				color_references.reserve(color_formats.size());
				std::ranges::transform(
				    color_formats,
				    std::back_inserter(attachments),
				    [sample_count](auto format) {
					    return vk::AttachmentDescription(
					        vk::AttachmentDescriptionFlags{},
					        format,
					        sample_count,
					        vk::AttachmentLoadOp::eDontCare,
					        vk::AttachmentStoreOp::eStore,
					        vk::AttachmentLoadOp::eDontCare,
					        vk::AttachmentStoreOp::eDontCare,
					        vk::ImageLayout::eUndefined,
					        vk::ImageLayout::eColorAttachmentOptimal
					    );
				    }
				);
				std::ranges::transform(
				    std::views::iota(std::size_t{0u}, color_formats.size()),
				    std::back_inserter(color_references),
				    [](std::size_t index) {
					    return vk::AttachmentReference(
					        static_cast<std::uint32_t>(index),
					        vk::ImageLayout::eColorAttachmentOptimal
					    );
				    }
				);

				std::optional<vk::AttachmentReference> depth_reference;
				if (depth_format != vk::Format::eUndefined) {
					auto index = static_cast<std::uint32_t>(attachments.size());
					attachments.emplace_back(
					    vk::AttachmentDescriptionFlags{},
					    depth_format,
					    sample_count,
					    vk::AttachmentLoadOp::eDontCare,
					    vk::AttachmentStoreOp::eStore,
					    vk::AttachmentLoadOp::eDontCare,
					    vk::AttachmentStoreOp::eStore,
					    vk::ImageLayout::eUndefined,
					    vk::ImageLayout::eDepthStencilAttachmentOptimal
					);
					depth_reference.emplace(index, vk::ImageLayout::eDepthStencilAttachmentOptimal);
				}

				vk::SubpassDescription subpass;
				subpass.pipelineBindPoint = vk::PipelineBindPoint::eGraphics;
				subpass.colorAttachmentCount = static_cast<std::uint32_t>(color_references.size());
				subpass.pColorAttachments = color_references.data();
				subpass.pDepthStencilAttachment = nullptr;
				if (depth_reference) {
					subpass.pDepthStencilAttachment = &*depth_reference;
				}
				std::array subpasses{subpass};
				compatible_render_pass = logical_device->impl->createRenderPass(
				    vk::RenderPassCreateInfo(vk::RenderPassCreateFlags{}, attachments, subpasses),
				    nullptr,
				    *logical_device->dispatcher
				);
				pipeline.compatible_render_pass = vk::SharedRenderPass(
				    compatible_render_pass,
				    logical_device->impl,
				    {nullptr, *logical_device->dispatcher}
				);
			}
			vk::GraphicsPipelineCreateInfo create_info(
			    {},
			    stages,
			    mesh ? nullptr : &vertex_input,
			    mesh ? nullptr : &input_assembly,
			    nullptr,
			    &viewport,
			    &rasterization,
			    &multisample,
			    descriptor.depth_stencil ? &depth_stencil : nullptr,
			    &color_blend,
			    &dynamic_state,
			    *pipeline.layout,
			    compatible_render_pass
			);
			if (dynamic_rendering_enabled) {
				create_info.pNext = &rendering;
			}

			auto cache_path = logical_device->cache->GetCacheFilePath(
			    std::format(
			        "vulkan-pipeline-{:04x}-{:04x}-{:08x}.bin",
			        properties.vendorID,
			        properties.deviceID,
			        properties.driverVersion
			    ),
			    "vulkan",
			    "device-shared"
			);
			auto cache_data = cache::ReadFile(cache_path);
			auto raw_cache = logical_device->impl->createPipelineCache(
			    vk::PipelineCacheCreateInfo({}, cache_data.size(), cache_data.data()),
			    nullptr,
			    *logical_device->dispatcher
			);
			vk::SharedPipelineCache pipeline_cache(
			    raw_cache,
			    logical_device->impl,
			    {nullptr, *logical_device->dispatcher}
			);
			auto creation = logical_device->impl->createGraphicsPipeline(
			    raw_cache,
			    create_info,
			    nullptr,
			    *logical_device->dispatcher
			);
			pipeline.impl = vk::SharedPipeline(
			    creation.value,
			    logical_device->impl,
			    {nullptr, *logical_device->dispatcher}
			);
			pipeline.bind_point = vk::PipelineBindPoint::eGraphics;
			pipeline.color_formats = color_formats;
			pipeline.depth_stencil_format = depth_format;
			pipeline.samples = sample_count;
			auto updated_cache =
			    logical_device->impl->getPipelineCacheData(raw_cache, *logical_device->dispatcher);
			cache::WriteFileAtomically(
			    cache_path,
			    std::span<std::byte const>(
			        reinterpret_cast<std::byte const*>(updated_cache.data()),
			        updated_cache.size()
			    )
			);
			return MakePipeline(std::move(pipeline));
		}
	};

	template <> struct CreateRayTracingPipeline<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		Pipeline operator()(RayTracingPipelineDescriptor const& descriptor) const {
			auto const& dispatcher = *logical_device->dispatcher;
			auto const& device = *logical_device->impl;
			vk::PhysicalDeviceRayTracingPipelinePropertiesKHR ray_properties{};
			vk::PhysicalDeviceProperties2 properties{};
			properties.pNext = &ray_properties;
			if (!std::ranges::contains(
			        logical_device->enabled_features,
			        vk::StructureType::ePhysicalDeviceRayTracingPipelineFeaturesKHR
			    ) ||
			    !std::ranges::contains(
			        logical_device->enabled_features,
			        vk::StructureType::ePhysicalDeviceBufferDeviceAddressFeatures
			    )) {
				throw std::runtime_error(
				    "Vulkan ray tracing pipelines are unsupported by this device"
				);
			}
			logical_device->physical_device->getProperties2(&properties, dispatcher);
			if (properties.properties.apiVersion < vk::ApiVersion12) {
				throw std::runtime_error("RHI ray tracing pipelines require Vulkan 1.2 or newer");
			}
			if (descriptor.max_recursion_depth == 0u ||
			    descriptor.max_recursion_depth > ray_properties.maxRayRecursionDepth) {
				throw std::out_of_range(
				    "Ray tracing recursion depth exceeds the Vulkan device limits"
				);
			}

			auto const entries = descriptor.program.entry_points;
			constexpr auto unused = ~std::uint32_t{0};
			std::vector<vk::RayTracingShaderGroupCreateInfoKHR> groups;
			std::uint32_t counts[4]{};
			auto AddGeneral = [&](Stage stage, std::uint32_t table) {
				for (std::uint32_t i = 0; i < entries.size(); ++i) {
					if (entries[i].stage == stage) {
						groups.emplace_back(
						    vk::RayTracingShaderGroupTypeKHR::eGeneral,
						    i,
						    unused,
						    unused,
						    unused
						);
						++counts[table];
					}
				}
			};
			AddGeneral(Stage::RayGeneration, 0);
			AddGeneral(Stage::Miss, 1);
			for (auto const& group : descriptor.hit_groups) {
				groups.emplace_back(
				    group.intersection ? vk::RayTracingShaderGroupTypeKHR::eProceduralHitGroup :
				                         vk::RayTracingShaderGroupTypeKHR::eTrianglesHitGroup,
				    unused,
				    group.closest_hit.value_or(unused),
				    group.any_hit.value_or(unused),
				    group.intersection.value_or(unused)
				);
				++counts[2];
			}
			AddGeneral(Stage::Callable, 3);

			auto const profile = SPIRVProfile(properties.properties.apiVersion);
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    slang::TargetDesc{.format = SLANG_SPIRV},
			    descriptor.program,
			    "vulkan-ray-tracing",
			    profile.data()
			);
			auto pipeline = CreatePipelineInterface(logical_device, program);
			std::vector<vk::PipelineShaderStageCreateInfo> stages;
			auto modules = CreateShaderModules(logical_device, program, stages);
			vk::RayTracingPipelineCreateInfoKHR create_info{};
			create_info.setStages(stages).setGroups(groups);
			create_info.maxPipelineRayRecursionDepth = descriptor.max_recursion_depth;
			create_info.layout = *pipeline.layout;
			auto creation =
			    device.createRayTracingPipelineKHR({}, {}, create_info, nullptr, dispatcher);
			pipeline.impl =
			    vk::SharedPipeline(creation.value, logical_device->impl, {nullptr, dispatcher});
			pipeline.bind_point = vk::PipelineBindPoint::eRayTracingKHR;

			auto Align = [](vk::DeviceSize size, vk::DeviceSize alignment) {
				return (size + alignment - 1u) & ~(alignment - 1u);
			};
			auto const handle_size = ray_properties.shaderGroupHandleSize;
			auto const base_alignment = ray_properties.shaderGroupBaseAlignment;
			auto const stride = Align(handle_size, ray_properties.shaderGroupHandleAlignment);
			if (stride > ray_properties.maxShaderGroupStride) {
				throw std::runtime_error(
				    "Vulkan shader group handles exceed the supported shader table stride"
				);
			}
			vk::DeviceSize table_size = 0u;
			for (auto count : counts) {
				table_size += Align(stride * count, base_alignment);
			}
			auto& ray_tracing = pipeline.ray_tracing.emplace(vulkan::Pipeline::RayTracingState{});
			ray_tracing.shader_table.emplace(logical_device->memory_allocator.AllocateBuffer(
			    vk::BufferCreateInfo(
			        {},
			        table_size + base_alignment - 1u,
			        vk::BufferUsageFlagBits::eShaderBindingTableKHR |
			            vk::BufferUsageFlagBits::eShaderDeviceAddress
			    ),
			    ResourceFlags{ResourceFlagBits::HostVisible}
			));
			auto const address = device.getBufferAddress(
			    vk::BufferDeviceAddressInfo{ray_tracing.shader_table->GetBuffer()},
			    dispatcher
			);
			if (address == 0u) {
				throw std::runtime_error("Vulkan did not provide a shader binding table address");
			}
			auto const aligned_address = Align(address, base_alignment);
			auto handles = device.getRayTracingShaderGroupHandlesKHR<std::byte>(
			    *pipeline.impl,
			    0u,
			    static_cast<std::uint32_t>(groups.size()),
			    groups.size() * handle_size,
			    dispatcher
			);
			std::vector<std::byte> table(static_cast<std::size_t>(table_size));
			vk::StridedDeviceAddressRegionKHR* regions[]{
			    &ray_tracing.raygen_table,
			    &ray_tracing.miss_table,
			    &ray_tracing.hit_table,
			    &ray_tracing.callable_table
			};
			vk::DeviceSize offset = 0u;
			std::size_t handle_offset = 0u;
			for (std::size_t i = 0; i < std::size(regions); ++i) {
				auto const count = counts[i];
				if (count == 0u) {
					continue;
				}
				auto const size = stride * count;
				*regions[i] =
				    vk::StridedDeviceAddressRegionKHR{aligned_address + offset, stride, size};
				for (std::uint32_t record = 0; record < count; ++record) {
					std::ranges::copy_n(
					    handles.data() + handle_offset,
					    handle_size,
					    table.data() + offset + stride * record
					);
					handle_offset += handle_size;
				}
				offset += Align(size, base_alignment);
			}
			ray_tracing.shader_table->Write(
			    static_cast<std::size_t>(aligned_address - address),
			    table
			);
			ray_tracing.max_dispatch_invocations = ray_properties.maxRayDispatchInvocationCount;
			auto const& limits = properties.properties.limits;
			for (unsigned axis = 0; axis < 3; ++axis) {
				ray_tracing.max_dispatch_size[axis] =
				    std::uint64_t{limits.maxComputeWorkGroupCount[axis]} *
				    limits.maxComputeWorkGroupSize[axis];
			}
			return MakePipeline(std::move(pipeline));
		}
	};

	template <> struct CreateComputePipeline<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		Pipeline operator()(ComputePipelineDescriptor const& descriptor) const {
			auto properties =
			    logical_device->physical_device->getProperties(*logical_device->dispatcher);
			auto spirv_profile = SPIRVProfile(properties.apiVersion);
			slang::TargetDesc target{.format = SLANG_SPIRV};
			auto cache_tag = std::format(
			    "vulkan-compute-{:04x}-{:04x}-{:08x}-api-{:08x}-{}",
			    properties.vendorID,
			    properties.deviceID,
			    properties.driverVersion,
			    properties.apiVersion,
			    spirv_profile
			);
			shader::SlangProgram program(
			    *logical_device->cache,
			    logical_device->log,
			    target,
			    descriptor.program,
			    cache_tag,
			    spirv_profile.data()
			);
			if (program.GetEntryPoints().size() != 1u ||
			    program.GetEntryPoints().front().stage != Stage::Compute) {
				throw std::invalid_argument(
				    "A Vulkan compute pipeline requires exactly one compute entry point"
				);
			}

			auto pipeline = CreatePipelineInterface(logical_device, program);
			std::vector<vk::PipelineShaderStageCreateInfo> stages;
			auto modules = CreateShaderModules(logical_device, program, stages);
			vk::ComputePipelineCreateInfo create_info({}, stages.front(), *pipeline.layout);

			auto cache_path = logical_device->cache->GetCacheFilePath(
			    std::format(
			        "vulkan-pipeline-{:04x}-{:04x}-{:08x}.bin",
			        properties.vendorID,
			        properties.deviceID,
			        properties.driverVersion
			    ),
			    "vulkan",
			    "device-shared"
			);
			auto cache_data = cache::ReadFile(cache_path);
			auto raw_cache = logical_device->impl->createPipelineCache(
			    vk::PipelineCacheCreateInfo({}, cache_data.size(), cache_data.data()),
			    nullptr,
			    *logical_device->dispatcher
			);
			vk::SharedPipelineCache pipeline_cache(
			    raw_cache,
			    logical_device->impl,
			    {nullptr, *logical_device->dispatcher}
			);
			auto creation = logical_device->impl->createComputePipeline(
			    raw_cache,
			    create_info,
			    nullptr,
			    *logical_device->dispatcher
			);
			pipeline.impl = vk::SharedPipeline(
			    creation.value,
			    logical_device->impl,
			    {nullptr, *logical_device->dispatcher}
			);
			pipeline.bind_point = vk::PipelineBindPoint::eCompute;
			auto updated_cache =
			    logical_device->impl->getPipelineCacheData(raw_cache, *logical_device->dispatcher);
			cache::WriteFileAtomically(
			    cache_path,
			    std::span<std::byte const>(
			        reinterpret_cast<std::byte const*>(updated_cache.data()),
			        updated_cache.size()
			    )
			);
			return MakePipeline(std::move(pipeline));
		}
	};

	template <> struct CreateScheduler<vulkan::LogicalDevice> {
		vulkan::LogicalDevice* logical_device;

		execution::CommandScheduler operator()() const {
			/// @brief Construct the nonmovable aggregate in its final shared storage.
			auto owner = std::make_shared<execution::CommandSchedulerContext>();
			auto& context = owner->native.emplace<vulkan::CommandSchedulerContext>(
			    logical_device->physical_device,
			    logical_device->impl,
			    logical_device->dispatcher,
			    logical_device->queue_alloc
			);
			context.timeline_semaphore_supported = std::ranges::contains(
			    logical_device->enabled_features,
			    vk::StructureType::ePhysicalDeviceTimelineSemaphoreFeatures
			);
			context.synchronization2_supported = std::ranges::contains(
			    logical_device->enabled_features,
			    vk::StructureType::ePhysicalDeviceSynchronization2Features
			);
			context.dynamic_rendering_supported = std::ranges::contains(
			    logical_device->enabled_features,
			    vk::StructureType::ePhysicalDeviceDynamicRenderingFeatures
			);
			context.swapchain_maintenance1_enabled = std::ranges::contains(
			    logical_device->enabled_features,
			    vk::StructureType::ePhysicalDeviceSwapchainMaintenance1FeaturesKHR
			);
			if (context.timeline_semaphore_supported) {
				context.completion_points.emplace<vulkan::CommandSchedulerContext::TimelineMap>();
			} else {
				auto allocator = std::make_shared<vulkan::BinaryCompletionPointAllocator>();
				allocator->m_device = logical_device->impl;
				allocator->m_dispatcher = logical_device->dispatcher;
				context.completion_points = std::move(allocator);
			}
			return execution::CommandScheduler(owner);
		}
	};

} // namespace fyuu_rhi
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
