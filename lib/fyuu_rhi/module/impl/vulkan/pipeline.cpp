module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>
#include <string>

#include <cstdint>
#include <type_traits>

#include <array>

#include <variant>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <ranges>
#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <slang.h>
#include <slang-com-ptr.h>
#include <boost/hash2/xxhash.hpp>
#include <boost/scope/scope_fail.hpp>
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vma/vk_mem_alloc.h>
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :pipeline;
import :resource;
import :vulkan_resource;
import :vulkan_logical_device;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :core;
import :logical_device_dispatching;
import :cache_disk;
import :pipeline_dispatching;
import :pipeline_validation;
import :slang_compiler;
import :instance_dispatching;
import :vulkan_instance;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
import :vulkan_pipeline;
import :vulkan_utility;

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi::vulkan {
	void PipelineHeader::internalDestroy(
	    PipelineHeader const& header,
	    vk::Pipeline pipeline
	) noexcept {
		auto const& device = header.layout.GetDevice();
		device->destroyPipeline(pipeline, nullptr, device.GetDispatcher());
	}

	vk::PipelineBindPoint Pipeline::GetBindPoint() const noexcept {
		return std::visit(
		    []<class State>(State const&) {
			    if constexpr (std::is_same_v<State, PipelineHeader::GraphicsState>) {
				    return vk::PipelineBindPoint::eGraphics;
			    } else if constexpr (std::is_same_v<State, PipelineHeader::RayTracingState>) {
				    return vk::PipelineBindPoint::eRayTracingKHR;
			    } else {
				    return vk::PipelineBindPoint::eCompute;
			    }
		    },
		    getHeader().state
		);
	}

	std::array<vk::StridedDeviceAddressRegionKHR, 4> Pipeline::GetRayTracingRegions() const {
		if (!*this || GetBindPoint() != vk::PipelineBindPoint::eRayTracingKHR) {
			throw std::invalid_argument("TraceRays requires a Vulkan ray tracing pipeline");
		}
		return std::get<PipelineHeader::RayTracingState>(getHeader().state).regions;
	}

	Pipeline::PushConstantRange Pipeline::GetPushConstantRange(std::uint32_t slot) const {
		auto const& header = getHeader();
		return header.modules.WithLayouts(
		    SLANG_SPIRV,
		    [&](auto* layout, auto*) -> PushConstantRange {
			    using Category = slang::ParameterCategory;
			    std::uint32_t index = 0;
			    for (unsigned i = 0; i < layout->getParameterCount(); ++i) {
				    auto* variable = layout->getParameterByIndex(i);
				    if (!shader::HasCategory(variable, Category::PushConstantBuffer)) {
					    continue;
				    }
				    if (index++ == slot) {
					    auto* type = variable->getTypeLayout();
					    auto* block = type->getElementTypeLayout();
					    auto const offset = shader::CheckedUint32(
					        variable->getOffset(Category::PushConstantBuffer),
					        "push constant offset"
					    );
					    auto const size = shader::CheckedUint32(
					        (block ? block : type)->getSize(Category::Uniform),
					        "push constant size"
					    );
					    return {header.layout, {header.stages, offset, size}};
				    }
			    }
			    throw std::out_of_range("Invalid Vulkan push constant slot");
		    }
		);
	}

	Device Pipeline::GetDevice() const noexcept {
		return getHeader().layout.GetDevice();
	}

	std::vector<pipeline::GlobalVariableMetadata> Pipeline::GetGlobalVariables() const {
		return getHeader().modules.ReflectGlobalVariables(SLANG_SPIRV);
	}
} // namespace fyuu_rhi::vulkan

namespace {
	using fyuu_rhi::ResourceFlagBits;
	using fyuu_rhi::ResourceFlags;
	using fyuu_rhi::log::Level;
	using fyuu_rhi::pipeline::BlendFactor;
	using fyuu_rhi::pipeline::PrimitiveTopology;
	using fyuu_rhi::pipeline::Stage;
	using fyuu_rhi::pipeline::StencilFaceState;
	using fyuu_rhi::pipeline::StencilOperation;
	using fyuu_rhi::shader::CheckedUint32;
	using fyuu_rhi::vulkan::Device;
	using fyuu_rhi::vulkan::DeviceObject;
	using fyuu_rhi::vulkan::PipelineHeader;
	using fyuu_rhi::vulkan::ResourceGroupBuilder;
	using fyuu_rhi::vulkan::ShareDeviceObject;

	[[nodiscard]] vk::Format StencilFormat(vk::Format depth_stencil_format) noexcept {
		switch (depth_stencil_format) {
			case vk::Format::eD24UnormS8Uint:
			case vk::Format::eD32SfloatS8Uint:
				return depth_stencil_format;
			default:
				return vk::Format::eUndefined;
		}
	}

