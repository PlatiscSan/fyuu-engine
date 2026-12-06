module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <algorithm>
#include <iterator>

#include <cstdint>

#include <variant>

#include <ranges>
#include <span>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__)
#include <glad/glad.h>
#endif // !defined(__APPLE__)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_pipeline;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :opengl_data;
import :pipeline;
import :pipeline_dispatch;
import :memory_pressure;
import :pipeline_resource_group_factory;
import :resource_factory;
import :sampler_factory;
import :view_factory;

namespace fyuu_rhi {

	/** @brief Validates reflected bindings and creates an immutable opengl resource group. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    opengl::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	) {
		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeResource = [](Resource const* resource) -> opengl::Resource const& {
			if (!resource || !resource->m_impl) {
				throw std::invalid_argument("An OpenGL buffer binding is empty");
			}
			auto result = std::get_if<opengl::Resource>(
				&resource->m_impl->native
			);
			if (!result) {
				throw std::invalid_argument(
					"An OpenGL pipeline cannot bind a foreign resource"
				);
			}
			return *result;
		};

		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeView = [](View const* view) -> opengl::View const& {
			if (!view || !view->m_impl) {
				throw std::invalid_argument("An OpenGL view binding is empty");
			}
			auto result = std::get_if<opengl::View>(&view->m_impl->native);
			if (!result) {
				throw std::invalid_argument(
					"An OpenGL pipeline cannot bind a foreign view"
				);
			}
			return *result;
		};

		/** @brief Validates and borrows a native binding only within this descriptor creation. */
		auto NativeSampler = [](Sampler const* sampler) -> opengl::Sampler const& {
			if (!sampler || !sampler->m_impl) {
				throw std::invalid_argument("An OpenGL sampler binding is empty");
			}
			auto result = std::get_if<opengl::Sampler>(&sampler->m_impl->native);
			if (!result) {
				throw std::invalid_argument(
					"An OpenGL pipeline cannot bind a foreign sampler"
				);
			}
			return *result;
		};

		auto metadata = native->bindings |
			std::views::filter(
				[space](auto const& binding) {
					return binding.space == space;
				}
			);
		if (std::ranges::empty(metadata)) {
			throw std::out_of_range(
				"The OpenGL pipeline has no requested resource space"
			);
		}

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
						"The OpenGL pipeline space has no requested slot"
					);
				}
				if (binding.array_element >= declaration->count) {
					throw std::out_of_range(
						"The OpenGL pipeline binding array element exceeds its declared count"
					);
				}
				auto duplicate_count = std::ranges::count_if(
					bindings,
					[&binding](auto const& candidate) {
						return candidate.slot == binding.slot &&
							candidate.array_element == binding.array_element;
					}
				);
				if (duplicate_count != 1) {
					throw std::invalid_argument(
						"An OpenGL pipeline binding is specified more than once"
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
						"The OpenGL pipeline binding value does not match its declaration"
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
				"An OpenGL resource group requires every descriptor array element"
			);
		}

		std::vector<opengl::PipelineResourceGroup::Binding> native_bindings;
		native_bindings.reserve(bindings.size());
		std::ranges::transform(
			bindings,
			std::back_inserter(native_bindings),
			[&NativeResource, &NativeView, &NativeSampler](auto const& binding) {
				opengl::PipelineResourceGroup::Binding result{
					.slot = binding.slot,
					.array_element = binding.array_element,
					.buffer = {},
					.buffer_offset = 0u,
					.buffer_size = pipeline::PipelineWholeBuffer,
					.buffer_capacity = 0u,
					.dynamic_buffer = false,
					.view = {},
					.view_target = 0u,
					.view_format = 0u,
					.sampler = {}
				};
				if (auto resource = binding.value.Buffer()) {
					auto const& native_resource = NativeResource(resource);
					if (native_resource.type != opengl::ResourceType::Buffer) {
						throw std::invalid_argument(
							"An OpenGL buffer binding requires a buffer resource"
						);
					}
					result.buffer = native_resource.impl;
					result.buffer_offset = binding.value.Offset();
					result.buffer_capacity = resource->GetBufferSize();
					if (result.buffer_offset > result.buffer_capacity) {
						throw std::out_of_range(
							"The OpenGL buffer binding offset exceeds the buffer"
						);
					}
					result.buffer_size = binding.value.Size() ==
						pipeline::PipelineWholeBuffer
						? result.buffer_capacity - result.buffer_offset
						: binding.value.Size();
					if (result.buffer_size > result.buffer_capacity - result.buffer_offset) {
						throw std::out_of_range(
							"The OpenGL buffer binding range exceeds the buffer"
						);
					}
					result.dynamic_buffer = true;
				}
				else if (auto view = binding.value.BoundView()) {
					auto const& native_view = NativeView(view);
					result.view = native_view.impl;
					result.view_target = native_view.target;
					result.view_format = native_view.format;
					if (auto sampler = binding.value.BoundSampler()) {
						result.sampler = NativeSampler(sampler).impl;
					}
				}
				else if (auto sampler = binding.value.BoundSampler()) {
					result.sampler = NativeSampler(sampler).impl;
				}
				else {
					throw std::invalid_argument(
						"Unsupported OpenGL pipeline binding value"
					);
				}
				return result;
			}
		);
		/// Bindings keep their logical slots: the scheduler resolves the GL
		/// binding unit from the pipeline's (space, slot) -> unit table, so a
		/// combined image sampler's unit is shared by both of its halves there.
		std::ranges::sort(
			native_bindings,
			{},
			[](auto const& binding) {
				return std::pair(binding.slot, binding.array_element);
			}
		);

		return MakePipelineResourceGroup(
			opengl::PipelineResourceGroup{
				.space = space,
				.bindings = std::move(native_bindings)
			}
		);

	}

	template <>
	struct PipelineBindings<opengl::Pipeline> {
		opengl::Pipeline* native;

		std::vector<pipeline::BindingMetadata> operator()() const {
			return native->bindings;
		}
	};

} // namespace fyuu_rhi
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
