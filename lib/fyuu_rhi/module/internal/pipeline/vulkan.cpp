module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <cstdint>
#include <format>
#include <ranges>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>
#include <limits>

#include <mutex>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:vulkan_pipeline;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :native_operations;
import :pipeline;
import :pipeline_dispatch;
import :pipeline_resource_group_dispatch;
import :pipeline_resource_group_factory;
import :resource_factory;
import :sampler_factory;
import :view_factory;
import :vulkan_data;
import :memory_pressure;

namespace fyuu_rhi {

	/** @brief Validates reflected bindings and creates an immutable vulkan resource group. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    vulkan::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	) {
		auto DescriptorType = [](ResourceFlags const& flags) -> vk::DescriptorType {
			using Bits = ResourceFlagBits;
			if (flags.Contains(Bits::AccelerationStructure)) {
				return vk::DescriptorType::eAccelerationStructureKHR;
			}
			if (flags.Contains(Bits::UniformBuffer)) {
				return vk::DescriptorType::eUniformBufferDynamic;
			}
			if (flags.Contains(Bits::StorageBuffer)) {
				return vk::DescriptorType::eStorageBufferDynamic;
			}
			bool view = flags.Contains(Bits::TextureBinding) || flags.Contains(Bits::StorageBinding);
			bool sampler = flags.Contains(Bits::SamplerBinding);
			if (view && sampler) {
				return vk::DescriptorType::eCombinedImageSampler;
			}
			if (flags.Contains(Bits::StorageBinding)) {
				return vk::DescriptorType::eStorageImage;
			}
			if (view) {
				return vk::DescriptorType::eSampledImage;
			}
			if (sampler) {
				return vk::DescriptorType::eSampler;
			}
			throw std::invalid_argument("Unsupported Vulkan pipeline binding type");
		};

		/// Names, in words, the value kind a descriptor type accepts.
		auto ExpectedBindingValue = [](vk::DescriptorType type) noexcept -> char const* {
			switch (type) {
			case vk::DescriptorType::eAccelerationStructureKHR:
				return "a top-level acceleration structure";
			case vk::DescriptorType::eUniformBufferDynamic:
			case vk::DescriptorType::eStorageBufferDynamic:
				return "a buffer";
			case vk::DescriptorType::eSampledImage:
			case vk::DescriptorType::eStorageImage:
				return "an image view";
			case vk::DescriptorType::eSampler:
				return "a sampler";
			case vk::DescriptorType::eCombinedImageSampler:
				return "an image view and a sampler";
			default:
				return "a value this backend does not support";
			}
		};

		/// Rejects a value whose kind does not belong in the slot the pipeline declared.
		///
		/// The check is derived from the descriptor type the write below uses, so it
		/// cannot disagree with what reaches vkUpdateDescriptorSets. Without it a
		/// mismatched value is written anyway: a uniform-buffer slot filled with an image
		/// view writes pImageInfo under eUniformBufferDynamic, and a combined slot given
		/// only a view writes a combined descriptor with no sampler.
		///
		/// The layout side keeps its own copy of the flags-to-type mapping (see
		/// DescriptorType in the Vulkan logical device); the two agree on every
		/// combination the reflection produces today.
		auto ValidateBindingValue = [&ExpectedBindingValue](
			vk::DescriptorType type,
			pipeline::ResourceBinding const& binding
		) -> void {
			bool const has_buffer = binding.value.Buffer() != nullptr;
			bool const has_view = binding.value.BoundView() != nullptr;
			bool const has_sampler = binding.value.BoundSampler() != nullptr;
			bool matches = false;
			switch (type) {
			case vk::DescriptorType::eAccelerationStructureKHR:
				matches = binding.value.BoundAccelerationStructure() != nullptr;
				break;
			case vk::DescriptorType::eUniformBufferDynamic:
			case vk::DescriptorType::eStorageBufferDynamic:
				matches = has_buffer && !has_view && !has_sampler;
				break;
			case vk::DescriptorType::eSampledImage:
			case vk::DescriptorType::eStorageImage:
				matches = has_view && !has_sampler;
				break;
			case vk::DescriptorType::eSampler:
				matches = has_sampler && !has_view;
				break;
			case vk::DescriptorType::eCombinedImageSampler:
				matches = has_view && has_sampler;
				break;
			default:
				break;
			}
			if (!matches) {
				throw std::invalid_argument(
					std::format(
						"A resource does not match the Vulkan pipeline slot: it expects {}",
						ExpectedBindingValue(type)
					)
				);
			}
		};

		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeResource = [](Resource const* resource) -> vulkan::Resource const& {
			if (!resource || !resource->m_impl) {
				throw std::invalid_argument("A Vulkan buffer binding is empty");
			}
			auto result = std::get_if<vulkan::Resource>(&resource->m_impl->native);
			if (!result) {
				throw std::invalid_argument("A Vulkan pipeline cannot bind a foreign resource");
			}
			return *result;
		};

		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeView = [](View const* view) -> vulkan::View const& {
			if (!view || !view->m_impl) {
				throw std::invalid_argument("A Vulkan view binding is empty");
			}
			auto result = std::get_if<vulkan::View>(&view->m_impl->native);
			if (!result) {
				throw std::invalid_argument("A Vulkan pipeline cannot bind a foreign view");
			}
			return *result;
		};

		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeSampler = [](Sampler const* sampler) -> vulkan::Sampler const& {
			if (!sampler || !sampler->m_impl) {
				throw std::invalid_argument("A Vulkan sampler binding is empty");
			}
			auto result = std::get_if<vulkan::Sampler>(&sampler->m_impl->native);
			if (!result) {
				throw std::invalid_argument("A Vulkan pipeline cannot bind a foreign sampler");
			}
			return *result;
		};

		using Bits = ResourceFlagBits;
		if (space >= native->descriptor_set_layouts.size()) {
			throw std::out_of_range("The Vulkan pipeline resource-group space is out of range");
		}

		auto FindMetadata = [native, space](std::uint32_t slot) {
			return std::ranges::find_if(
				native->bindings,
				[space, slot](pipeline::BindingMetadata const& metadata) {
					return metadata.space == space && metadata.slot == slot;
				}
			);
			};

		for (auto const& binding : bindings) {
			auto metadata = FindMetadata(binding.slot);
			if (metadata == native->bindings.end()) {
				throw std::invalid_argument("The Vulkan pipeline space has no requested slot");
			}
			if (binding.array_element >= metadata->count) {
				throw std::out_of_range(
					"The Vulkan pipeline binding array element exceeds its declared count"
				);
			}
			if (
				std::count_if(
					bindings.begin(),
					bindings.end(),
					[&binding](pipeline::ResourceBinding const& candidate) {
						return candidate.slot == binding.slot && candidate.array_element == binding.array_element;
					}
				) != 1
			) {
				throw std::invalid_argument("A Vulkan pipeline binding is specified more than once");
			}
			/// The layout decides which value kinds this slot accepts, so a mismatch is
			/// rejected here, before any descriptor is allocated or written.
			ValidateBindingValue(DescriptorType(metadata->flags), binding);
		}
		for (auto const& metadata : native->bindings) {
			if (metadata.space != space) {
				continue;
			}
			for (std::uint32_t element = 0u; element < metadata.count; ++element) {
				auto found = std::ranges::find_if(
					bindings,
					[&metadata, element](pipeline::ResourceBinding const& binding) {
						return binding.slot == metadata.slot &&	binding.array_element == element;
					}
				);
				if (found == bindings.end()) {
					throw std::invalid_argument("A Vulkan resource group requires every descriptor array element");
				}
			}
		}

		std::vector<vk::DescriptorPoolSize> pool_sizes;
		for (auto const& metadata : native->bindings) {
			if (metadata.space != space) {
				continue;
			}
			auto type = DescriptorType(metadata.flags);
			auto existing = std::ranges::find_if(
				pool_sizes,
				[type](vk::DescriptorPoolSize const& size) {
					return size.type == type;
				}
			);
			if (existing == pool_sizes.end()) {
				pool_sizes.emplace_back(type, metadata.count);
			}
			else {
				existing->descriptorCount += metadata.count;
			}
		}

		auto const& device = native->layout.getDestructorType();
		auto raw_layout = *native->descriptor_set_layouts[space];
		static std::mutex s_pages_mutex;
		std::shared_ptr<vulkan::DescriptorPoolPage> page;
		{
			std::unique_lock lock(s_pages_mutex);
			std::erase_if(native->descriptor_pages, [](auto const& weak) {
				return weak.expired();
			}
			);
			for (auto const& weak : std::views::reverse(native->descriptor_pages)) {
				auto candidate = weak.lock();
				if (candidate && candidate->space == space) {
					page = std::move(candidate);
					break;
				}
			}
		}
		auto AllocateSet = [&](auto const& candidate) -> vk::DescriptorSet {
			std::unique_lock lock(candidate->mutex);
			if (candidate->used == candidate->capacity) {
				return {};
			}
			try {
				auto sets = device->allocateDescriptorSets(
					vk::DescriptorSetAllocateInfo(*candidate->impl, 1u, &raw_layout),
					*native->dispatcher
				);
				++candidate->used;
				return sets.front();
			} catch (vk::OutOfPoolMemoryError const&) {
				return {};
			} catch (vk::FragmentedPoolError const&) {
				return {};
			}
		};
		auto set = page ? AllocateSet(page) : vk::DescriptorSet{};
		if (!set) {
			/** @brief Grow pages with observed demand; pressure reduces speculative capacity.
			 * Empty pages have no strong cache owner and are destroyed automatically.
			 */
			auto maximum = (std::numeric_limits<std::uint32_t>::max)();
			for (auto const& size : pool_sizes) {
				if (size.descriptorCount != 0u) {
					maximum = (std::min)(maximum,
						(std::numeric_limits<std::uint32_t>::max)() / size.descriptorCount);
				}
			}
			auto demand = page ? static_cast<std::size_t>(page->capacity) * 2u : 1u;
			auto capacity = static_cast<std::uint32_t>((std::max)(
				std::size_t{1u},
				(std::min)(static_cast<std::size_t>(maximum), details::IdleRetentionLimit(demand))
			));
			std::ranges::for_each(pool_sizes, [capacity](auto& size) {
				size.descriptorCount *= capacity;
			}
			);
			vk::SharedDescriptorPool pool(
				device->createDescriptorPool(
					{vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, capacity, pool_sizes},
					nullptr, *native->dispatcher
				),
				device,
				{nullptr, *native->dispatcher}
			);
			/// @brief Initialize the aggregate in shared storage without moving its mutex.
			page = std::make_shared<vulkan::DescriptorPoolPage>(
				device, native->dispatcher, std::move(pool), space, capacity
			);
			set = AllocateSet(page);
			if (!set) {
				throw std::runtime_error("A new Vulkan descriptor page cannot allocate a set");
			}
			std::unique_lock lock(s_pages_mutex);
			native->descriptor_pages.emplace_back(page);
		}
		vulkan::PipelineResourceGroup managed(space, page, set, native->layout, {});

		std::vector<vk::DescriptorBufferInfo> buffer_infos;
		std::vector<vk::DescriptorImageInfo> image_infos;
		std::vector<vk::WriteDescriptorSet> writes;
		std::vector<vk::AccelerationStructureKHR> structures;
		std::vector<vk::WriteDescriptorSetAccelerationStructureKHR> structure_infos;
		buffer_infos.reserve(bindings.size());
		image_infos.reserve(bindings.size());
		writes.reserve(bindings.size());
		structures.reserve(bindings.size());
		structure_infos.reserve(bindings.size());
		for (auto const& binding : bindings) {
			auto metadata = FindMetadata(binding.slot);
			auto type = DescriptorType(metadata->flags);
			vk::WriteDescriptorSet write;
			write.dstSet = set;
			write.dstBinding = binding.slot;
			write.dstArrayElement = binding.array_element;
			write.descriptorCount = 1u;
			write.descriptorType = type;
			if (auto structure = binding.value.BoundAccelerationStructure()) {
				auto const& resource = NativeResource(structure);
				if (!resource.acceleration ||
				    resource.acceleration->type != vk::AccelerationStructureTypeKHR::eTopLevel ||
				    resource.allocation.GetLogicalDevice().get() != device.get()) {
					throw std::invalid_argument("Vulkan shader bindings require a TLAS from the same device");
				}
				structures.push_back(resource.acceleration->structure.get());
				auto& info = structure_infos.emplace_back();
				info.accelerationStructureCount = 1u;
				info.pAccelerationStructures = &structures.back();
				write.pNext = &info;
			} else if (auto buffer = binding.value.Buffer()) {
				auto const& resource = NativeResource(buffer);
				if (resource.allocation.GetLogicalDevice().get() != device.get()) {
					throw std::invalid_argument("The Vulkan resource belongs to another logical device");
				}
				auto range = binding.value.Size() == pipeline::PipelineWholeBuffer ? vk::WholeSize : binding.value.Size();
				buffer_infos.emplace_back(
					vk::Buffer(resource.allocation.GetBuffer()),
					binding.value.Offset(),
					range
				);
				write.pBufferInfo = &buffer_infos.back();
			}
			else if (auto view = binding.value.BoundView()) {
				auto const& native_view = NativeView(view);
				auto image_view = std::get_if<vk::SharedImageView>(&native_view.impl);
				if (!image_view) {
					throw std::invalid_argument(
						"A Vulkan image binding requires an image view"
					);
				}
				if (image_view->getDestructorType().get() != device.get()) {
					throw std::invalid_argument("The Vulkan view belongs to another logical device");
				}
				managed.m_image_views.push_back(*image_view);
				auto layout = type == vk::DescriptorType::eStorageImage	? vk::ImageLayout::eGeneral	: vk::ImageLayout::eShaderReadOnlyOptimal;
				vk::Sampler sampler;
				if (auto bound_sampler = binding.value.BoundSampler()) {
					auto const& native_sampler = NativeSampler(bound_sampler);
					if (native_sampler.impl.getDestructorType().get() != device.get()) {
						throw std::invalid_argument("The Vulkan sampler belongs to another logical device");
					}
					sampler = *native_sampler.impl;
					managed.m_samplers.push_back(native_sampler.impl);
				}
				image_infos.emplace_back(
					sampler,
					**image_view,
					layout
				);
				write.pImageInfo = &image_infos.back();
			}
			else if (auto sampler = binding.value.BoundSampler()) {
				auto const& native_sampler = NativeSampler(sampler);
				if (native_sampler.impl.getDestructorType().get() != device.get()) {
					throw std::invalid_argument("The Vulkan sampler belongs to another logical device");
				}
				image_infos.emplace_back(
					*native_sampler.impl,
					vk::ImageView{},
					vk::ImageLayout::eUndefined
				);
				managed.m_samplers.push_back(native_sampler.impl);
				write.pImageInfo = &image_infos.back();
			}
			else {
				throw std::invalid_argument("Unsupported Vulkan pipeline binding value");
			}
			writes.emplace_back(write);
		}
		device->updateDescriptorSets(
			writes,
			std::array<vk::CopyDescriptorSet, 0u>{},
			*native->dispatcher
		);
		auto dynamic_bindings = bindings |
			std::views::filter(
				[](auto const& binding) {
					return binding.value.Buffer() != nullptr;
				}
			) |
			std::ranges::to<std::vector>();
		std::ranges::sort(
			dynamic_bindings,
			{},
			[](auto const& binding) {
				return std::pair(binding.slot, binding.array_element);
			}
		);
		std::vector<vulkan::PipelineResourceGroup::DynamicBuffer> dynamic_buffers;
		dynamic_buffers.reserve(dynamic_bindings.size());
		std::ranges::transform(
			dynamic_bindings,
			std::back_inserter(dynamic_buffers),
			[](auto const& binding) {
				auto capacity = binding.value.Buffer()->GetBufferSize();
				auto offset = binding.value.Offset();
				if (offset > capacity) {
					throw std::out_of_range(
						"The Vulkan buffer binding offset exceeds the buffer"
					);
				}
				auto size = binding.value.Size() == pipeline::PipelineWholeBuffer
					? capacity - offset
					: binding.value.Size();
				if (size > capacity - offset) {
					throw std::out_of_range(
						"The Vulkan buffer binding range exceeds the buffer"
					);
				}
				return vulkan::PipelineResourceGroup::DynamicBuffer{
					.maximum_offset = capacity - offset - size
				};
			}
		);
		managed.m_dynamic_buffers = std::move(dynamic_buffers);
		return MakePipelineResourceGroup(std::move(managed));

	}

	template <>
	struct PipelineBindings<vulkan::Pipeline> {
		vulkan::Pipeline* native;

		std::vector<pipeline::BindingMetadata> operator()() const {
			return native->bindings;
		}
	};

} // namespace fyuu_rhi
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
