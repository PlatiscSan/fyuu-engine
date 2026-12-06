module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

#include <algorithm>
#include <iterator>

#include <cstdint>

#include <mutex>

#include <optional>
#include <variant>

#include <ranges>
#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_pipeline;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :pipeline;
import :pipeline_dispatch;
import :memory_pressure;
import :pipeline_resource_group_factory;
import :resource_factory;
import :sampler_factory;
import :view_factory;
import :webgpu_data;

namespace fyuu_rhi {

	/** @brief Validates reflected bindings and creates an immutable webgpu resource group. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    webgpu::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	) {
		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeResource = [](Resource const* resource) -> webgpu::Resource const& {
			if (!resource || !resource->m_impl) {
				throw std::invalid_argument("A WebGPU buffer binding is empty");
			}
			auto result = std::get_if<webgpu::Resource>(
				&resource->m_impl->native
			);
			if (!result) {
				throw std::invalid_argument(
					"A WebGPU pipeline cannot bind a foreign resource"
				);
			}
			return *result;
		};

		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeView = [](View const* view) -> webgpu::View const& {
			if (!view || !view->m_impl) {
				throw std::invalid_argument("A WebGPU view binding is empty");
			}
			auto result = std::get_if<webgpu::View>(&view->m_impl->native);
			if (!result) {
				throw std::invalid_argument(
					"A WebGPU pipeline cannot bind a foreign view"
				);
			}
			return *result;
		};

		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeSampler = [](Sampler const* sampler) -> webgpu::Sampler const& {
			if (!sampler || !sampler->m_impl) {
				throw std::invalid_argument("A WebGPU sampler binding is empty");
			}
			auto result = std::get_if<webgpu::Sampler>(&sampler->m_impl->native);
			if (!result) {
				throw std::invalid_argument(
					"A WebGPU pipeline cannot bind a foreign sampler"
				);
			}
			return *result;
		};

		if (space >= native->bind_group_layouts.size()) {
			throw std::out_of_range(
				"The WebGPU pipeline has no requested resource space"
			);
		}

		auto metadata = native->bindings |
			std::views::filter(
				[space](auto const& binding) {
					return binding.space == space;
				}
			);
		std::ranges::for_each(
			bindings,
			[&](auto const& binding) {
				auto declaration = std::ranges::find_if(
					metadata,
					[&binding](auto const& candidate) {
						return candidate.slot == binding.slot;
					}
				);
				if (declaration == std::ranges::end(metadata)) {
					throw std::invalid_argument(
						"The WebGPU pipeline space has no requested slot"
					);
				}
				if (declaration->count != 1u || binding.array_element != 0u) {
					throw std::invalid_argument(
						"WebGPU binding arrays are not implemented"
					);
				}
				auto duplicate_count = std::ranges::count_if(
					bindings,
					[&binding](auto const& candidate) {
						return candidate.slot == binding.slot;
					}
				);
				if (duplicate_count != 1) {
					throw std::invalid_argument(
						"A WebGPU pipeline binding is specified more than once"
					);
				}

				using Bits = ResourceFlagBits;
				bool expects_buffer =
					declaration->flags.Contains(Bits::UniformBuffer) ||
					declaration->flags.Contains(Bits::StorageBuffer);
				/// @brief StorageBinding describes access, not a texture shape, for storage buffers.
				bool expects_view = !expects_buffer && (
					declaration->flags.Contains(Bits::UniformTexelBuffer) ||
					declaration->flags.Contains(Bits::StorageTexelBuffer) ||
					declaration->flags.Contains(Bits::TextureBinding) ||
					declaration->flags.Contains(Bits::StorageBinding)
				);
				bool expects_sampler = declaration->flags.Contains(
					Bits::SamplerBinding
				);
				bool has_buffer = binding.value.Buffer() != nullptr;
				bool has_view = binding.value.BoundView() != nullptr;
				bool has_sampler = binding.value.BoundSampler() != nullptr;
				if (
					expects_buffer != has_buffer ||
					expects_view != has_view ||
					expects_sampler != has_sampler
				) {
					throw std::invalid_argument(
						"The WebGPU pipeline binding value does not match its declaration"
					);
				}
			}
		);

		if (!std::ranges::all_of(
			metadata,
			[bindings](auto const& declaration) {
				return std::ranges::count_if(
					bindings,
					[&declaration](auto const& binding) {
						return binding.slot == declaration.slot;
					}
				) == declaration.count;
			}
		)) {
			throw std::invalid_argument(
				"A WebGPU resource group requires every declared binding"
			);
		}

		std::vector<wgpu::BindGroupEntry> entries;
		std::vector<webgpu::PipelineResourceGroup::DynamicBuffer> dynamic_buffers;
		entries.reserve(bindings.size() * 2u);
		auto IsActive = [native, space](std::uint32_t slot) {
			return std::ranges::contains(native->active_bindings, std::pair{space, slot});
		};
		std::ranges::for_each(
			bindings,
			[&](auto const& binding) {
				auto declaration = std::ranges::find_if(
					metadata,
					[&binding](auto const& candidate) {
						return candidate.slot == binding.slot;
					}
				);
				wgpu::BindGroupEntry entry{
					.binding = binding.slot
				};
				if (auto buffer = binding.value.Buffer()) {
					auto const& resource = NativeResource(buffer);
					auto native_buffer = std::get_if<wgpu::Buffer>(&resource.impl);
					if (!native_buffer) {
						throw std::invalid_argument(
							"A WebGPU buffer binding requires a buffer resource"
						);
					}
					entry.buffer = *native_buffer;
					entry.offset = binding.value.Offset();
					entry.size = binding.value.Size();
					if (entry.size == pipeline::PipelineWholeBuffer) {
						entry.size = wgpu::kWholeSize;
					}
					auto capacity = native_buffer->GetSize();
					if (entry.offset > capacity) {
						throw std::out_of_range(
							"The WebGPU buffer binding offset exceeds the buffer"
						);
					}
					auto size = entry.size == wgpu::kWholeSize
						? capacity - entry.offset
						: entry.size;
					if (
						size > capacity - entry.offset
					) {
						throw std::out_of_range(
							"The WebGPU buffer binding range exceeds the buffer"
						);
					}
					dynamic_buffers.emplace_back(
						webgpu::PipelineResourceGroup::DynamicBuffer{
							.entry = IsActive(binding.slot) ? std::optional{entries.size()} : std::nullopt,
							.slot = binding.slot,
							.base_offset = entry.offset,
							.size = size,
							.capacity = capacity
						}
					);
				}
				else if (auto view = binding.value.BoundView()) {
					auto const& native_view = NativeView(view);
					if (auto texture_view = std::get_if<wgpu::TextureView>(&native_view.impl)) {
						entry.textureView = *texture_view;
					}
					else if (auto buffer_view = std::get_if<webgpu::View::Buffer>(
						&native_view.impl
					)) {
						entry.buffer = buffer_view->impl;
						entry.offset = buffer_view->offset;
						entry.size = buffer_view->size;
					}
					else {
						throw std::invalid_argument(
							"A WebGPU resource binding has an empty view"
						);
					}
					if (IsActive(binding.slot)) {
						entries.emplace_back(std::move(entry));
					}
					if (binding.value.BoundSampler()) {
						/// WGSL has no combined sampler, so Slang emits the pair as a texture at
						/// one binding and a sampler at another, and the layout Dawn derives from
						/// that same source is the authority the entry has to match. Slang's WGSL
						/// layout reports the logical index for both halves - the texture's - so
						/// the reflection only names a usable binding when it differs from it.
						/// Otherwise the pairing the WGSL backend emits applies: a Sampler2D at
						/// register(t1, space1) becomes @binding(1) texture_2d plus @binding(2)
						/// sampler, which is the shape verified against the generated source.
						auto sampler_binding = declaration->sampler_slot;
						if (sampler_binding == declaration->slot) {
							sampler_binding = declaration->slot + 1u;
						}
						if (IsActive(sampler_binding)) {
							entries.emplace_back(
								wgpu::BindGroupEntry{
									.binding = sampler_binding,
									.sampler = NativeSampler(binding.value.BoundSampler()).impl
								}
							);
						}
					}
					return;
				}
				else if (auto sampler = binding.value.BoundSampler()) {
					entry.sampler = NativeSampler(sampler).impl;
				}
				else {
					throw std::invalid_argument(
						"Unsupported WebGPU pipeline binding value"
					);
				}
				if (IsActive(binding.slot)) {
					entries.emplace_back(std::move(entry));
				}
			}
		);
		std::ranges::sort(
			dynamic_buffers,
			{},
			[](auto const& binding) {
				return binding.slot;
			}
		);

		wgpu::BindGroupDescriptor descriptor{
			.layout = native->bind_group_layouts[space],
			.entryCount = entries.size(),
			.entries = entries.data()
		};
		wgpu::BindGroup impl;
		if (!entries.empty()) {
			auto api_lock = native->errors->LockApi();
			impl = native->device.CreateBindGroup(&descriptor);
		}
		return MakePipelineResourceGroup(
			webgpu::PipelineResourceGroup{
				.space = space,
				.errors = native->errors,
				.device = native->device,
				.layout = native->bind_group_layouts[space],
				.entries = std::move(entries),
				.dynamic_buffers = std::move(dynamic_buffers),
				.impl = std::move(impl)
			}
		);

	}

	template <>
	struct PipelineBindings<webgpu::Pipeline> {
		webgpu::Pipeline* native;

		std::vector<pipeline::BindingMetadata> operator()() const {
			return native->bindings;
		}
	};

} // namespace fyuu_rhi