	template <class Exception = std::invalid_argument> struct RejectPipeline {
		Device const& device;

		[[noreturn]] void operator()(
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const {
			device.WriteLog(Level::Error, location, "{}", message);
			throw Exception(std::string(message));
		}
	};

	/** @brief A successful build consumes the builder's pipeline. */
	void ValidateBuilder(ResourceGroupBuilder const& builder) {
		if (!builder.pipeline) {
			throw std::logic_error("Cannot use an empty Vulkan resource group builder");
		}
	}

	/** @brief Rebinding replaces only the specified element and leaves the other entries intact. */
	void SetBinding(
	    ResourceGroupBuilder& builder,
	    std::string_view path,
	    std::uint32_t array_element,
	    ResourceGroupBuilder::Value&& value
	) {
		if (path.empty() || path.front() == '.' || path.back() == '.' || path.contains("..") ||
		    path.contains('\0')) {
			RejectPipeline{builder.pipeline.GetDevice()}("Invalid Vulkan resource binding path");
		}
		for (auto& binding : builder.bindings) {
			if (binding.array_element == array_element && binding.path == path) {
				binding.value = std::move(value);
				return;
			}
		}
		builder.bindings.push_back({std::string(path), std::move(value), array_element});
	}

	/** @brief Combined bindings require a sampled image. Independent views can also be texel buffers. */
	void ValidateBindingView(
	    Device const& device,
	    fyuu_rhi::vulkan::View const& view,
	    bool combined
	) {
		using Image = vk::ImageUsageFlagBits;
		using Buffer = vk::BufferUsageFlagBits;
		RejectPipeline const Reject{device};
		auto const resource = std::visit(
		    [&](auto const& native) {
			    if (!native) {
				    Reject("Cannot bind an empty Vulkan view");
			    }
			    return native.GetResource();
		    },
		    view
		);
		if (resource.GetLogicalDevice().GetDevice().get() != device.get()) {
			Reject("The Vulkan view must belong to the resource group's device");
		}
		if (combined) {
			if (!std::holds_alternative<vk::Image>(resource.get()) ||
			    !(resource.GetImageUsage() & Image::eSampled)) {
				Reject("A combined Vulkan binding requires a sampled image");
			}
		} else if (std::holds_alternative<vk::Buffer>(resource.get())) {
			if (!(resource.GetBufferInfo().usage &
			      (Buffer::eUniformTexelBuffer | Buffer::eStorageTexelBuffer))) {
				Reject("A Vulkan buffer view binding requires texel buffer usage");
			}
		} else if (!(resource.GetImageUsage() &
		             (Image::eSampled | Image::eStorage | Image::eInputAttachment))) {
			Reject("The Vulkan image view cannot be bound to a shader");
		}
	}

	void ValidateBindingSampler(Device const& device, fyuu_rhi::vulkan::Sampler const& sampler) {
		if (!sampler || sampler.GetDevice().get() != device.get()) {
			RejectPipeline{device}("The Vulkan sampler must belong to the resource group's device");
		}
	}

	/** @brief Use the same native descriptor type for layout creation and descriptor writes. */
	vk::DescriptorType DescriptorType(
	    ResourceFlags const& flags,
	    fyuu_rhi::shader::BindingLocation const& location
	) {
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
		auto* type = location.variable->getTypeLayout()->unwrapArray();
		auto const shape = type->getResourceShape() & SLANG_RESOURCE_BASE_SHAPE_MASK;
		if (shape == SLANG_TEXTURE_BUFFER) {
			return flags.Contains(Bits::StorageBinding) ? vk::DescriptorType::eStorageTexelBuffer :
			                                              vk::DescriptorType::eUniformTexelBuffer;
		}
		if (shape == SLANG_TEXTURE_SUBPASS) {
			return vk::DescriptorType::eInputAttachment;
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

	/** @brief Keeps each descriptor's payload alive through the synchronous Vulkan update. */
	struct WriteDescriptor {
		RejectPipeline<> Reject;
		vk::PhysicalDeviceLimits const& limits;
		std::string_view path;
		vk::WriteDescriptorSet write;
		vk::DescriptorBufferInfo buffer;
		vk::DescriptorImageInfo image;
		vk::BufferView texel;
		vk::AccelerationStructureKHR structure;
		vk::WriteDescriptorSetAccelerationStructureKHR acceleration;

		[[noreturn]] void Mismatch() const {
			Reject(std::format("Resource does not match Vulkan shader variable '{}'", path));
		}

		void operator()(ResourceGroupBuilder::Buffer const& value) {
			using Usage = vk::BufferUsageFlagBits;
			auto const uniform = write.descriptorType == vk::DescriptorType::eUniformBufferDynamic;
			auto const usage = uniform ? Usage::eUniformBuffer : Usage::eStorageBuffer;
			if ((!uniform && write.descriptorType != vk::DescriptorType::eStorageBufferDynamic) ||
			    !(value.resource.GetBufferInfo().usage & usage)) {
				Mismatch();
			}
			auto const alignment = uniform ? limits.minUniformBufferOffsetAlignment :
			                                 limits.minStorageBufferOffsetAlignment;
			auto const maximum =
			    uniform ? limits.maxUniformBufferRange : limits.maxStorageBufferRange;
			if (value.range.offset % alignment || value.range.size > maximum) {
				Reject(std::format("Invalid Vulkan buffer offset or range for '{}'", path));
			}
			buffer = vk::DescriptorBufferInfo{
			    std::get<vk::Buffer>(value.resource.get()),
			    value.range.offset,
			    value.range.size
			};
			write.pBufferInfo = &buffer;
		}

		void Image(fyuu_rhi::vulkan::View const& view, vk::ImageUsageFlagBits usage) {
			using ImageView = fyuu_rhi::vulkan::ViewHandle<vk::ImageView>;
			if (!std::holds_alternative<ImageView>(view)) {
				Mismatch();
			}
			auto const& native = std::get<ImageView>(view);
			if (!(native.GetResource().GetImageUsage() & usage)) {
				Mismatch();
			}
			image.imageView = *native;
			image.imageLayout = usage == vk::ImageUsageFlagBits::eStorage ?
			    vk::ImageLayout::eGeneral :
			    vk::ImageLayout::eShaderReadOnlyOptimal;
			write.pImageInfo = &image;
		}

		void operator()(fyuu_rhi::vulkan::View const& view) {
			using Type = vk::DescriptorType;
			using Usage = vk::BufferUsageFlagBits;
			using BufferView = fyuu_rhi::vulkan::ViewHandle<vk::BufferView>;
			switch (write.descriptorType) {
				case Type::eSampledImage:
					return Image(view, vk::ImageUsageFlagBits::eSampled);
				case Type::eStorageImage:
					return Image(view, vk::ImageUsageFlagBits::eStorage);
				case Type::eInputAttachment:
					return Image(view, vk::ImageUsageFlagBits::eInputAttachment);
				case Type::eUniformTexelBuffer:
				case Type::eStorageTexelBuffer: {
					if (!std::holds_alternative<BufferView>(view)) {
						Mismatch();
					}
					auto const& native = std::get<BufferView>(view);
					auto const usage = write.descriptorType == Type::eUniformTexelBuffer ?
					    Usage::eUniformTexelBuffer :
					    Usage::eStorageTexelBuffer;
					if (!(native.GetResource().GetBufferInfo().usage & usage)) {
						Mismatch();
					}
					texel = *native;
					write.pTexelBufferView = &texel;
					return;
				}
				default:
					Mismatch();
			}
		}

		void operator()(fyuu_rhi::vulkan::Sampler const& sampler) {
			if (write.descriptorType != vk::DescriptorType::eSampler) {
				Mismatch();
			}
			image.sampler = *sampler;
			write.pImageInfo = &image;
		}

		void operator()(ResourceGroupBuilder::Combined const& pair) {
			if (write.descriptorType != vk::DescriptorType::eCombinedImageSampler) {
				Mismatch();
			}
			image.sampler = *pair.sampler;
			Image(pair.view, vk::ImageUsageFlagBits::eSampled);
		}

		void operator()(fyuu_rhi::vulkan::Resource const& tlas) {
			if (write.descriptorType != vk::DescriptorType::eAccelerationStructureKHR) {
				Mismatch();
			}
			structure = std::get<vk::AccelerationStructureKHR>(tlas.get());
			acceleration.accelerationStructureCount = 1;
			acceleration.pAccelerationStructures = &structure;
			write.pNext = &acceleration;
		}
	};

	char const* SPIRVProfile(
	    std::uint32_t version,
	    fyuu_rhi::shader::Program const& program
	) noexcept {
		if (version >= vk::ApiVersion13) {
			return "spirv_1_6";
		}
		if (version >= vk::ApiVersion12) {
			return "spirv_1_5";
		}
		if (version >= vk::ApiVersion11) {
			auto const needs_spirv14 =
			    std::ranges::any_of(program.entry_points, [](auto const& entry) {
				    return entry.stage >= Stage::Task;
			    });
			return needs_spirv14 ? "spirv_1_4" : "spirv_1_3";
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

	/** @brief Uses the input patch length, which may differ from the hull shader output count. */
	[[nodiscard]] std::uint32_t PatchSize(
	    slang::EntryPointReflection* entry,
	    vk::PhysicalDeviceLimits const& limits,
	    RejectPipeline<> const& Reject
	) {
		for (unsigned i = 0; i < entry->getParameterCount(); ++i) {
			auto* parameter = entry->getParameterByIndex(i);
			auto* type = parameter->getType();
			auto const* name = type ? type->getName() : nullptr;
			if (!name || std::string_view{name} != "InputPatch") {
				continue;
			}
			auto* patch = type->getGenericContainer();
			if (!patch || patch->getValueParameterCount() != 1) {
				break;
			}
			auto const count = patch->getConcreteIntVal(patch->getValueParameter(0));
			if (count > 0 && count <= limits.maxTessellationPatchSize) {
				return static_cast<std::uint32_t>(count);
			}
		}
		Reject("Vulkan requires a supported hull shader input patch size");
	}

	[[nodiscard]] std::uint32_t PushConstantEnd(
	    slang::VariableLayoutReflection* variable,
	    slang::TypeLayoutReflection* type,
	    std::uint32_t limit,
	    RejectPipeline<> const& Reject
	) {
		using Category = slang::ParameterCategory;
		auto* block = type->getElementTypeLayout();
		auto const size =
		    CheckedUint32((block ? block : type)->getSize(Category::Uniform), "push constant size");
		auto const offset = CheckedUint32(
		    variable->getOffset(Category::PushConstantBuffer),
		    "push constant offset"
		);
		if (!size || size % 4 || offset % 4 || offset > limit || size > limit - offset) {
			Reject(
			    "Vulkan push constants require a nonempty aligned range within the device "
			    "limit"
			);
		}
		return offset + size;
	}

	/** @brief Preserves Slang binding numbers, including gaps between descriptor sets. */
	[[nodiscard]] PipelineHeader ReflectLayout(
	    Device const& device,
	    vk::PhysicalDeviceLimits const& limits,
	    slang::ProgramLayout* layout,
	    vk::ShaderStageFlags stages,
	    boost::hash2::xxhash_64& hash
	) {
		RejectPipeline const Reject{device};
		auto const& dispatcher = device.GetDispatcher();
		PipelineHeader result{.stages = stages};
		std::vector<std::vector<vk::DescriptorSetLayoutBinding>> sets;
		std::uint32_t constant_size = 0;
		fyuu_rhi::shader::VisitBindings(
		    layout,
		    layout,
		    [&](auto const& binding, auto const& location) {
			    if (binding.space >= limits.maxBoundDescriptorSets || binding.slot == ~0u ||
				    !binding.count) {
				    Reject("Vulkan requires a valid descriptor set, binding and array length");
			    }
			    if (sets.size() <= binding.space) {
				    sets.resize(binding.space + 1);
			    }
			    auto& bindings = sets[binding.space];
			    if (std::ranges::contains(
			            bindings,
			            binding.slot,
			            &vk::DescriptorSetLayoutBinding::binding
			        )) {
				    Reject("Duplicate Vulkan descriptor binding in the same set");
			    }
			    bindings.emplace_back(
			        binding.slot,
			        DescriptorType(binding.flags, location),
			        binding.count,
			        stages
			    );
		    },
		    [&](auto* variable, auto*) {
			    auto* type = variable->getTypeLayout();
			    /// @brief Each stage can occur in only one native push constant range.
			    auto const end =
			        PushConstantEnd(variable, type, limits.maxPushConstantsSize, Reject);
			    constant_size = std::max(constant_size, end);
		    }
		);
		/// @brief Hash the native layout while its descriptor descriptions are still in scope.
		auto Fields = [&hash](auto const&... values) {
			(hash.update(&values, sizeof(values)), ...);
		};
		Fields(constant_size, sets.size());
		std::vector<vk::DescriptorSetLayout> layouts;
		layouts.reserve(sets.size());
		result.descriptor_set_layouts.reserve(sets.size());
		for (auto const& bindings : sets) {
			Fields(bindings.size());
			for (auto const& binding : bindings) {
				Fields(binding.binding, binding.descriptorCount, binding.descriptorType);
			}
			auto set = ShareDeviceObject(
			    device,
			    device->createDescriptorSetLayout(
			        vk::DescriptorSetLayoutCreateInfo({}, bindings),
			        nullptr,
			        dispatcher
			    )
			);
			layouts.push_back(*set);
			result.descriptor_set_layouts.push_back(std::move(set));
		}
		vk::PushConstantRange const constants{stages, 0u, constant_size};
		vk::PipelineLayoutCreateInfo const info({}, layouts, {constant_size ? 1u : 0u, &constants});
		result.layout =
		    ShareDeviceObject(device, device->createPipelineLayout(info, nullptr, dispatcher));
		return result;
	}

	/** @brief Borrows the code directly from the disk cache or the Slang blob. */
	[[nodiscard]] std::span<std::byte const> SPIRVBytes(
	    fyuu_rhi::shader::ShaderCode const& code,
	    RejectPipeline<> const& Reject
	) {
		auto const bytes = std::visit(
		    [](auto const& storage) -> std::span<std::byte const> {
			    if constexpr (requires { storage->getBufferPointer(); }) {
				    return {
				        static_cast<std::byte const*>(storage->getBufferPointer()),
				        storage->getBufferSize()
				    };
			    } else {
				    return storage;
			    }
		    },
		    code
		);
		if (bytes.size() % sizeof(std::uint32_t) ||
		    reinterpret_cast<std::uintptr_t>(bytes.data()) % alignof(std::uint32_t)) {
			Reject("Vulkan shader code requires aligned SPIR-V words");
		}
		return bytes;
	}

	/** @brief Owns the modules borrowed by the stage descriptions until pipeline creation. */
	struct CompiledProgram {
		PipelineHeader pipeline;
		std::vector<DeviceObject<vk::ShaderModule>> modules;
		std::vector<vk::PipelineShaderStageCreateInfo> stages;
		std::uint64_t code_hash{};
		std::uint32_t patch_control_points{};
	};

	/** @brief Links and reflects once, then compiles missing entry points in parallel. */
	[[nodiscard]] CompiledProgram CompileSPIRV(
	    Device const& device,
	    vk::PhysicalDeviceProperties const& properties,
	    fyuu_rhi::shader::Program const& program
	) {
		RejectPipeline const Reject{device};
		fyuu_rhi::shader::Compiler compiler{
		    program,
		    [&](Level level, std::string_view message) {
			    device.WriteLog(level, std::source_location::current(), "{}", message);
		    }
		};
		slang::TargetDesc targets[1]{};
		targets[0].format = SLANG_SPIRV;
		targets[0].profile = compiler.global->findProfile(
		    SPIRVProfile(device.GetPhysicalDevice().EffectiveApiVersion(properties), program)
		);
		auto session = compiler.CreateSession(targets);
		auto linked = compiler.LinkProgram(session.get());
		auto* layout = compiler.Layout(linked.get(), 0);

		auto const entries = program.entry_points;
		CompiledProgram result{};
		vk::ShaderStageFlags stages{};
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto* entry = layout->getEntryPointByIndex(static_cast<SlangUInt>(i));
			if (!entry || entry->getStage() != fyuu_rhi::shader::ShaderStage(entries[i].stage)) {
				Reject("Slang stage mismatch: " + entries[i].name);
			}
			if (entries[i].stage == Stage::Hull) {
				result.patch_control_points = PatchSize(entry, properties.limits, Reject);
			}
			stages |= ShaderStage(entries[i].stage);
		}
		boost::hash2::xxhash_64 hash;
		result.pipeline = ReflectLayout(device, properties.limits, layout, stages, hash);
		result.pipeline.modules =
		    fyuu_rhi::shader::CompiledModules::Capture(session.get(), program, targets[0].profile);

		auto const code =
		    compiler.CompileEntryPoints(device.GetDiskCache(), linked.get(), SLANG_SPIRV);
		result.modules.reserve(entries.size());
		result.stages.reserve(entries.size());
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto const bytes = SPIRVBytes(code[i], Reject);
			auto const size = bytes.size();
			hash.update(&entries[i].stage, sizeof(entries[i].stage));
			hash.update(&size, sizeof(size));
			hash.update(bytes.data(), size);
			vk::ShaderModuleCreateInfo const info(
			    {},
			    size,
			    reinterpret_cast<std::uint32_t const*>(bytes.data())
			);
			result.modules.push_back(ShareDeviceObject(
			    device,
			    device->createShaderModule(info, nullptr, device.GetDispatcher())
			));
			result.stages.emplace_back(
			    vk::PipelineShaderStageCreateFlags{},
			    ShaderStage(entries[i].stage),
			    *result.modules.back(),
			    "main"
			);
		}
		result.code_hash = hash.result();
		return result;
	}

	/** @brief Only file I/O runs inside the disk cache transaction. */
	struct PipelineCache {
		std::string_view kind;
		std::string_view name;
		std::string key;
		std::vector<std::byte> initial;
		DeviceObject<vk::PipelineCache> native;

		void Access(Device const& device, auto const& Operation) const {
			try {
				device.GetDiskCache().WithPipelineFile(key, "vulkan", kind, name, Operation);
			} catch (std::filesystem::filesystem_error const& error) {
				device.WriteLog(
				    Level::Warning,
				    std::source_location::current(),
				    "{}",
				    error.what()
				);
			}
		}

		[[nodiscard]] std::vector<std::byte> Read(
		    Device const& device,
		    vk::PhysicalDeviceProperties const& properties
		) const {
			std::vector<std::byte> bytes;
			Access(device, [&](auto const& path) {
				bytes = fyuu_rhi::cache::ReadBytes(path);
			});
			vk::PipelineCacheHeaderVersionOne header{};
			if (bytes.size() < sizeof(header)) {
				return {};
			}
			std::memcpy(&header, bytes.data(), sizeof(header));
			if (header.headerSize != sizeof(header) ||
			    header.headerVersion != vk::PipelineCacheHeaderVersion::eOne ||
			    header.vendorID != properties.vendorID || header.deviceID != properties.deviceID ||
			    header.pipelineCacheUUID != properties.pipelineCacheUUID) {
				return {};
			}
			return bytes;
		}

		void Save() const {
			auto const& device = native.GetDevice();
			try {
				auto const data = device->getPipelineCacheData(*native, device.GetDispatcher());
				auto const bytes = std::as_bytes(std::span{data});
				if (std::ranges::equal(bytes, initial)) {
					return;
				}
				bool failed = false;
				Access(device, [&](auto const& path) {
					failed = !fyuu_rhi::cache::WriteFileAtomically(path, bytes);
				});
				if (failed) {
					device.WriteLog(
					    Level::Warning,
					    std::source_location::current(),
					    "Failed to write Vulkan pipeline cache"
					);
				}
			} catch (vk::SystemError const& error) {
				device.WriteLog(
				    Level::Warning,
				    std::source_location::current(),
				    "{}",
				    error.what()
				);
			}
		}
	};

	/** @brief Hashes the fixed-function values without object padding or borrowed addresses. */
	void HashGraphicsState(
	    auto const& Fields,
	    fyuu_rhi::pipeline::GraphicsPipelineDescriptor const& descriptor
	) {
		auto const& vertex = descriptor.vertex;
		Fields(vertex.buffers.size(), vertex.attributes.size());
		for (auto const& buffer : vertex.buffers) {
			Fields(buffer.slot, buffer.stride, buffer.input_rate);
		}
		for (auto const& attribute : vertex.attributes) {
			Fields(attribute.location, attribute.slot, attribute.offset, attribute.format);
		}
		auto const& primitive = descriptor.primitive;
		auto const& raster = descriptor.rasterization;
		auto const& bias = raster.depth_bias;
		auto const& ms = descriptor.multisample;
		Fields(primitive.topology, primitive.strip_index_format.has_value());
		Fields(raster.front_face, raster.cull_mode, bias.constant, bias.slope_scale, bias.clamp);
		Fields(ms.sample_count, ms.mask, ms.alpha_to_coverage_enabled);
		Fields(descriptor.depth_stencil.has_value());
		if (descriptor.depth_stencil) {
			auto const& ds = *descriptor.depth_stencil;
			Fields(ds.format, ds.depth_test_enabled, ds.depth_write_enabled, ds.depth_compare);
			Fields(ds.stencil_enabled, ds.stencil_read_mask, ds.stencil_write_mask);
			for (auto const* face : {&ds.stencil_front, &ds.stencil_back}) {
				Fields(
				    face->compare,
				    face->fail_operation,
				    face->depth_fail_operation,
				    face->pass_operation
				);
			}
		}
		Fields(descriptor.color_targets.size());
		for (auto const& target : descriptor.color_targets) {
			Fields(target.format, target.write_mask, target.blend.has_value());
			if (target.blend) {
				for (auto const* blend : {&target.blend->color, &target.blend->alpha}) {
					Fields(blend->source_factor, blend->destination_factor, blend->operation);
				}
			}
		}
	}

	/** @brief Each pipeline variant has its own file, so concurrent builds never need a merge. */
	template <class Descriptor>
	[[nodiscard]] PipelineCache OpenPipelineCache(
	    vk::PhysicalDeviceProperties const& properties,
	    CompiledProgram const& program,
	    Descriptor const& descriptor
	) {
		boost::hash2::xxhash_64 hash;
		auto Fields = [&hash](auto const&... values) {
			(hash.update(&values, sizeof(values)), ...);
		};
		Fields(properties.vendorID, properties.deviceID, properties.driverVersion);
		hash.update(properties.pipelineCacheUUID.data(), properties.pipelineCacheUUID.size());
		Fields(program.code_hash, program.patch_control_points);

		std::string_view kind = "compute";
		if constexpr (std::is_same_v<Descriptor, fyuu_rhi::pipeline::GraphicsPipelineDescriptor>) {
			kind = "graphics";
			HashGraphicsState(Fields, descriptor);
		} else if constexpr (
		    std::is_same_v<Descriptor, fyuu_rhi::pipeline::RayTracingPipelineDescriptor>
		) {
			kind = "ray-tracing";
			Fields(descriptor.max_recursion_depth, descriptor.hit_groups.size());
			constexpr auto unused = ~std::uint32_t{0};
			for (auto const& group : descriptor.hit_groups) {
				Fields(
				    group.closest_hit.value_or(unused),
				    group.any_hit.value_or(unused),
				    group.intersection.value_or(unused)
				);
			}
		}
		auto const& device = program.pipeline.layout.GetDevice();
		PipelineCache cache{
		    kind,
		    descriptor.program.modules.front().name,
		    std::format("{:016x}", hash.result())
		};
		cache.initial = cache.Read(device, properties);
		vk::PipelineCacheCreateInfo const info({}, cache.initial.size(), cache.initial.data());
		cache.native = ShareDeviceObject(
		    device,
		    device->createPipelineCache(info, nullptr, device.GetDispatcher())
		);
		return cache;
	}

	/** @brief Roll back the raw pipeline until its shared owner has been constructed. */
	[[nodiscard]] auto GuardPipelineCreation(
	    Device const& device,
	    vk::ResultValue<vk::Pipeline> const& result
	) {
		boost::scope::scope_fail rollback{[&device, handle = result.value]() noexcept {
			device->destroyPipeline(handle, nullptr, device.GetDispatcher());
		}};
		if (result.result != vk::Result::eSuccess || !result.value) {
			RejectPipeline<std::runtime_error> const Fail{device};
			Fail(
			    std::format("Vulkan pipeline creation failed ({})", static_cast<int>(result.result))
			);
		}
		return rollback;
	}

	vk::StencilOp NativeStencilOperation(StencilOperation operation) {
		static constexpr std::array s_values{
		    vk::StencilOp::eKeep,
		    vk::StencilOp::eZero,
		    vk::StencilOp::eReplace,
		    vk::StencilOp::eInvert,
		    vk::StencilOp::eIncrementAndClamp,
		    vk::StencilOp::eDecrementAndClamp,
		    vk::StencilOp::eIncrementAndWrap,
		    vk::StencilOp::eDecrementAndWrap
		};
		return s_values.at(static_cast<std::size_t>(operation));
	}

	vk::StencilOpState StencilFace(StencilFaceState const& face) {
		return {
		    NativeStencilOperation(face.fail_operation),
		    NativeStencilOperation(face.pass_operation),
		    NativeStencilOperation(face.depth_fail_operation),
		    static_cast<vk::CompareOp>(face.compare)
		};
	}

	[[nodiscard]] vk::BlendFactor NativeBlendFactor(BlendFactor factor) {
		static constexpr std::array s_factors{
		    vk::BlendFactor::eZero,
		    vk::BlendFactor::eOne,
		    vk::BlendFactor::eSrcColor,
		    vk::BlendFactor::eOneMinusSrcColor,
		    vk::BlendFactor::eSrcAlpha,
		    vk::BlendFactor::eOneMinusSrcAlpha,
		    vk::BlendFactor::eDstColor,
		    vk::BlendFactor::eOneMinusDstColor,
		    vk::BlendFactor::eDstAlpha,
		    vk::BlendFactor::eOneMinusDstAlpha,
		    vk::BlendFactor::eSrcAlphaSaturate,
		    vk::BlendFactor::eConstantColor,
		    vk::BlendFactor::eOneMinusConstantColor
		};
		return s_factors.at(static_cast<std::size_t>(factor));
	}

	[[nodiscard]] vk::PipelineColorBlendAttachmentState BlendAttachment(
	    fyuu_rhi::pipeline::ColorTargetState const& target
	) {
		auto const mask =
		    static_cast<vk::ColorComponentFlags>(static_cast<std::uint8_t>(target.write_mask));
		if (!target.blend) {
			return {vk::False, {}, {}, {}, {}, {}, {}, mask};
		}
		auto const& [color, alpha] = *target.blend;
		return {
		    vk::True,
		    NativeBlendFactor(color.source_factor),
		    NativeBlendFactor(color.destination_factor),
		    static_cast<vk::BlendOp>(color.operation),
		    NativeBlendFactor(alpha.source_factor),
		    NativeBlendFactor(alpha.destination_factor),
		    static_cast<vk::BlendOp>(alpha.operation),
		    mask
		};
	}

	[[nodiscard]] vk::PipelineDepthStencilStateCreateInfo DepthStencil(
	    fyuu_rhi::pipeline::DepthStencilState const& state
	) {
		auto front = StencilFace(state.stencil_front);
		auto back = StencilFace(state.stencil_back);
		front.compareMask = back.compareMask = state.stencil_read_mask;
		front.writeMask = back.writeMask = state.stencil_write_mask;
		return {
		    {},
		    state.depth_test_enabled,
		    state.depth_write_enabled,
		    static_cast<vk::CompareOp>(state.depth_compare),
		    vk::False,
		    state.stencil_enabled,
		    front,
		    back,
		    0.0f,
		    1.0f
		};
	}

	[[nodiscard]] vk::PipelineRasterizationStateCreateInfo Rasterization(
	    fyuu_rhi::pipeline::RasterizationState const& state,
	    vk::PhysicalDeviceFeatures const& features,
	    RejectPipeline<std::runtime_error> const& Fail
	) {
		using fyuu_rhi::pipeline::CullMode;
		using fyuu_rhi::pipeline::FrontFace;
		auto const& bias = state.depth_bias;
		if (bias.clamp != 0.0f && !features.depthBiasClamp) {
			Fail("Vulkan depth bias clamping is unsupported by this device");
		}
		auto cull = vk::CullModeFlagBits::eNone;
		if (state.cull_mode == CullMode::Front) {
			cull = vk::CullModeFlagBits::eFront;
		} else if (state.cull_mode == CullMode::Back) {
			cull = vk::CullModeFlagBits::eBack;
		}
		auto const front = state.front_face == FrontFace::CounterClockwise ?
		    vk::FrontFace::eCounterClockwise :
		    vk::FrontFace::eClockwise;
		return {
		    {},
		    vk::False,
		    vk::False,
		    vk::PolygonMode::eFill,
		    cull,
		    front,
		    bias.constant != 0 || bias.slope_scale != 0.0f,
		    static_cast<float>(bias.constant),
		    bias.clamp,
		    bias.slope_scale,
		    1.0f
		};
	}

	[[nodiscard]] vk::PipelineInputAssemblyStateCreateInfo InputAssembly(
	    fyuu_rhi::pipeline::PrimitiveState const& primitive,
	    bool tessellation,
	    RejectPipeline<> const& Reject
	) {
		auto const topology = primitive.topology;
		if (topology > PrimitiveTopology::TriangleStrip) {
			Reject("Invalid Vulkan primitive topology");
		}
		if (primitive.strip_index_format &&
		    (tessellation ||
		     (topology != PrimitiveTopology::LineStrip &&
		      topology != PrimitiveTopology::TriangleStrip))) {
			Reject("Vulkan primitive restart requires a strip topology");
		}
		static constexpr std::array s_topologies{
		    vk::PrimitiveTopology::ePointList,
		    vk::PrimitiveTopology::eLineList,
		    vk::PrimitiveTopology::eLineStrip,
		    vk::PrimitiveTopology::eTriangleList,
		    vk::PrimitiveTopology::eTriangleStrip
		};
		return {
		    {},
		    tessellation ? vk::PrimitiveTopology::ePatchList :
		                   s_topologies[static_cast<std::size_t>(topology)],
		    primitive.strip_index_format.has_value()
		};
	}

	[[nodiscard]] vk::Format ColorFormat(ResourceFlagBits format, RejectPipeline<> const& Reject) {
		if (format < ResourceFlagBits::R8Unorm || format >= ResourceFlagBits::D16Unorm) {
			Reject("Vulkan requires an uncompressed color format");
		}
		return fyuu_rhi::vulkan::TextureFormat(ResourceFlags{format}, Reject);
	}

	/** @brief Owns the input descriptions borrowed by the graphics pipeline create info. */
	struct VertexInput {
		std::vector<vk::VertexInputBindingDescription> buffers;
		std::vector<vk::VertexInputAttributeDescription> attributes;
	};

	[[nodiscard]] VertexInput VertexDescriptions(
	    fyuu_rhi::pipeline::VertexState const& vertex,
	    vk::PhysicalDeviceLimits const& limits,
	    RejectPipeline<> const& Reject
	) {
		VertexInput input;
		input.buffers.reserve(vertex.buffers.size());
		for (auto const& buffer : vertex.buffers) {
			bool const duplicate = std::ranges::contains(
			    input.buffers,
			    buffer.slot,
			    &vk::VertexInputBindingDescription::binding
			);
			if (duplicate || buffer.slot >= limits.maxVertexInputBindings ||
			    buffer.stride > limits.maxVertexInputBindingStride) {
				Reject("Invalid or duplicate Vulkan vertex buffer binding");
			}
			auto const rate = buffer.input_rate == fyuu_rhi::pipeline::VertexInputRate::Vertex ?
			    vk::VertexInputRate::eVertex :
			    vk::VertexInputRate::eInstance;
			input.buffers.emplace_back(buffer.slot, buffer.stride, rate);
		}
		input.attributes.reserve(vertex.attributes.size());
		for (auto const& attribute : vertex.attributes) {
			bool const bound = std::ranges::contains(
			    input.buffers,
			    attribute.slot,
			    &vk::VertexInputBindingDescription::binding
			);
			bool const duplicate = std::ranges::contains(
			    input.attributes,
			    attribute.location,
			    &vk::VertexInputAttributeDescription::location
			);
			if (!bound || duplicate || attribute.location >= limits.maxVertexInputAttributes ||
			    attribute.offset > limits.maxVertexInputAttributeOffset) {
				Reject("Invalid or duplicate Vulkan vertex attribute");
			}
			auto const format = attribute.format == ResourceFlagBits::R32G32B32Float ?
			    vk::Format::eR32G32B32Sfloat :
			    ColorFormat(attribute.format, Reject);
			input.attributes.emplace_back(
			    attribute.location,
			    attribute.slot,
			    format,
			    attribute.offset
			);
		}
		return input;
	}

	/** @brief Builds a matching single-subpass render pass when dynamic rendering is unavailable. */
	[[nodiscard]] auto CompatibleRenderPass(
	    Device const& device,
	    PipelineHeader::GraphicsState const& state
	) {
		std::vector<vk::AttachmentDescription> attachments;
		std::vector<vk::AttachmentReference> colors;
		attachments.reserve(state.color_formats.size() + 1);
		colors.reserve(state.color_formats.size());
		auto Add = [&](vk::Format format, vk::ImageLayout layout) {
			auto const index = static_cast<std::uint32_t>(attachments.size());
			attachments.emplace_back(
			    vk::AttachmentDescriptionFlags{},
			    format,
			    state.samples,
			    vk::AttachmentLoadOp::eDontCare,
			    vk::AttachmentStoreOp::eStore,
			    vk::AttachmentLoadOp::eDontCare,
			    vk::AttachmentStoreOp::eDontCare,
			    vk::ImageLayout::eUndefined,
			    layout
			);
			return vk::AttachmentReference{index, layout};
		};
		for (auto format : state.color_formats) {
			colors.push_back(Add(format, vk::ImageLayout::eColorAttachmentOptimal));
		}
		bool const has_depth = state.depth_stencil_format != vk::Format::eUndefined;
		auto const depth = has_depth ?
		    Add(state.depth_stencil_format, vk::ImageLayout::eDepthStencilAttachmentOptimal) :
		    vk::AttachmentReference{};
		vk::SubpassDescription const subpass(
		    {},
		    vk::PipelineBindPoint::eGraphics,
		    {},
		    colors,
		    {},
		    has_depth ? &depth : nullptr
		);
		vk::RenderPassCreateInfo const info({}, attachments, subpass);
		return ShareDeviceObject(
		    device,
		    device->createRenderPass(info, nullptr, device.GetDispatcher())
		);
	}

	/** @brief Query the core features and the dynamic rendering path enabled by device creation. */
	[[nodiscard]] auto QueryGraphicsFeatures(
	    fyuu_rhi::vulkan::PhysicalDevice const& physical,
	    vk::PhysicalDeviceProperties const& properties
	) {
		auto const& dispatcher = physical.GetDispatcher();
		auto const version = physical.EffectiveApiVersion(properties);
		bool dynamic = version >= vk::ApiVersion13;
		if (!dynamic && version >= vk::ApiVersion11) {
			auto const support = physical.QueryExtensionSupport(properties);
			dynamic = support.Has(vk::KHRDynamicRenderingExtensionName) &&
			    (version >= vk::ApiVersion12 ||
				 (support.Has(vk::KHRCreateRenderpass2ExtensionName) &&
				  support.Has(vk::KHRDepthStencilResolveExtensionName)));
		}
		vk::StructureChain<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceDynamicRenderingFeatures>
		    query;
		auto& core = query.get<vk::PhysicalDeviceFeatures2>();
		if (dynamic) {
			physical.impl.getFeatures2(&core, dispatcher);
		} else {
			core.features = physical.impl.getFeatures(dispatcher);
		}
		return query;
	}

	/** @brief Owns the fixed-function data borrowed by the native graphics description. */
	struct GraphicsInputs {
		PipelineHeader::GraphicsState pipeline;
		VertexInput vertex;
		std::vector<vk::PipelineColorBlendAttachmentState> attachments;
		vk::PipelineInputAssemblyStateCreateInfo assembly;
		vk::PipelineRasterizationStateCreateInfo rasterization;
		vk::PipelineDepthStencilStateCreateInfo depth;
	};

	[[nodiscard]] GraphicsInputs BuildGraphicsInputs(
	    Device const& device,
	    fyuu_rhi::pipeline::GraphicsPipelineDescriptor const& descriptor,
	    vk::PhysicalDeviceProperties const& properties,
	    fyuu_rhi::GraphicsStages const& stages
	) {
		RejectPipeline const Reject{device};
		RejectPipeline<std::runtime_error> const Fail{device};
		auto const physical = device.GetPhysicalDevice();
		if (stages.mesh) {
			auto const capabilities =
			    fyuu_rhi::GetCapabilities<fyuu_rhi::vulkan::PhysicalDevice>{physical}();
			if (!capabilities.mesh_shader || (stages.task && !capabilities.task_shader)) {
				Fail("Requested Vulkan mesh or task stage is unsupported by this device");
			}
		}
		auto const support = QueryGraphicsFeatures(physical, properties);
		auto const& features = support.get<vk::PhysicalDeviceFeatures2>().features;
		if ((stages.hull && !features.tessellationShader) ||
		    (stages.geometry && !features.geometryShader)) {
			Fail("Requested Vulkan graphics shader stage is unsupported by this device");
		}
		PipelineHeader::GraphicsState state{};
		auto vertex = stages.vertex ?
		    VertexDescriptions(descriptor.vertex, properties.limits, Reject) :
		    VertexInput{};
		auto const assembly = InputAssembly(descriptor.primitive, stages.hull.has_value(), Reject);
		auto const rasterization = Rasterization(descriptor.rasterization, features, Fail);

		auto const& ms = descriptor.multisample;
		if (ms.sample_count < ResourceFlagBits::Sample1 ||
		    ms.sample_count > ResourceFlagBits::Sample64) {
			Reject("Invalid Vulkan sample count");
		}
		state.samples = fyuu_rhi::vulkan::SampleCount(ResourceFlags{ms.sample_count});

		if (descriptor.color_targets.size() > properties.limits.maxColorAttachments) {
			Reject("Too many Vulkan color attachments");
		}
		std::vector<vk::PipelineColorBlendAttachmentState> attachments;
		attachments.reserve(descriptor.color_targets.size());
		state.color_formats.reserve(descriptor.color_targets.size());
		for (auto const& target : descriptor.color_targets) {
			state.color_formats.push_back(ColorFormat(target.format, Reject));
			attachments.push_back(BlendAttachment(target));
			if (!features.independentBlend && attachments.front() != attachments.back()) {
				Fail("Independent blending is unsupported by this Vulkan device");
			}
		}

		if (descriptor.depth_stencil) {
			auto const& ds = *descriptor.depth_stencil;
			if (ds.format < ResourceFlagBits::D16Unorm ||
			    ds.format > ResourceFlagBits::D32FloatS8X24Uint) {
				Reject("Vulkan requires a depth/stencil attachment format");
			}
			state.depth_stencil_format =
			    fyuu_rhi::vulkan::TextureFormat(ResourceFlags{ds.format}, Reject);
			if (ds.stencil_enabled &&
			    StencilFormat(state.depth_stencil_format) == vk::Format::eUndefined) {
				Reject("Stencil testing requires a Vulkan format with stencil bits");
			}
		}
		if (!support.get<vk::PhysicalDeviceDynamicRenderingFeatures>().dynamicRendering) {
			state.compatible_render_pass = CompatibleRenderPass(device, state);
		}
		return {
		    std::move(state),
		    std::move(vertex),
		    std::move(attachments),
		    assembly,
		    rasterization,
		    descriptor.depth_stencil ? DepthStencil(*descriptor.depth_stencil) :
		                               vk::PipelineDepthStencilStateCreateInfo{}
		};
	}

	/** @brief The native group order is also the shader table record order. */
	[[nodiscard]] auto ShaderGroups(
	    fyuu_rhi::pipeline::RayTracingPipelineDescriptor const& descriptor,
	    std::uint32_t total
	) {
		auto const entries = descriptor.program.entry_points;
		constexpr auto unused = ~std::uint32_t{0};
		std::vector<vk::RayTracingShaderGroupCreateInfoKHR> groups;
		groups.reserve(total);
		auto AddGeneral = [&](Stage stage) {
			for (std::uint32_t i = 0; i < entries.size(); ++i) {
				if (entries[i].stage == stage) {
					groups.emplace_back(
					    vk::RayTracingShaderGroupTypeKHR::eGeneral,
					    i,
					    unused,
					    unused,
					    unused
					);
				}
			}
		};
		AddGeneral(Stage::RayGeneration);
		AddGeneral(Stage::Miss);
		for (auto const& group : descriptor.hit_groups) {
			groups.emplace_back(
			    group.intersection ? vk::RayTracingShaderGroupTypeKHR::eProceduralHitGroup :
			                         vk::RayTracingShaderGroupTypeKHR::eTrianglesHitGroup,
			    unused,
			    group.closest_hit.value_or(unused),
			    group.any_hit.value_or(unused),
			    group.intersection.value_or(unused)
			);
		}
		AddGeneral(Stage::Callable);
		return groups;
	}

	/** @brief Allocates a host-writable buffer for ray tracing shader group handles. */
	[[nodiscard]] fyuu_rhi::vulkan::Resource AllocateShaderTable(
	    fyuu_rhi::vulkan::LogicalDevice const& logical_device,
	    vk::DeviceSize size
	) {
		vk::BufferCreateInfo const info{
		    {},
		    size,
		    vk::BufferUsageFlagBits::eShaderBindingTableKHR |
		        vk::BufferUsageFlagBits::eShaderDeviceAddress
		};
		VmaAllocationCreateInfo const allocation_info{
		    .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
		    .usage = VMA_MEMORY_USAGE_AUTO,
		    .requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT
		};
		::VkBuffer buffer{};
		::VmaAllocation allocation{};
		if (auto const result = static_cast<vk::Result>(vmaCreateBuffer(
		        logical_device.get(),
		        info,
		        &allocation_info,
		        &buffer,
		        &allocation,
		        nullptr
		    ));
		    result != vk::Result::eSuccess) {
			logical_device.GetDevice().LogAndThrow(
			    result,
			    "vmaCreateBuffer for shader binding table"
			);
		}
		boost::scope::scope_fail rollback{[&]() noexcept {
			vmaDestroyBuffer(logical_device.get(), buffer, allocation);
		}};
		return {vk::Buffer{buffer}, logical_device, allocation, {info.size, info.usage}};
	}

	/** @brief Expand the driver's packed handles backwards so padding cannot overwrite unread handles. */
	void WriteShaderTable(
	    fyuu_rhi::vulkan::Resource& table,
	    fyuu_rhi::ResourceDataRange range,
	    vk::Pipeline pipeline,
	    std::span<vk::StridedDeviceAddressRegionKHR const, 4> regions,
	    std::uint32_t total,
	    std::uint32_t handle_size
	) {
		auto device = table.GetLogicalDevice().GetDevice();
		fyuu_rhi::vulkan::UploadBuffer(table, range, [&](std::byte* data) {
			auto const status = device->getRayTracingShaderGroupHandlesKHR(
			    pipeline,
			    0,
			    total,
			    static_cast<std::size_t>(total) * handle_size,
			    data,
			    device.GetDispatcher()
			);
			if (status != vk::Result::eSuccess) {
				RejectPipeline<std::runtime_error> const Fail{device};
				Fail(
				    std::format(
				        "Vulkan shader group handle query failed ({})",
				        static_cast<int>(status)
				    )
				);
			}
			auto record = total;
			for (auto const& region : std::views::reverse(regions)) {
				for (auto end = region.size; end > 0; end -= region.stride) {
					auto const destination = region.deviceAddress + end - region.stride;
					auto const source = static_cast<std::size_t>(--record) * handle_size;
					if (source != destination) {
						std::memmove(data + destination, data + source, handle_size);
					}
				}
			}
		});
	}

	[[nodiscard]] vk::DeviceAddress ShaderTableAddress(
	    vk::PhysicalDeviceProperties const& properties,
	    fyuu_rhi::vulkan::Resource const& table
	) {
		auto device = table.GetLogicalDevice().GetDevice();
		auto const& dispatcher = device.GetDispatcher();
		auto const buffer = std::visit(
		    []<class T>(T value) -> vk::Buffer {
			    if constexpr (std::is_same_v<T, vk::Buffer>) {
				    return value;
			    } else {
				    throw std::logic_error("The Vulkan shader table requires a buffer");
			    }
		    },
		    table.get()
		);
		vk::BufferDeviceAddressInfo const info{buffer};
		auto const address =
		    device.GetPhysicalDevice().EffectiveApiVersion(properties) >= vk::ApiVersion12 ?
		    device->getBufferAddress(info, dispatcher) :
		    device->getBufferAddressKHR(info, dispatcher);
		if (!address) {
			RejectPipeline<std::runtime_error> const Fail{device};
			Fail("Vulkan returned a null shader table device address");
		}
		return address;
	}

	[[nodiscard]] PipelineHeader::RayTracingState BuildShaderTable(
	    fyuu_rhi::vulkan::LogicalDevice const& logical_device,
	    vk::PhysicalDeviceProperties const& properties,
	    vk::PhysicalDeviceRayTracingPipelinePropertiesKHR const& ray,
	    vk::Pipeline pipeline,
	    fyuu_rhi::RayTracingShaderCounts counts
	) {
		auto Align = [](vk::DeviceSize n, vk::DeviceSize alignment) {
			return (n + alignment - 1) & ~(alignment - 1);
		};
		auto const base = ray.shaderGroupBaseAlignment;
		auto const handle_size = ray.shaderGroupHandleSize;
		auto const stride = Align(handle_size, ray.shaderGroupHandleAlignment);
		if (stride > ray.maxShaderGroupStride) {
			RejectPipeline<std::runtime_error> const Fail{logical_device.GetDevice()};
			Fail("Vulkan shader group handle stride exceeds the device limit");
		}
		vk::DeviceSize bytes = 0;
		auto Place = [&](std::uint32_t count) -> vk::StridedDeviceAddressRegionKHR {
			if (!count) {
				return {};
			}
			auto const offset = Align(bytes, base);
			bytes = offset + count * stride;
			return {offset, stride, count * stride};
		};
		std::array
		    regions{Place(1u), Place(counts.miss), Place(counts.hit), Place(counts.callable)};

		auto table = AllocateShaderTable(logical_device, bytes + base - 1);
		auto const address = ShaderTableAddress(properties, table);
		auto const start = Align(address, base);
		fyuu_rhi::ResourceDataRange const range{
		    static_cast<std::size_t>(start - address),
		    static_cast<std::size_t>(bytes)
		};
		WriteShaderTable(
		    table,
		    range,
		    pipeline,
		    regions,
		    static_cast<std::uint32_t>(counts.Total()),
		    handle_size
		);
		/** @brief Upload uses relative offsets. Tracing requires absolute device addresses. */
		for (auto& region : regions) {
			if (region.size) {
				region.deviceAddress += start;
			}
		}
		return {std::move(table), regions};
	}
} // namespace

namespace fyuu_rhi::vulkan {
	ResourceGroupBuilder Pipeline::CreateResourceGroupBuilder(std::string_view name) {
		if (!*this) {
			throw std::logic_error("Cannot create a resource group on an empty Vulkan pipeline");
		}
		if (name.empty()) {
			RejectPipeline{GetDevice()}("Vulkan resource group name cannot be empty");
		}

		return {.pipeline = *this, .name = std::string(name)};
	}

	Pipeline::DescriptorLayout Pipeline::GetDescriptorLayout(BuildResourceGroupPassKey) const {
		auto const& header = getHeader();
		return {header.layout, header.descriptor_set_layouts, header.modules};
	}
} // namespace fyuu_rhi::vulkan

namespace fyuu_rhi {
	void BindBuffer<vulkan::ResourceGroupBuilder, vulkan::Resource>::operator()(
	    std::string_view path,
	    vulkan::Resource const& buffer,
	    std::size_t offset,
	    std::size_t size,
	    std::uint32_t array_element
	) const {
		using Usage = vk::BufferUsageFlagBits;
		ValidateBuilder(builder);
		auto const device = builder.pipeline.GetDevice();
		RejectPipeline const Reject{device};
		if (!std::holds_alternative<vk::Buffer>(buffer.get()) ||
		    buffer.GetLogicalDevice().GetDevice().get() != device.get()) {
			Reject("The Vulkan buffer must belong to the resource group's device");
		}
		auto const info = buffer.GetBufferInfo();
		if (!(info.usage & (Usage::eUniformBuffer | Usage::eStorageBuffer))) {
			Reject("A Vulkan buffer binding requires uniform or storage buffer usage");
		}
		if (offset >= info.size || !size) {
			Reject("A Vulkan buffer binding requires a nonempty range within the buffer");
		}
		auto const remaining = info.size - offset;
		if (size == pipeline::PipelineWholeBuffer) {
			size = static_cast<std::size_t>(remaining);
		} else if (size > remaining) {
			Reject("The Vulkan binding range exceeds the buffer size");
		}
		SetBinding(
		    builder,
		    path,
		    array_element,
		    vulkan::ResourceGroupBuilder::Buffer{buffer, {offset, size}}
		);
	}

	void BindView<vulkan::ResourceGroupBuilder, vulkan::View>::operator()(
	    std::string_view path,
	    vulkan::View const& view,
	    std::uint32_t array_element
	) const {
		ValidateBuilder(builder);
		ValidateBindingView(builder.pipeline.GetDevice(), view, false);
		SetBinding(builder, path, array_element, view);
	}

	void BindSampler<vulkan::ResourceGroupBuilder, vulkan::Sampler>::operator()(
	    std::string_view path,
	    vulkan::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		ValidateBuilder(builder);
		ValidateBindingSampler(builder.pipeline.GetDevice(), sampler);
		SetBinding(builder, path, array_element, sampler);
	}

	void BindCombined<vulkan::ResourceGroupBuilder, vulkan::View, vulkan::Sampler>::operator()(
	    std::string_view path,
	    vulkan::View const& view,
	    vulkan::Sampler const& sampler,
	    std::uint32_t array_element
	) const {
		ValidateBuilder(builder);
		auto const device = builder.pipeline.GetDevice();
		ValidateBindingView(device, view, true);
		ValidateBindingSampler(device, sampler);
		SetBinding(
		    builder,
		    path,
		    array_element,
		    vulkan::ResourceGroupBuilder::Combined{view, sampler}
		);
	}

	void BindAccelerationStructure<vulkan::ResourceGroupBuilder, vulkan::Resource>::operator()(
	    std::string_view path,
	    vulkan::Resource const& structure,
	    std::uint32_t array_element
	) const {
		ValidateBuilder(builder);
		auto const device = builder.pipeline.GetDevice();
		if (!std::holds_alternative<vk::AccelerationStructureKHR>(structure.get()) ||
		    structure.GetLogicalDevice().GetDevice().get() != device.get() ||
		    structure.GetBuildInfo().GetType() != vk::AccelerationStructureTypeKHR::eTopLevel) {
			RejectPipeline{
			    device
			}("A Vulkan acceleration structure binding requires a TLAS on the group's device");
		}
		SetBinding(builder, path, array_element, structure);
	}

	vulkan::ResourceGroup BuildResourceGroup<vulkan::ResourceGroupBuilder>::operator()() const {
		if (!builder.pipeline) {
			throw std::logic_error("Cannot build an empty Vulkan resource group builder");
		}
		std::ranges::sort(builder.bindings, [](auto const& a, auto const& b) {
			return a.path == b.path ? a.array_element < b.array_element : a.path < b.path;
		});
		/** @brief Each selected set must be complete because binding it replaces the entire set. */
		auto descriptors =
		    builder.pipeline.GetDescriptorLayout(vulkan::Pipeline::BuildResourceGroupPassKey{});
		vulkan::ResourceGroup group{.layout = std::move(descriptors.layout)};
		if (!builder.bindings.empty()) {
			using Binding = vulkan::ResourceGroupBuilder::Binding;
			using Set = vulkan::ResourceGroup::Set;
			struct Range {
				std::span<Binding const> elements;
				std::uint32_t space;
				std::uint32_t slot;
				vk::DescriptorType type;
			};

			auto const device = builder.pipeline.GetDevice();
			RejectPipeline const Reject{device};
			std::vector<Range> ranges;
			std::vector<vk::DescriptorPoolSize> sizes;
			ranges.reserve(builder.bindings.size());
			std::size_t matched = 0;
			descriptors.modules.WithLayouts(SLANG_SPIRV, [&](auto* layout, auto* native) {
				std::string path;
				/// @brief Omit the block prefix except when binding its implicit uniform buffer.
				auto Append = [&](this auto const& Self,
				                  shader::BindingLocation const& field) -> void {
					if (field.parent && (field.parent->parent || !field.block)) {
						Self(*field.parent);
						path = std::format("{}.", path);
					}
					auto* variable = field.block && !field.parent ? field.block : field.variable;
					auto const* name = variable->getName();
					if (!name || !*name) {
						throw std::runtime_error("Missing Vulkan shader variable name");
					}
					path = std::format("{}{}", path, name);
				};
				shader::VisitBindings(
				    layout,
				    native,
				    [&](auto const& binding, auto const& location) {
					    path.clear();
					    Append(location);
					    auto const elements =
					        std::ranges::equal_range(builder.bindings, path, {}, &Binding::path);
					    auto const type = DescriptorType(binding.flags, location);
					    if (!elements.empty()) {
						    if (std::ranges::any_of(ranges, [&](auto const& range) {
							        return !range.elements.empty() &&
							            range.elements.front().path == path;
						        })) {
							    Reject(std::format("Ambiguous Vulkan shader variable '{}'", path));
						    }
						    if (elements.size() != binding.count ||
							    elements.back().array_element >= binding.count) {
							    Reject(
							        std::format(
							            "Vulkan '{}' requires exactly {} elements",
							            path,
							            binding.count
							        )
							    );
						    }
						    matched += elements.size();
						    auto set = std::ranges::find(group.sets, binding.space, &Set::space);
						    if (set == group.sets.end()) {
							    group.sets.push_back({{}, binding.space, 0});
							    set = group.sets.end() - 1;
						    }
						    if (type == vk::DescriptorType::eUniformBufferDynamic ||
							    type == vk::DescriptorType::eStorageBufferDynamic) {
							    set->dynamic_offset_count += binding.count;
						    }
						    /// @brief Vulkan sums pool sizes with the same descriptor type.
						    sizes.emplace_back(type, binding.count);
					    }
					    ranges.push_back({elements, binding.space, binding.slot, type});
				    }
				);
			});
			if (matched != builder.bindings.size()) {
				for (auto const& binding : builder.bindings) {
					if (std::ranges::none_of(ranges, [&](auto const& range) {
						    return !range.elements.empty() &&
						        range.elements.front().path == binding.path;
					    })) {
						Reject(std::format("Unknown Vulkan shader variable '{}'", binding.path));
					}
				}
			}

			for (auto const& range : ranges) {
				if (range.elements.empty() &&
				    std::ranges::contains(group.sets, range.space, &Set::space)) {
					Reject(
					    std::format("Missing Vulkan binding {} in set {}", range.slot, range.space)
					);
				}
			}
			auto const& dispatcher = device.GetDispatcher();
			auto const physical = device.GetPhysicalDevice();
			auto const limits = physical.impl.getProperties(physical.GetDispatcher()).limits;
			vk::DescriptorPoolCreateInfo const pool_info{
			    {},
			    shader::CheckedUint32(group.sets.size(), "descriptor set count"),
			    sizes
			};
			group.pool = ShareDeviceObject(
			    device,
			    device->createDescriptorPool(pool_info, nullptr, dispatcher)
			);
			std::ranges::sort(group.sets, {}, &Set::space);
			for (auto& set : group.sets) {
				auto const set_layout = *descriptors.set_layouts.at(set.space);
				vk::DescriptorSetAllocateInfo const info{*group.pool, 1u, &set_layout};
				auto const status = device->allocateDescriptorSets(&info, &set.handle, dispatcher);
				if (status != vk::Result::eSuccess) {
					RejectPipeline<std::runtime_error>{device}(std::format(
					    "Vulkan descriptor set allocation failed ({})",
					    static_cast<int>(status)
					));
				}
				for (auto const& range : ranges) {
					if (range.space != set.space) {
						continue;
					}
					for (auto const& element : range.elements) {
						WriteDescriptor Write{
						    Reject,
						    limits,
						    element.path,
						    {set.handle, range.slot, element.array_element, 1u, range.type}
						};
						std::visit(Write, element.value);
						device->updateDescriptorSets(Write.write, {}, dispatcher);
					}
				}
			}
		}
		group.bindings = std::move(builder.bindings);
		group.name = std::move(builder.name);
		builder.pipeline = {};
		return group;
	}

	std::string_view GetResourceGroupName<vulkan::ResourceGroup>::operator()() const noexcept {
		return group.name;
	}

	vulkan::Pipeline CreateComputePipeline<vulkan::LogicalDevice>::operator()(
	    pipeline::ComputePipelineDescriptor const& descriptor
	) const {
		auto device = logical_device.GetDevice();
		ValidateComputePipeline(descriptor, RejectPipeline{device});

		auto physical = device.GetPhysicalDevice();
		auto const properties = physical.impl.getProperties(physical.GetDispatcher());
		auto program = CompileSPIRV(device, properties, descriptor.program);
		vk::ComputePipelineCreateInfo const info(
		    {},
		    program.stages.front(),
		    *program.pipeline.layout
		);
		auto const cache = OpenPipelineCache(properties, program, descriptor);
		auto const result =
		    device->createComputePipeline(*cache.native, info, nullptr, device.GetDispatcher());
		auto rollback = GuardPipelineCreation(device, result);
		cache.Save();
		return {result.value, std::move(program.pipeline)};
	}

	vulkan::Pipeline CreateGraphicsPipeline<vulkan::LogicalDevice>::operator()(
	    pipeline::GraphicsPipelineDescriptor const& descriptor
	) const {
		auto device = logical_device.GetDevice();
		RejectPipeline const Reject{device};
		auto const stages = ValidateGraphicsPipeline(descriptor, Reject);
		auto const physical = device.GetPhysicalDevice();
		auto const properties = physical.impl.getProperties(physical.GetDispatcher());
		auto inputs = BuildGraphicsInputs(device, descriptor, properties, stages);
		auto program = CompileSPIRV(device, properties, descriptor.program);
		auto const cache = OpenPipelineCache(properties, program, descriptor);

		auto const& graphics = inputs.pipeline;
		vk::PipelineVertexInputStateCreateInfo const vertex(
		    {},
		    inputs.vertex.buffers,
		    inputs.vertex.attributes
		);
		auto const& samples = descriptor.multisample;
		std::array<vk::SampleMask, 2> const masks{samples.mask, samples.mask};
		vk::PipelineMultisampleStateCreateInfo const multisample(
		    {},
		    graphics.samples,
		    vk::False,
		    0.0f,
		    masks.data(),
		    samples.alpha_to_coverage_enabled
		);
		vk::PipelineColorBlendStateCreateInfo const
		    blend({}, vk::False, vk::LogicOp::eCopy, inputs.attachments);
		vk::PipelineRenderingCreateInfo const rendering(
		    {},
		    graphics.color_formats,
		    graphics.depth_stencil_format,
		    StencilFormat(graphics.depth_stencil_format)
		);
		vk::PipelineTessellationStateCreateInfo const patches({}, program.patch_control_points);
		vk::PipelineViewportStateCreateInfo const viewport({}, 1u, nullptr, 1u, nullptr);
		constexpr std::array dynamic_states{
		    vk::DynamicState::eViewport,
		    vk::DynamicState::eScissor
		};
		vk::PipelineDynamicStateCreateInfo const dynamic({}, dynamic_states);

		auto const render_pass = graphics.compatible_render_pass.get();
		vk::GraphicsPipelineCreateInfo const info(
		    {},
		    program.stages,
		    stages.vertex ? &vertex : nullptr,
		    stages.vertex ? &inputs.assembly : nullptr,
		    program.patch_control_points ? &patches : nullptr,
		    &viewport,
		    &inputs.rasterization,
		    &multisample,
		    descriptor.depth_stencil ? &inputs.depth : nullptr,
		    &blend,
		    &dynamic,
		    *program.pipeline.layout,
		    render_pass,
		    0u,
		    {},
		    0,
		    render_pass ? nullptr : &rendering
		);

		auto const result =
		    device->createGraphicsPipeline(*cache.native, info, nullptr, device.GetDispatcher());
		auto rollback = GuardPipelineCreation(device, result);
		program.pipeline.state = std::move(inputs.pipeline);
		cache.Save();
		return {result.value, std::move(program.pipeline)};
	}

	vulkan::Pipeline CreateRayTracingPipeline<vulkan::LogicalDevice>::operator()(
	    pipeline::RayTracingPipelineDescriptor const& descriptor
	) const {
		auto device = logical_device.GetDevice();
		RejectPipeline const Reject{device};
		auto const counts = ValidateRayTracingPipeline(descriptor, Reject);
		auto physical = device.GetPhysicalDevice();
		if (!GetCapabilities<vulkan::PhysicalDevice>{physical}().ray_tracing_pipeline) {
			RejectPipeline<std::runtime_error> const Fail{device};
			Fail("Vulkan ray tracing pipelines are unsupported by this device");
		}
		vk::PhysicalDeviceRayTracingPipelinePropertiesKHR ray{};
		vk::PhysicalDeviceProperties2 query{{}, &ray};
		physical.impl.getProperties2(&query, physical.GetDispatcher());
		if (!descriptor.max_recursion_depth ||
		    descriptor.max_recursion_depth > ray.maxRayRecursionDepth) {
			Reject("Vulkan ray tracing recursion depth exceeds the device limit");
		}

		auto const groups = ShaderGroups(descriptor, static_cast<std::uint32_t>(counts.Total()));
		auto program = CompileSPIRV(device, query.properties, descriptor.program);
		auto const cache = OpenPipelineCache(query.properties, program, descriptor);
		vk::RayTracingPipelineCreateInfoKHR const info(
		    {},
		    program.stages,
		    groups,
		    descriptor.max_recursion_depth,
		    nullptr,
		    nullptr,
		    nullptr,
		    *program.pipeline.layout
		);
		auto const result = device->createRayTracingPipelineKHR(
		    {},
		    *cache.native,
		    info,
		    nullptr,
		    device.GetDispatcher()
		);
		auto rollback = GuardPipelineCreation(device, result);

		program.pipeline.state =
		    BuildShaderTable(logical_device, query.properties, ray, result.value, counts);
		cache.Save();
		return {result.value, std::move(program.pipeline)};
	}
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
