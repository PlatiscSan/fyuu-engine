module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

#include <algorithm>
#include <functional>
#include <iterator>

#include <string>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <chrono>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <optional>
#include <variant>

#include <concepts>
#include <ranges>
#include <span>

#include <format>

#include <stop_token>
#elif defined(__linux__) && defined(__clang__)
#include <functional>

#include <variant>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <Windows.h>
#elif defined(__ANDROID__)
#include <android/native_window.h>
#endif // defined(_WIN32)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_command_scheduler;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :command_scheduler_dispatch;
import :memory_pressure;
import :command_scheduler_factory;
import :completion_token_factory;
import :execution;
import :logical_device_dispatch;
import :pipeline;
import :pipeline_factory;
import :pipeline_resource_group_factory;
import :resource_factory;
import :sampler_factory;
import :view_factory;
import :webgpu_data;
import :webgpu_bc;
import :webgpu_utility;

namespace {

	using namespace fyuu_rhi;
	using namespace fyuu_rhi::execution;

	wgpu::LoadOp NativeLoadOp(LoadOperation operation) noexcept {
		switch (operation) {
			case LoadOperation::Load:
				return wgpu::LoadOp::Load;
			case LoadOperation::Clear:
				return wgpu::LoadOp::Clear;
			case LoadOperation::Discard:
				return wgpu::LoadOp::Clear;
			default:
				return wgpu::LoadOp::Load;
		}
	}

	wgpu::StoreOp NativeStoreOp(StoreOperation operation) noexcept {
		switch (operation) {
			case StoreOperation::Store:
				return wgpu::StoreOp::Store;
			case StoreOperation::Discard:
				return wgpu::StoreOp::Discard;
			default:
				return wgpu::StoreOp::Store;
		}
	}

	wgpu::IndexFormat NativeIndexFormat(IndexType type) noexcept {
		if (type == IndexType::Uint16) {
			return wgpu::IndexFormat::Uint16;
		}
		return wgpu::IndexFormat::Uint32;
	}

	/** @brief Removes only the sRGB interpretation while preserving texel layout. */
	wgpu::TextureFormat PresentationCopyFormat(wgpu::TextureFormat format) noexcept {
		if (format == wgpu::TextureFormat::RGBA8UnormSrgb) {
			return wgpu::TextureFormat::RGBA8Unorm;
		}
		if (format == wgpu::TextureFormat::BGRA8UnormSrgb) {
			return wgpu::TextureFormat::BGRA8Unorm;
		}
		return format;
	}

	/** @brief Converts channel layout through linear views without decoding or encoding sRGB. */
	wgpu::RenderPipeline CreatePresentationConversionPipeline(
	    wgpu::Device const& device,
	    wgpu::TextureFormat format
	) {
		constexpr char Code[] = R"(
@group(0) @binding(0) var source: texture_2d<f32>;
@vertex fn vs(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
    let positions = array<vec2f, 3>(vec2f(-1.0, -1.0), vec2f(3.0, -1.0), vec2f(-1.0, 3.0));
    return vec4f(positions[index], 0.0, 1.0);
}
@fragment fn fs(@builtin(position) position: vec4f) -> @location(0) vec4f {
    return textureLoad(source, vec2i(position.xy), 0);
}
)";
		wgpu::ShaderSourceWGSL source(wgpu::ShaderSourceWGSL::Init{nullptr, Code});
		wgpu::ShaderModuleDescriptor shader{.nextInChain = &source};
		auto module = device.CreateShaderModule(&shader);
		wgpu::ColorTargetState target{.format = format};
		wgpu::FragmentState
		    fragment{.module = module, .entryPoint = "fs", .targetCount = 1u, .targets = &target};
		wgpu::RenderPipelineDescriptor descriptor{
		    .vertex = {.module = module, .entryPoint = "vs"},
		    .fragment = &fragment
		};
		return device.CreateRenderPipeline(&descriptor);
	}

	wgpu::Surface CreateSurface(wgpu::Instance const& instance, PlatformHandle const& handle) {
#if defined(__EMSCRIPTEN__)
		if (handle.empty() || handle.find('\0') != std::string::npos) {
			throw std::invalid_argument(
			    "A browser presentation target requires a nonempty Canvas selector without "
			    "embedded nulls"
			);
		}
		wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector source;
		source.selector = handle.c_str();
		wgpu::SurfaceDescriptor descriptor{.nextInChain = &source};
		return instance.CreateSurface(&descriptor);
#elif defined(_WIN32)
		wgpu::SurfaceSourceWindowsHWND source{};
		source.hinstance = GetModuleHandle(nullptr);
		source.hwnd = handle;
		wgpu::SurfaceDescriptor descriptor{};
		descriptor.nextInChain = &source;
		return instance.CreateSurface(&descriptor);
#elif defined(__ANDROID__)
		wgpu::SurfaceDescriptorFromAndroidNativeWindow source{};
		source.window = handle;
		wgpu::SurfaceDescriptor descriptor{};
		descriptor.nextInChain = &source;
		return instance.CreateSurface(&descriptor);
#elif defined(__linux__)
		return std::visit(
		    [&instance](auto const& native) -> wgpu::Surface {
			    using Native = std::remove_cvref_t<decltype(native)>;
			    if constexpr (std::same_as<Native, X11PlatformHandle>) {
				    wgpu::SurfaceDescriptorFromXlibWindow source{};
				    source.display = native.display;
				    source.window = native.window;
				    wgpu::SurfaceDescriptor descriptor{};
				    descriptor.nextInChain = &source;
				    return instance.CreateSurface(&descriptor);
			    } else if constexpr (std::same_as<Native, WaylandPlatformHandle>) {
				    wgpu::SurfaceDescriptorFromWaylandSurface source{};
				    source.display = native.display;
				    source.surface = native.surface;
				    wgpu::SurfaceDescriptor descriptor{};
				    descriptor.nextInChain = &source;
				    return instance.CreateSurface(&descriptor);
			    } else {
				    throw std::invalid_argument("A DRM CRTC presentation target requires an EGL device");
			    }
		    },
		    handle
		);
#endif // defined(_WIN32)
	}

} // namespace

namespace fyuu_rhi::webgpu {

	/// Acquired presentation state prepared in phase 1; consumed in order by
	/// Present commands during encoding.
	struct PresentationWork {
		std::size_t source;
		wgpu::Surface surface;
		wgpu::Texture current_texture;
		wgpu::Texture conversion_texture;
		wgpu::RenderPipeline conversion_pipeline;
	};

	/// Encodes a batch's commands into a WebGPU command encoder. WebGPU
	/// auto-synchronizes, so the plan's barrier/access machinery is ignored.
	struct Replayer {
		std::span<std::reference_wrapper<webgpu::Resource const> const> resources;
		/** @brief Borrows immutable RHI metadata for attachment aspect validation.
		 * @note Recording finishes before ExecuteCommands returns, so no copied
		 * flags array is needed. Native resources remain retained by the bindings.
		 */
		std::span<fyuu_rhi::Resource const> bound_resources;
		std::span<std::reference_wrapper<webgpu::View const> const> views;
		std::span<std::reference_wrapper<webgpu::Pipeline const> const> pipelines;
		std::span<std::reference_wrapper<webgpu::PipelineResourceGroup const> const> groups;
		std::vector<PresentationWork> const& presentations;
		std::size_t presentation_cursor = 0u;

		wgpu::Instance instance;
		wgpu::Device device;
		wgpu::CommandEncoder encoder;
		webgpu::CommandSchedulerContext* context;
		wgpu::RenderPassEncoder render_pass;
		wgpu::ComputePassEncoder compute_pass;
		wgpu::ComputePipeline compute_pipeline;
		// Applied state belongs to a native pass, never to the whole command graph.
		// Reset at pass boundaries so a newly created pass receives its first bind.
		wgpu::RenderPipeline applied_render_pipeline;
		wgpu::ComputePipeline applied_compute_pipeline;
		webgpu::Pipeline const* pipeline = nullptr;

		// WebGPU requires all graphics state to be set inside the render pass, but
		// the plan may record Bind*/Viewport/Scissor before BeginRendering (D3D12 and
		// Vulkan accept that). Defer such state and flush it into the pass on Begin.

		struct VertexBufferPending {
			std::uint32_t slot;
			wgpu::Buffer buffer;
			std::uint64_t offset;
		};
		struct IndexBufferPending {
			wgpu::Buffer buffer;
			wgpu::IndexFormat format;
			std::uint64_t offset;
		};
		struct ViewportPending {
			float x;
			float y;
			float width;
			float height;
			float min_depth;
			float max_depth;
		};
		struct ScissorPending {
			std::uint32_t x;
			std::uint32_t y;
			std::uint32_t width;
			std::uint32_t height;
		};
		struct BindGroupPending {
			std::uint32_t index;
			wgpu::BindGroup group;
		};
		/** @brief Inline cache for the four baseline WebGPU bind-group slots.
		 * Higher device-specific slots remain valid and simply bypass this cache.
		 * Handles are borrowed from bound objects retained for this recording;
		 * every native pass boundary clears the cache.
		 */
		std::array<decltype(wgpu::BindGroup{}.Get()), 4u> applied_bind_groups{};
		struct ConstantState {
			webgpu::Pipeline::ConstantRange const* range;
			std::vector<std::byte> data;
		};

		wgpu::RenderPipeline pending_pipeline;
		std::vector<VertexBufferPending> vertex_bindings;
		std::optional<IndexBufferPending> index_binding;
		std::optional<ViewportPending> pending_viewport;
		std::optional<ScissorPending> pending_scissor;
		std::vector<BindGroupPending> pending_bind_groups;
		std::vector<SetPipelineConstants const*> pending_constants;
		std::vector<ConstantState> constants;
		std::vector<wgpu::Buffer> constant_buffers;
		wgpu::Buffer constant_upload;
		std::byte* constant_upload_data = nullptr;
		std::uint64_t constant_upload_size = 0u;
		/// @brief Recording-local mapped pages; each draw receives its own immutable slice.
		std::byte* constant_page_data = nullptr;
		std::uint64_t constant_page_capacity = 0u;
		std::uint64_t constant_page_offset = 0u;
		std::uint64_t constant_alignment = 0u;
		std::uint64_t constant_max_buffer_size = 0u;
		std::vector<wgpu::BindGroup> constant_groups;
		std::vector<wgpu::BindGroup> dynamic_groups;
		/** @brief Reuse the last dynamic group only when its object and offsets match.
		 * Offset storage belongs to the immutable execution plan, which outlives
		 * recording. No resource identity or cache survives this replayer.
		 */
		webgpu::PipelineResourceGroup const* dynamic_group_source = nullptr;
		std::span<std::size_t const> dynamic_group_offsets;

		void ApplyBindGroup(std::uint32_t index, wgpu::BindGroup const& group) {
			if (index < applied_bind_groups.size() && applied_bind_groups[index] == group.Get()) {
				return;
			}
			if (render_pass) {
				render_pass.SetBindGroup(index, group);
			} else {
				compute_pass.SetBindGroup(index, group);
			}
			if (index < applied_bind_groups.size()) {
				applied_bind_groups[index] = group.Get();
			}
		}

		/** @brief Borrows a retained group instead of copying its native shared handle.
		 * @note Bound resources and recording-local dynamic groups outlive each
		 * immediate API call. Deferred pass bindings still retain their own handle.
		 */
		wgpu::BindGroup const& BindGroup(
		    webgpu::PipelineResourceGroup const& group,
		    std::span<std::size_t const> dynamic_offsets
		) {
			if (dynamic_offsets.empty()) {
				return group.impl;
			}
			if (dynamic_offsets.size() != group.dynamic_buffers.size()) {
				throw std::invalid_argument(
				    "WebGPU dynamic-offset count does not match the resource group"
				);
			}
			// Explicit zero offsets mean exactly the immutable base binding. Reuse
			// its native group instead of copying entries and allocating another one.
			if (std::ranges::all_of(dynamic_offsets, [](std::size_t offset) {
				    return offset == 0u;
			    })) {
				return group.impl;
			}
			if (dynamic_group_source == &group &&
			    std::ranges::equal(dynamic_group_offsets, dynamic_offsets)) {
				return dynamic_groups.back();
			}
			auto entries = group.entries;
			std::ranges::for_each(
			    std::views::iota(std::size_t{0u}, group.dynamic_buffers.size()),
			    [&](std::size_t index) {
				    auto const& binding = group.dynamic_buffers[index];
				    auto offset = dynamic_offsets[index];
				    if (offset > binding.capacity - binding.base_offset ||
					    binding.size > binding.capacity - binding.base_offset - offset) {
					    throw std::out_of_range(
					        "WebGPU dynamic buffer offset exceeds the bound buffer"
					    );
				    }
				    if (binding.entry) {
					    entries[*binding.entry].offset = binding.base_offset + offset;
					    entries[*binding.entry].size = binding.size;
				    }
			    }
			);
			if (entries.empty()) {
				return group.impl;
			}
			wgpu::BindGroupDescriptor descriptor{
			    .layout = group.layout,
			    .entryCount = entries.size(),
			    .entries = entries.data()
			};
			auto result = group.device.CreateBindGroup(&descriptor);
			dynamic_groups.emplace_back(std::move(result));
			dynamic_group_source = &group;
			dynamic_group_offsets = dynamic_offsets;
			return dynamic_groups.back();
		}

		webgpu::Pipeline::ConstantRange const& ConstantRange(
		    SetPipelineConstants const& value
		) const {
			if (!pipeline) {
				throw std::logic_error("WebGPU pipeline constants require a bound pipeline");
			}
			// Resolved against the pipeline bound earlier in this command list, not the one
			// bound at draw time: SetPipelineConstants must follow its BindPipeline.
			auto range =
			    std::ranges::find_if(pipeline->constant_ranges, [&value](auto const& candidate) {
				    return candidate.abi_slot == value.slot && candidate.abi_space == value.space;
			    });
			if (range == pipeline->constant_ranges.end()) {
				throw std::invalid_argument(
				    "WebGPU pipeline has no matching pipeline-constant range"
				);
			}
			if (value.offset > range->size || value.data.size() > range->size - value.offset) {
				throw std::out_of_range(
				    "WebGPU pipeline-constant write exceeds its reflected range"
				);
			}
			return *range;
		}

		/** @brief Resolves the device's alignment and checks a uniform snapshot's padded size. */
		std::uint64_t ConstantStride(std::size_t size) {
			if (constant_alignment == 0u) {
				wgpu::Limits limits;
				if (device.GetLimits(&limits) != wgpu::Status::Success) {
					throw std::runtime_error("Failed to query WebGPU constant-buffer limits");
				}
				constant_alignment = limits.minUniformBufferOffsetAlignment;
				constant_max_buffer_size = limits.maxBufferSize;
			}
			if (size > constant_max_buffer_size ||
			    constant_max_buffer_size - size < constant_alignment - 1u) {
				throw std::out_of_range("WebGPU constant snapshot exceeds the buffer limit");
			}
			return (size + constant_alignment - 1u) / constant_alignment * constant_alignment;
		}

		/** @brief Stores snapshots that cannot use the cached page in transient uniform pages. */
		std::uint64_t UploadConstants(std::span<std::byte const> data) {
			auto stride = ConstantStride(data.size());
			if (!constant_page_data || stride > constant_page_capacity - constant_page_offset) {
				auto growth = constant_page_capacity > constant_max_buffer_size / 2u ?
				    constant_max_buffer_size :
				    constant_page_capacity * 2u;
				auto capacity = (std::max)(stride, growth);
				wgpu::BufferDescriptor descriptor{
				    .usage = wgpu::BufferUsage::Uniform,
				    .size = capacity,
				    .mappedAtCreation = true
				};
				auto buffer = device.CreateBuffer(&descriptor);
				auto mapped = static_cast<std::byte*>(buffer.GetMappedRange());
				if (!mapped) {
					throw std::runtime_error("Failed to map the WebGPU constant page");
				}
				constant_buffers.emplace_back(std::move(buffer));
				constant_page_data = mapped;
				constant_page_capacity = capacity;
				constant_page_offset = 0u;
			}
			auto offset = constant_page_offset;
			std::ranges::copy(data, constant_page_data + offset);
			constant_page_offset += stride;
			return offset;
		}

		/** @brief Uses the shared page for single-range snapshots that fit this batch. */
		wgpu::BindGroup CachedConstants(
			webgpu::Pipeline::ConstantRange const& range, std::span<std::byte const> data
		) {
			auto stride = ConstantStride(data.size());
			constexpr auto capacity = webgpu::CommandSchedulerContext::s_constant_page_size;
			if (capacity > constant_max_buffer_size || stride > capacity - constant_upload_size) {
				return {};
			}
			if (!constant_upload) {
				wgpu::BufferDescriptor descriptor{
				    .usage = wgpu::BufferUsage::CopySrc,
				    .size = capacity,
				    .mappedAtCreation = true
				};
				constant_upload = device.CreateBuffer(&descriptor);
				constant_upload_data = static_cast<std::byte*>(constant_upload.GetMappedRange());
				if (!constant_upload_data) {
					throw std::runtime_error("Failed to map the WebGPU constant upload page");
				}
			}
			auto offset = constant_upload_size;
			std::ranges::copy(data, constant_upload_data + offset);
			constant_upload_size += stride;
			return context->ConstantGroup(pipeline->bind_group_layouts[pipeline->constant_group],
			    range.binding, offset, data.size());
		}

		/** @brief Unmaps transient pages and encodes the copy that must precede this batch. */
		wgpu::CommandBuffer FinishConstantUploads() {
			std::ranges::for_each(constant_buffers, [](auto const& buffer) {
				buffer.Unmap();
			});
			constant_page_data = nullptr;
			if (!constant_upload) {
				return {};
			}
			constant_upload.Unmap();
			auto upload_encoder = device.CreateCommandEncoder();
			upload_encoder.CopyBufferToBuffer(constant_upload, 0u, context->m_constant_page, 0u,
			    constant_upload_size);
			return upload_encoder.Finish();
		}

		void SetConstants(SetPipelineConstants const& value) {
			auto const& range = ConstantRange(value);
			if (!pipeline->native_immediates) {
				auto state = std::ranges::find_if(constants, [&range](auto const& candidate) {
					return candidate.range == &range;
				});
				if (state == constants.end()) {
					state = constants.emplace(
					    constants.end(),
					    ConstantState{&range, std::vector<std::byte>(range.size)}
					);
				}
				std::ranges::copy(value.data, state->data.begin() + value.offset);
				// Pass-encoder state can only be set on an open pass, so a write recorded
				// before BeginRendering is replayed by FlushRenderState once the pass exists.
				if (!render_pass && !compute_pass) {
					pending_constants.emplace_back(&value);
					return;
				}

				if (pipeline->constant_ranges.size() == 1u) {
					if (auto group = CachedConstants(range, state->data)) {
						ApplyBindGroup(pipeline->constant_group, group);
						return;
					}
				}

				std::vector<wgpu::BindGroupEntry> entries;
				entries.reserve(pipeline->constant_ranges.size());
				std::ranges::for_each(pipeline->constant_ranges, [&](auto const& constant_range) {
					auto source = std::ranges::find_if(constants, [&](auto const& candidate) {
						return candidate.range == &constant_range;
					});
					if (source == constants.end()) {
						source = constants.emplace(
						    constants.end(),
						    ConstantState{
						        &constant_range,
						        std::vector<std::byte>(constant_range.size)
						    }
						);
					}
					auto offset = UploadConstants(source->data);
					entries.emplace_back(
					    wgpu::BindGroupEntry{
					        .binding = constant_range.binding,
					        .buffer = constant_buffers.back(),
					        .offset = offset,
					        .size = constant_range.size
					    }
					);
				});
				wgpu::BindGroupDescriptor descriptor{
				    .layout = pipeline->bind_group_layouts[pipeline->constant_group],
				    .entryCount = entries.size(),
				    .entries = entries.data()
				};
				auto group = pipeline->device.CreateBindGroup(&descriptor);
				if (render_pass) {
					ApplyBindGroup(pipeline->constant_group, group);
				} else if (compute_pass) {
					ApplyBindGroup(pipeline->constant_group, group);
				}
				constant_groups.emplace_back(std::move(group));
				return;
			}
			if (render_pass) {
				render_pass.SetImmediates(
				    range.offset + value.offset,
				    value.data.data(),
				    value.data.size()
				);
				return;
			}
			if (compute_pass) {
				compute_pass.SetImmediates(
				    range.offset + value.offset,
				    value.data.data(),
				    value.data.size()
				);
				return;
			}
			pending_constants.emplace_back(&value);
		}

		void FlushRenderState() {
			if (pending_pipeline) {
				render_pass.SetPipeline(pending_pipeline);
				applied_render_pipeline = pending_pipeline;
				pending_pipeline = nullptr;
			}
			for (auto const& vertex : vertex_bindings) {
				render_pass.SetVertexBuffer(
				    vertex.slot,
				    vertex.buffer,
				    vertex.offset,
				    wgpu::kWholeSize
				);
			}
			// RHI buffer bindings survive EndRendering. Native WebGPU pass state
			// does not, so keep one logical binding per slot for the next pass.
			if (index_binding) {
				render_pass.SetIndexBuffer(
				    index_binding->buffer,
				    index_binding->format,
				    index_binding->offset,
				    wgpu::kWholeSize
				);
			}
			if (pending_viewport) {
				render_pass.SetViewport(
				    pending_viewport->x,
				    pending_viewport->y,
				    pending_viewport->width,
				    pending_viewport->height,
				    pending_viewport->min_depth,
				    pending_viewport->max_depth
				);
				pending_viewport.reset();
			}
			if (pending_scissor) {
				render_pass.SetScissorRect(
				    pending_scissor->x,
				    pending_scissor->y,
				    pending_scissor->width,
				    pending_scissor->height
				);
				pending_scissor.reset();
			}
			for (auto const& group : pending_bind_groups) {
				ApplyBindGroup(group.index, group.group);
			}
			pending_bind_groups.clear();
			std::ranges::for_each(pending_constants, [this](auto value) {
				SetConstants(*value);
			});
			pending_constants.clear();
		}

		/// Ends any active pass. Encoder-level commands (copies, presents) are
		/// invalid inside a pass.
		void EndPass() {
			applied_bind_groups.fill(nullptr);
			applied_render_pipeline = nullptr;
			applied_compute_pipeline = nullptr;
			if (render_pass) {
				render_pass.End();
				render_pass = nullptr;
			}
			if (compute_pass) {
				compute_pass.End();
				compute_pass = nullptr;
			}
		}

		wgpu::TextureView TextureViewAt(std::size_t index) const {
			// Backend::View is itself the variant.
			auto const* view = std::get_if<wgpu::TextureView>(&views[index].get().impl);
			if (!view) {
				throw std::invalid_argument("WebGPU command requires a texture view");
			}
			return *view;
		}

		/** @brief Borrows a texture retained by this execution's resource bindings. */
		wgpu::Texture const& TextureAt(std::size_t index) const {
			auto const* texture = std::get_if<wgpu::Texture>(&resources[index].get().impl);
			if (!texture) {
				throw std::invalid_argument("WebGPU command requires a texture resource");
			}
			return *texture;
		}

		/** @brief Borrows a buffer retained by this execution's resource bindings. */
		wgpu::Buffer const& BufferAt(std::size_t index) const {
			auto const* buffer = std::get_if<wgpu::Buffer>(&resources[index].get().impl);
			if (!buffer) {
				throw std::invalid_argument("WebGPU command requires a buffer resource");
			}
			return *buffer;
		}

		void operator()(BeginRendering const& value) {
			/// @brief Resolve texture defaults before native attachment load operations are selected.
			if (UsesDefaultClear(value)) {
				auto resolved = value;
				ResolveAttachmentClears(
				    resolved,
				    [this](std::size_t index) -> fyuu_rhi::TextureClearValue const& {
					    return resources[index].get().default_clear_value;
				    }
				);
				(*this)(resolved);
				return;
			}
			EndPass();
			std::vector<wgpu::RenderPassColorAttachment> colors;
			colors.reserve(value.colors.size());
			for (auto const& color : value.colors) {
				wgpu::RenderPassColorAttachment attachment;
				attachment.view = TextureViewAt(color.view);
				attachment.depthSlice = wgpu::kDepthSliceUndefined;
				attachment.loadOp = NativeLoadOp(color.load);
				attachment.storeOp = NativeStoreOp(color.store);
				if (color.load == LoadOperation::Clear) {
					attachment.clearValue = wgpu::Color{
					    color.clear.red,
					    color.clear.green,
					    color.clear.blue,
					    color.clear.alpha
					};
				}
				if (color.resolve_view) {
					attachment.resolveTarget = TextureViewAt(*color.resolve_view);
				}
				colors.emplace_back(attachment);
			}
			std::optional<wgpu::RenderPassDepthStencilAttachment> depth;
			if (value.depth_stencil) {
				auto const& attachment = *value.depth_stencil;
				wgpu::RenderPassDepthStencilAttachment ds;
				ds.view = TextureViewAt(attachment.view);
				ds.depthLoadOp = NativeLoadOp(attachment.depth_load);
				ds.depthStoreOp = NativeStoreOp(attachment.depth_store);
				// A depth-only attachment must leave the stencil operations at their undefined
				// default. Dawn rejects a stencil load/store pair on a texture with no stencil
				// aspect ("Both stencilLoadOp ... and stencilStoreOp ... must not be set if the
				// attachment ... has no stencil aspect"), and the RHI's Discard defaults map to
				// Clear/Discard, which is exactly the rejected combination.
				if (webgpu::HasStencilAspect(bound_resources[attachment.resource].GetFlags())) {
					ds.stencilLoadOp = NativeLoadOp(attachment.stencil_load);
					ds.stencilStoreOp = NativeStoreOp(attachment.stencil_store);
				}
				ds.depthClearValue = attachment.clear_depth;
				ds.stencilClearValue = attachment.clear_stencil;
				depth = ds;
			}
			wgpu::RenderPassDescriptor descriptor;
			descriptor.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
			descriptor.colorAttachments = colors.data();
			descriptor.depthStencilAttachment = depth ? &*depth : nullptr;
			render_pass = encoder.BeginRenderPass(&descriptor);
			render_pass.SetViewport(
			    static_cast<float>(value.area.x),
			    static_cast<float>(value.area.y),
			    static_cast<float>(value.area.width),
			    static_cast<float>(value.area.height),
			    0.0f,
			    1.0f
			);
			render_pass.SetScissorRect(
			    static_cast<std::uint32_t>(value.area.x),
			    static_cast<std::uint32_t>(value.area.y),
			    static_cast<std::uint32_t>(value.area.width),
			    static_cast<std::uint32_t>(value.area.height)
			);
			// Deferred Bind*/Viewport/Scissor state recorded before this pass now
			// takes effect; it overrides the area-derived viewport/scissor above.
			FlushRenderState();
		}

		void operator()(EndRendering const&) {
			if (!render_pass) {
				throw std::logic_error("WebGPU EndRendering without BeginRendering");
			}
			render_pass.End();
			render_pass = nullptr;
			applied_render_pipeline = nullptr;
			applied_bind_groups.fill(nullptr);
		}

		void operator()(BindPipeline const& value) {
			pipeline = &pipelines[value.pipeline].get();
			if (auto compute = std::get_if<wgpu::ComputePipeline>(&pipeline->impl)) {
				compute_pipeline = *compute;
				return;
			}
			auto render = std::get_if<wgpu::RenderPipeline>(&pipeline->impl);
			if (!render) {
				throw std::invalid_argument("WebGPU command uses an empty pipeline");
			}
			if (render_pass) {
				if (applied_render_pipeline.Get() != render->Get()) {
					render_pass.SetPipeline(*render);
					applied_render_pipeline = *render;
				}
			} else {
				pending_pipeline = *render;
			}
		}

		void operator()(BindResourceGroup const& value) {
			auto const& group = groups[value.group].get();
			if (group.space != value.space) {
				throw std::invalid_argument("WebGPU resource group space mismatch");
			}
			auto const& impl = BindGroup(group, value.additional_buffer_offsets);
			if (!impl) {
				return;
			}
			if (render_pass || compute_pass) {
				ApplyBindGroup(value.space, impl);
			} else {
				pending_bind_groups.push_back({value.space, impl});
			}
		}

		void operator()(SetPipelineConstants const& value) {
			SetConstants(value);
		}

		void operator()(BindVertexBuffer const& value) {
			auto const& buffer = BufferAt(value.resource);
			auto binding =
			    std::ranges::find(vertex_bindings, value.slot, &VertexBufferPending::slot);
			if (binding != vertex_bindings.end()) {
				if (binding->buffer.Get() == buffer.Get() && binding->offset == value.offset) {
					return;
				}
				*binding = {value.slot, buffer, value.offset};
			} else {
				vertex_bindings.push_back({value.slot, buffer, value.offset});
			}
			if (render_pass) {
				render_pass.SetVertexBuffer(value.slot, buffer, value.offset, wgpu::kWholeSize);
			}
		}

		void operator()(BindIndexBuffer const& value) {
			auto const& buffer = BufferAt(value.resource);
			auto format = NativeIndexFormat(value.type);
			if (index_binding && index_binding->buffer.Get() == buffer.Get() &&
			    index_binding->format == format && index_binding->offset == value.offset) {
				return;
			}
			index_binding = IndexBufferPending{buffer, format, value.offset};
			if (render_pass) {
				render_pass.SetIndexBuffer(buffer, format, value.offset, wgpu::kWholeSize);
			}
		}

		void operator()(Viewport const& value) {
			if (value.clip_space == ClipSpace::YDown) {
				throw std::invalid_argument("webgpu does not support the YDown clip-space convention");
			}
			if (render_pass) {
				render_pass.SetViewport(
				    value.x,
				    value.y,
				    value.width,
				    value.height,
				    value.minimum_depth,
				    value.maximum_depth
				);
			} else {
				pending_viewport = ViewportPending{
				    value.x,
				    value.y,
				    value.width,
				    value.height,
				    value.minimum_depth,
				    value.maximum_depth
				};
			}
		}

		void operator()(Scissor const& value) {
			if (render_pass) {
				render_pass.SetScissorRect(
				    static_cast<std::uint32_t>(value.x),
				    static_cast<std::uint32_t>(value.y),
				    static_cast<std::uint32_t>(value.width),
				    static_cast<std::uint32_t>(value.height)
				);
			} else {
				pending_scissor = ScissorPending{
				    static_cast<std::uint32_t>(value.x),
				    static_cast<std::uint32_t>(value.y),
				    static_cast<std::uint32_t>(value.width),
				    static_cast<std::uint32_t>(value.height)
				};
			}
		}

		void operator()(Draw const& value) {
			if (!render_pass) {
				throw std::logic_error("WebGPU draw requires an active render pass");
			}
			render_pass.Draw(
			    value.vertex_count,
			    value.instance_count,
			    value.first_vertex,
			    value.first_instance
			);
		}

		void operator()(DrawIndexed const& value) {
			if (!render_pass) {
				throw std::logic_error("WebGPU indexed draw requires an active render pass");
			}
			render_pass.DrawIndexed(
			    value.index_count,
			    value.instance_count,
			    value.first_index,
			    value.vertex_offset,
			    value.first_instance
			);
		}

		void operator()(DrawMeshTasks const&) {
			throw std::runtime_error("DrawMeshTasks is unsupported by the WebGPU backend");
		}

		void operator()(BuildAccelerationStructure const&) {
			throw std::runtime_error("Acceleration structures are unsupported by this backend");
		}

		void operator()(TraceRays const&) {
			throw std::runtime_error("TraceRays is unsupported by this backend");
		}

		void operator()(Dispatch const& value) {
			if (!compute_pass) {
				wgpu::ComputePassDescriptor descriptor;
				compute_pass = encoder.BeginComputePass(&descriptor);
				if (compute_pipeline) {
					compute_pass.SetPipeline(compute_pipeline);
					applied_compute_pipeline = compute_pipeline;
				}
				for (auto const& group : pending_bind_groups) {
					ApplyBindGroup(group.index, group.group);
				}
				pending_bind_groups.clear();
				std::ranges::for_each(pending_constants, [this](auto constant) {
					SetConstants(*constant);
				});
				pending_constants.clear();
			} else if (
			    compute_pipeline && applied_compute_pipeline.Get() != compute_pipeline.Get()
			) {
				compute_pass.SetPipeline(compute_pipeline);
				applied_compute_pipeline = compute_pipeline;
			}
			compute_pass.DispatchWorkgroups(
			    value.group_count_x,
			    value.group_count_y,
			    value.group_count_z
			);
		}

		void operator()(CopyBuffer const& value) {
			EndPass();
			encoder.CopyBufferToBuffer(
			    BufferAt(value.source),
			    value.source_offset,
			    BufferAt(value.destination),
			    value.destination_offset,
			    value.size
			);
		}

		void operator()(CopyBufferToTexture const& value) {
			EndPass();
			auto const& resource = resources[value.destination].get();
			if (resource.bc.blocks) {
				CopyBCBuffer(
				    encoder,
				    resource,
				    BufferAt(value.source),
				    value.source_layout,
				    value.destination_region,
				    true
				);
				DecodeBC(device, encoder, resource, value.destination_region.mip_level);
				return;
			}
			wgpu::TexelCopyBufferInfo source;
			source.buffer = BufferAt(value.source);
			source.layout.offset = value.source_layout.offset;
			source.layout.bytesPerRow = value.source_layout.bytes_per_row;
			source.layout.rowsPerImage = value.source_layout.rows_per_image;
			wgpu::TexelCopyTextureInfo destination;
			destination.texture = TextureAt(value.destination);
			destination.mipLevel = value.destination_region.mip_level;
			destination.origin = {
			    value.destination_region.offset_x,
			    value.destination_region.offset_y,
			    value.destination_region.offset_z
			};
			destination.aspect = wgpu::TextureAspect::All;
			wgpu::Extent3D extent{
			    value.destination_region.width,
			    value.destination_region.height,
			    value.destination_region.depth
			};
			encoder.CopyBufferToTexture(&source, &destination, &extent);
		}

		void operator()(CopyTextureToBuffer const& value) {
			EndPass();
			auto const& resource = resources[value.source].get();
			if (resource.bc.blocks) {
				CopyBCBuffer(
				    encoder,
				    resource,
				    BufferAt(value.destination),
				    value.destination_layout,
				    value.source_region,
				    false
				);
				return;
			}
			wgpu::TexelCopyTextureInfo source;
			source.texture = TextureAt(value.source);
			source.mipLevel = value.source_region.mip_level;
			source.origin = {
			    value.source_region.offset_x,
			    value.source_region.offset_y,
			    value.source_region.offset_z
			};
			source.aspect = wgpu::TextureAspect::All;
			wgpu::TexelCopyBufferInfo destination;
			destination.buffer = BufferAt(value.destination);
			destination.layout.offset = value.destination_layout.offset;
			destination.layout.bytesPerRow = value.destination_layout.bytes_per_row;
			destination.layout.rowsPerImage = value.destination_layout.rows_per_image;
			wgpu::Extent3D extent{
			    value.source_region.width,
			    value.source_region.height,
			    value.source_region.depth
			};
			encoder.CopyTextureToBuffer(&source, &destination, &extent);
		}

		void operator()(CopyTexture const& value) {
			EndPass();
			auto const& from = resources[value.source].get();
			auto const& to = resources[value.destination].get();
			if (from.bc.blocks || to.bc.blocks) {
				if (!from.bc.blocks || !to.bc.blocks ||
				    BCCopyFormat(from.bc.format) != BCCopyFormat(to.bc.format)) {
					throw std::invalid_argument(
					    "BC texture copies require matching compressed formats"
					);
				}
				auto bytes = BCBlockBytes(from.bc.format);
				auto const& texture = std::get<wgpu::Texture>(from.impl);
				if (value.source_region.mip_level >= texture.GetMipLevelCount()) {
					throw std::out_of_range("BC source mip exceeds texture");
				}
				auto layout = BCMipLayout(texture, bytes, value.source_region.mip_level);
				TextureDataLayout external{
				    layout.offset +
				        (static_cast<std::uint64_t>(value.source_region.base_array_layer) *
						     layout.rows +
						 value.source_region.offset_y / 4u) *
				            layout.pitch +
				        value.source_region.offset_x / 4u * bytes,
				    layout.pitch,
				    layout.rows
				};
				if (value.source_region.offset_x % 4u != 0u ||
				    value.source_region.offset_y % 4u != 0u || value.source_region.offset_z != 0u ||
				    value.source_region.depth != 1u ||
				    value.source_region.offset_x >= layout.width ||
				    value.source_region.offset_y >= layout.height ||
				    value.source_region.width > layout.width - value.source_region.offset_x ||
				    value.source_region.height > layout.height - value.source_region.offset_y ||
				    (value.source_region.width % 4u != 0u &&
				     value.source_region.offset_x + value.source_region.width != layout.width) ||
				    (value.source_region.height % 4u != 0u &&
				     value.source_region.offset_y + value.source_region.height != layout.height) ||
				    value.source_region.base_array_layer >= texture.GetDepthOrArrayLayers() ||
				    value.source_region.array_layer_count >
				        texture.GetDepthOrArrayLayers() - value.source_region.base_array_layer ||
				    value.source_region.width != value.destination_region.width ||
				    value.source_region.height != value.destination_region.height ||
				    value.source_region.array_layer_count !=
				        value.destination_region.array_layer_count) {
					throw std::invalid_argument("Invalid BC texture copy region");
				}
				CopyBCBuffer(encoder, to, from.bc.blocks, external, value.destination_region, true);
				DecodeBC(device, encoder, to, value.destination_region.mip_level);
				return;
			}
			wgpu::TexelCopyTextureInfo source;
			source.texture = TextureAt(value.source);
			source.mipLevel = value.source_region.mip_level;
			source.origin = {
			    value.source_region.offset_x,
			    value.source_region.offset_y,
			    value.source_region.offset_z
			};
			source.aspect = wgpu::TextureAspect::All;
			wgpu::TexelCopyTextureInfo destination;
			destination.texture = TextureAt(value.destination);
			destination.mipLevel = value.destination_region.mip_level;
			destination.origin = {
			    value.destination_region.offset_x,
			    value.destination_region.offset_y,
			    value.destination_region.offset_z
			};
			destination.aspect = wgpu::TextureAspect::All;
			wgpu::Extent3D extent{
			    value.source_region.width,
			    value.source_region.height,
			    value.source_region.depth
			};
			encoder.CopyTextureToTexture(&source, &destination, &extent);
		}

		void operator()(WriteBuffer const& value) {
			EndPass();
			auto const& buffer = BufferAt(value.resource);
			auto buffer_size = buffer.GetSize();
			if (value.offset > buffer_size || value.data.size() > buffer_size - value.offset) {
				throw std::out_of_range("WebGPU write exceeds the buffer size");
			}
			if (buffer.GetUsage() & wgpu::BufferUsage::MapWrite) {
				// This operator runs inside the parallel recording pass, so it must not
				// block: the serial pre-map pass has already mapped every buffer a
				// WriteBuffer targets and the unmapping pass releases them once every
				// batch has finished recording.
				if (buffer.GetMapState() != wgpu::BufferMapState::Mapped) {
					throw std::logic_error("WebGPU upload buffer was not mapped before recording");
				}
				auto destination = static_cast<std::byte*>(buffer.GetMappedRange());
				if (!destination) {
					throw std::runtime_error("WebGPU returned an empty mapped upload range");
				}
				std::ranges::copy(value.data, destination + value.offset);
				return;
			}
			encoder.WriteBuffer(
			    buffer,
			    value.offset,
			    reinterpret_cast<std::uint8_t const*>(value.data.data()),
			    value.data.size()
			);
		}

		void operator()(Present const& value) {
			EndPass();
			if (presentation_cursor >= presentations.size()) {
				throw std::logic_error("WebGPU presentation work was not prepared");
			}
			auto const& work = presentations[presentation_cursor++];
			if (work.source != value.source) {
				throw std::logic_error("WebGPU presentation work does not match its command");
			}
			auto const& source_texture = TextureAt(value.source);
			wgpu::TexelCopyTextureInfo source;
			source.texture = source_texture;
			source.mipLevel = 0u;
			source.origin = {};
			source.aspect = wgpu::TextureAspect::All;
			wgpu::TexelCopyTextureInfo destination;
			destination.texture = work.current_texture;
			destination.mipLevel = 0u;
			destination.origin = {};
			destination.aspect = wgpu::TextureAspect::All;
			wgpu::Extent3D extent{source_texture.GetWidth(), source_texture.GetHeight(), 1u};
			if (work.conversion_texture) {
				/** @brief Copy encoded bytes before sampling through an UNORM view. */
				auto intermediate = destination;
				intermediate.texture = work.conversion_texture;
				encoder.CopyTextureToTexture(&source, &intermediate, &extent);
				wgpu::BindGroupEntry entry{
				    .binding = 0u,
				    .textureView = work.conversion_texture.CreateView()
				};
				auto layout = work.conversion_pipeline.GetBindGroupLayout(0u);
				wgpu::BindGroupDescriptor group_descriptor{
				    .layout = layout,
				    .entryCount = 1u,
				    .entries = &entry
				};
				auto group = device.CreateBindGroup(&group_descriptor);
				wgpu::RenderPassColorAttachment attachment;
				attachment.view = work.current_texture.CreateView();
				attachment.loadOp = wgpu::LoadOp::Clear;
				attachment.storeOp = wgpu::StoreOp::Store;
				wgpu::RenderPassDescriptor pass_descriptor{
				    .colorAttachmentCount = 1u,
				    .colorAttachments = &attachment
				};
				auto pass = encoder.BeginRenderPass(&pass_descriptor);
				pass.SetPipeline(work.conversion_pipeline);
				pass.SetBindGroup(0u, group);
				pass.Draw(3u);
				pass.End();
				return;
			}
			encoder.CopyTextureToTexture(&source, &destination, &extent);
		}
	};

} // namespace fyuu_rhi::webgpu

namespace fyuu_rhi::webgpu {

	namespace {

		/// Publishes one completion under the state's own mutex and then notifies.
		///
		/// A waiting thread re-tests the flag while holding that same mutex, so storing it
		/// before the notify cannot be missed between that test and the wait. An already
		/// recorded error is kept, so a failure Dawn reported for the token is not replaced
		/// by the device-loss error published for the same token.
		void PublishCompletion(
		    std::shared_ptr<CompletionState> const& state,
		    std::exception_ptr error = {}
		) {
			{
				std::unique_lock lock(state->mutex);
				// Terminal publication is shared by spontaneous callbacks and the pump.
				// Never change a result the completion executor may already be reading.
				if (state->complete.load(std::memory_order_acquire)) {
					return;
				}
				if (error && !state->error) {
					state->error = std::move(error);
				}
				state->complete.store(true, std::memory_order_release);
			}
			state->condition.notify_all();
		}

	} // namespace

	void CommandSchedulerContext::Watch(
	    wgpu::Future future,
	    std::shared_ptr<CompletionState> const& state
	) {
#if !defined(__EMSCRIPTEN__)
		if (!state || future.id == 0u || state->complete.load(std::memory_order_acquire)) {
			return;
		}
		std::unique_lock lock(m_pump_mutex);
		if (m_pump_device_lost) {
			auto error = m_pump_device_lost_error;
			lock.unlock();
			PublishCompletion(state, error);
			return;
		}
		m_pump_futures.push_back(WatchedFuture{future, state});
		lock.unlock();
		m_pump_condition.notify_all();
#else
		/** @note AllowSpontaneous owns the completion state until its Promise callback
		 * runs. No worker may poll browser WebGPU handles on another thread.
		 */
		(void)future;
		(void)state;
#endif // !defined(__EMSCRIPTEN__)
	}

#if !defined(__EMSCRIPTEN__)
	void CommandSchedulerContext::Run(std::stop_token stop) {
		// Device loss is only observable through this future: it is a plain wait-list
		// event, so it can be waited on together with queue futures at a zero timeout, and
		// Dawn untracks it once it fires, from which point on every wait reports it as
		// already complete.
		auto lost_future = [&]() {
			auto api_lock = m_errors->LockApi();
			return m_device.GetLostFuture();
		}();

		m_context_ready.store(true, std::memory_order_release);
		m_context_ready.notify_all();

		bool device_lost = false;
		std::exception_ptr device_lost_error;
		/** @brief Reuse polling storage instead of allocating it on every progress round. */
		std::vector<WatchedFuture> pending;
		std::vector<wgpu::FutureWaitInfo> waits;

		while (!stop.stop_requested()) {
			try {
				{
					std::unique_lock lock(m_pump_mutex);
					/** @brief Sleep only while idle; Watch and shutdown notify this predicate.
					 * Outstanding work must not depend on an OS-rounded polling timer.
					 * Device loss is checked again when new work is watched, so an idle
					 * scheduler needs no periodic device-loss wakeup.
					 */
					m_pump_condition.wait(lock, [this, stop]() {
						return stop.stop_requested() || !m_pump_futures.empty();
					});
					if (stop.stop_requested()) {
						break;
					}
					pending = m_pump_futures;
				}

				waits.clear();
				waits.reserve(pending.size() + 1u);
				std::ranges::for_each(pending, [&waits](WatchedFuture const& watched) {
					waits.emplace_back(wgpu::FutureWaitInfo{watched.future});
				});
				waits.emplace_back(wgpu::FutureWaitInfo{lost_future});
				{
					auto api_lock = m_errors->LockApi();
					(void)m_instance.WaitAny(waits.size(), waits.data(), 0u);
				}

				if (waits.back().completed && !device_lost) {
					device_lost = true;
					device_lost_error = std::make_exception_ptr(
					    std::runtime_error("WebGPU device was lost with work outstanding")
					);
					std::unique_lock lock(m_pump_mutex);
					m_pump_device_lost = true;
					m_pump_device_lost_error = device_lost_error;
				}
				for (std::size_t index = 0u; index < pending.size(); ++index) {
					// Once the device is gone, every outstanding token is reported as
					// failed: its work can never finish.
					// AllowSpontaneous may run concurrently with WaitAny. A completed
					// future is not permission to publish success before its callback
					// has stored the status/error; only device loss is published here.
					if (device_lost) {
						PublishCompletion(pending[index].state, device_lost_error);
					}
				}
				// Callbacks may already have completed these states. The pump retires
				// watches, not GPU resources, and remains a progress/device-loss fallback.
				std::unique_lock lock(m_pump_mutex);
				std::erase_if(m_pump_futures, [](WatchedFuture const& watched) {
					return watched.state->complete.load(std::memory_order_acquire);
				});
				lock.unlock();
				/** @brief Keep Dawn progressing without a timed sleep or device-lock wait.
				 * Yield permits other runnable threads to execute; busy polling is
				 * restricted to outstanding work and stops on the next loop check.
				 */
				std::this_thread::yield();
			} catch (...) {
				// Fail outstanding watches without overwriting terminal callback results
				// or unwinding out of the pump thread.
				auto failure = std::current_exception();
				std::unique_lock lock(m_pump_mutex);
				std::ranges::for_each(m_pump_futures, [failure](WatchedFuture const& watched) {
					PublishCompletion(watched.state, failure);
				});
				m_pump_futures.clear();
				break;
			}
		}

		// Late callbacks can still arrive. Cancel outstanding states atomically;
		// neither shutdown nor a late callback may overwrite a terminal result.
		std::unique_lock lock(m_pump_mutex);
		std::ranges::for_each(m_pump_futures, [](WatchedFuture& watched) {
			{
				std::unique_lock state_lock(watched.state->mutex);
				if (watched.state->complete.load(std::memory_order_acquire)) {
					return;
				}
				watched.state->stopped.store(true, std::memory_order_release);
				watched.state->complete.store(true, std::memory_order_release);
			}
			watched.state->condition.notify_all();
		});
		m_pump_futures.clear();
	}
#endif // !defined(__EMSCRIPTEN__)

	CommandSchedulerContext::CommandSchedulerContext(CommandSchedulerContext&& other) noexcept :
	    m_instance(std::move(other.m_instance)), m_adapter(std::move(other.m_adapter)),
	    m_device(std::move(other.m_device)), m_errors(std::move(other.m_errors)),
	    m_surfaces(std::move(other.m_surfaces)), m_constant_page(std::move(other.m_constant_page))
#if !defined(__EMSCRIPTEN__)
	    ,
	    m_pump_thread([this](std::stop_token stop_token) {
		    Run(stop_token);
	    })
#endif // !defined(__EMSCRIPTEN__)
	{
#if !defined(__EMSCRIPTEN__)
		m_context_ready.wait(false, std::memory_order_acquire);
#endif // !defined(__EMSCRIPTEN__)
	}

	CommandSchedulerContext::~CommandSchedulerContext() noexcept {
#if !defined(__EMSCRIPTEN__)
		/** @brief Publish stop under the idle-wait mutex to prevent a lost shutdown wakeup. */
		{
			std::unique_lock lock(m_pump_mutex);
			m_pump_thread.request_stop();
		}
		m_pump_condition.notify_all();
#endif // !defined(__EMSCRIPTEN__)
	}

} // namespace fyuu_rhi::webgpu

namespace fyuu_rhi::execution {

	/** @brief Records and submits batches using already validated native bindings. */
	struct WebgpuCommandExecution {

		webgpu::CommandSchedulerContext* context;

		void RecordOneBatch(
		    std::size_t encoding_index,
		    ExecutionPlan const& plan,
		    std::span<std::reference_wrapper<webgpu::Resource const> const> resources,
		    std::span<Resource const> bound_resources,
		    std::span<std::reference_wrapper<webgpu::View const> const> views,
		    std::span<std::reference_wrapper<webgpu::Pipeline const> const> pipelines,
		    std::span<std::reference_wrapper<webgpu::PipelineResourceGroup const> const>
		        resource_groups,
		    std::vector<webgpu::PresentationWork> const& presentations,
		    std::span<std::size_t const> presentation_offsets,
		    std::span<wgpu::CommandBuffer> command_buffers,
		    std::span<std::exception_ptr> recording_errors,
		    std::atomic_bool& cancelled,
		    StopTokenView stop_token
		) const {
			try {
				auto encoder = [&]() {
					auto creation_lock = context->m_errors->LockApi();
					return context->m_device.CreateCommandEncoder();
				}();
				auto const first = encoding_index;
				auto const last = encoding_index + 1u;
				for (auto batch_index : std::views::iota(first, last)) {
					if (cancelled.load(std::memory_order_acquire) || stop_token.stop_requested()) {
						cancelled.store(true, std::memory_order_release);
						return;
					}
					auto const& batch = plan.batches[batch_index];
					webgpu::Replayer replayer{
					    .resources = resources,
					    .bound_resources = bound_resources,
					    .views = views,
					    .pipelines = pipelines,
					    .groups = resource_groups,
					    .presentations = presentations,
					    .presentation_cursor = presentation_offsets[batch_index],
					    .instance = context->m_instance,
					    .device = context->m_device,
					    .encoder = encoder,
					    .context = context
					};
					for (auto const& node : batch.nodes) {
						for (auto const& command : node.commands) {
							/// @brief Unsupported Dawn devices serialize native calls per command,
							/// not whole graphs; supported devices retain parallel encoding.
							auto command_lock = context->m_errors->LockApi();
							std::visit(replayer, command);
						}
					}
					{
						auto finishing_lock = context->m_errors->LockApi();
						replayer.EndPass();
						command_buffers[encoding_index * 2u] = replayer.FinishConstantUploads();
					}
					if (replayer.presentation_cursor != presentation_offsets[batch_index + 1u]) {
						throw std::logic_error(
						    "WebGPU batch did not consume its prepared presentations"
						);
					}
				}
				{
					auto finishing_lock = context->m_errors->LockApi();
					command_buffers[encoding_index * 2u + 1u] = encoder.Finish();
				}
			} catch (...) {
				recording_errors[encoding_index] = std::current_exception();
			}
		}
		void RecordBatches(
		    ExecutionPlan const& plan,
		    std::span<std::reference_wrapper<webgpu::Resource const> const> resources,
		    std::span<Resource const> bound_resources,
		    std::span<std::reference_wrapper<webgpu::View const> const> views,
		    std::span<std::reference_wrapper<webgpu::Pipeline const> const> pipelines,
		    std::span<std::reference_wrapper<webgpu::PipelineResourceGroup const> const>
		        resource_groups,
		    std::vector<webgpu::PresentationWork> const& presentations,
		    std::span<std::size_t const> presentation_offsets,
		    std::span<wgpu::CommandBuffer> command_buffers,
		    std::span<std::exception_ptr> recording_errors,
		    std::atomic_bool& cancelled,
		    StopTokenView stop_token
		) const;

	};

	/** @brief Validates objects and executes their complete webgpu command graph. */
	CompletionToken ExecuteCommands(
	    webgpu::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
	) {
		auto const& plan = bindings.plan;
		auto const presentation_targets = bindings.presentation_targets;
		auto const bound_resources = bindings.resources;
		auto const bound_views = bindings.views;
		auto const bound_samplers = bindings.samplers;
		auto const bound_pipelines = bindings.pipelines;
		auto const bound_resource_groups = bindings.resource_groups;
		auto const stop_token = bindings.stop_token;
		WebgpuCommandExecution execution{context};
		std::vector<std::reference_wrapper<webgpu::Resource const>> resources;
		std::vector<std::reference_wrapper<webgpu::View const>> views;
		std::vector<std::reference_wrapper<webgpu::Pipeline const>> pipelines;
		std::vector<std::reference_wrapper<webgpu::PipelineResourceGroup const>>
		    resource_groups;
		resources.reserve(bound_resources.size());
		views.reserve(bound_views.size());
		pipelines.reserve(bound_pipelines.size());
		resource_groups.reserve(bound_resource_groups.size());

		std::ranges::transform(
		    bound_resources,
		    std::back_inserter(resources),
		    [](Resource const& resource) -> webgpu::Resource const& {
			    if (!resource.m_impl) {
				    throw std::invalid_argument("A WebGPU execution resource is empty");
			    }
			    auto native = std::get_if<webgpu::Resource>(&resource.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument(
				        "A WebGPU execution resource uses another backend"
				    );
			    }
			    return *native;
		    }
		);
		std::ranges::transform(
		    bound_views,
		    std::back_inserter(views),
		    [](View const& view) -> webgpu::View const& {
			    if (!view.m_impl) {
				    throw std::invalid_argument("A WebGPU execution view is empty");
			    }
			    auto native = std::get_if<webgpu::View>(&view.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument("A WebGPU execution view uses another backend");
			    }
			    return *native;
		    }
		);
		/** @brief Validate standalone samplers without allocating an unused native list. */
		std::ranges::for_each(bound_samplers, [](Sampler const& sampler) {
			if (!sampler.m_impl) {
				throw std::invalid_argument("A WebGPU execution sampler is empty");
			}
			auto native = std::get_if<webgpu::Sampler>(&sampler.m_impl->native);
			if (!native) {
				throw std::invalid_argument("A WebGPU execution sampler uses another backend");
			}
		});
		std::ranges::transform(
		    bound_pipelines,
		    std::back_inserter(pipelines),
		    [](Pipeline const& pipeline) -> webgpu::Pipeline const& {
			    if (!pipeline.m_impl) {
				    throw std::invalid_argument("A WebGPU execution pipeline is empty");
			    }
			    auto native = std::get_if<webgpu::Pipeline>(&pipeline.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument(
				        "A WebGPU execution pipeline uses another backend"
				    );
			    }
			    return *native;
		    }
		);
		std::ranges::transform(
		    bound_resource_groups,
		    std::back_inserter(resource_groups),
		    [](PipelineResourceGroup const& group) -> webgpu::PipelineResourceGroup const& {
			    if (!group.m_impl) {
				    throw std::invalid_argument("A WebGPU execution resource group is empty");
			    }
			    auto native = std::get_if<webgpu::PipelineResourceGroup>(&group.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument(
				        "A WebGPU execution resource group uses another backend"
				    );
			    }
			    return *native;
		    }
		);
		/// Phase 1a: validate all caller-owned data before observing stop.
		if (resources.size() != plan.bindings.resource_count ||
		    views.size() != plan.bindings.view_count ||
		    bound_samplers.size() != plan.bindings.sampler_count ||
		    pipelines.size() != plan.bindings.pipeline_count ||
		    resource_groups.size() != plan.bindings.resource_group_count) {
			throw std::invalid_argument("WebGPU execution binding count mismatch");
		}
		std::vector<PlatformHandle> active_presentation_targets;
		for (std::size_t index = 0u; index < plan.batches.size(); ++index) {
			auto const& batch = plan.batches[index];
			if (batch.id != index) {
				throw std::invalid_argument(
				    "WebGPU execution batch IDs must match storage indices"
				);
			}
			for (auto dependency : batch.dependencies) {
				if (dependency >= index) {
					throw std::invalid_argument(
					    "WebGPU execution batches are not topologically ordered"
					);
				}
			}
			for (auto const& node : batch.nodes) {
				for (auto const& command : node.commands) {
					auto present = std::get_if<Present>(&command);
					if (!present) {
						continue;
					}
					if (present->target >= presentation_targets.size()) {
						throw std::invalid_argument("WebGPU presentation binding is invalid");
					}
					if (present->mode == PresentationMode::FullScreen) {
						throw std::invalid_argument("WebGPU presentation does not support exclusive fullscreen");
					}
					auto target = presentation_targets[present->target];
					if (std::ranges::find(active_presentation_targets, target) !=
					    active_presentation_targets.end()) {
						throw std::invalid_argument(
						    "WebGPU execution cannot present one target more than once"
						);
					}
					active_presentation_targets.emplace_back(target);
				}
			}
		}

		auto token_state = std::make_shared<webgpu::CompletionState>();
		if (stop_token.stop_requested()) {
			token_state->stopped.store(true, std::memory_order_release);
			token_state->complete.store(true, std::memory_order_release);
			return MakeCompletionToken(
			    webgpu::CompletionToken{context->m_instance, std::move(token_state), {}}
			);
		}

		wgpu::Future completion_future{};
		try {
			auto api_lock = context->m_errors->LockApi();
			/// Phase 1: acquire every presentation surface's current texture. This is
			/// a blocking CPU call; doing it up front keeps failures deterministic.
			std::vector<webgpu::PresentationWork> presentations;
			std::vector<std::size_t> presentation_offsets(plan.batches.size() + 1u);
			for (
			    std::size_t batch_index = 0u; batch_index < plan.batches.size(); ++batch_index
			) {
				presentation_offsets[batch_index] = presentations.size();
				auto const& batch = plan.batches[batch_index];
				for (auto const& node : batch.nodes) {
					for (auto const& command : node.commands) {
						auto present = std::get_if<Present>(&command);
						if (!present) {
							continue;
						}
						auto const& source =
						    std::get<wgpu::Texture>(resources[present->source].get().impl);
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
						/** @brief Reject invalid caller windows before Dawn can emit a device validation error or cache a surface. */
						auto window = presentation_targets[present->target];
						if (!window || !IsWindow(window)) {
							throw std::invalid_argument(
							    "WebGPU presentation target must be a live HWND"
							);
						}
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
						wgpu::SurfaceTexture current;
						wgpu::Surface surface;
						wgpu::Texture conversion_texture;
						wgpu::RenderPipeline conversion_pipeline;
						{
							std::lock_guard lock(context->m_surfaces_mutex);
							webgpu::CommandSchedulerContext::SurfaceState* surface_state =
							    nullptr;
							for (auto& candidate : context->m_surfaces) {
								if (candidate.handle == presentation_targets[present->target]) {
									surface_state = &candidate;
									break;
								}
							}
							if (!surface_state) {
								auto created_surface = CreateSurface(
								    context->m_instance,
								    presentation_targets[present->target]
								);
								if (!created_surface) {
									throw std::runtime_error(
									    "WebGPU presentation surface creation failed"
									);
								}
								context->m_surfaces.push_back(
								    {.handle = presentation_targets[present->target],
									 .surface = std::move(created_surface),
									 .conversion_pipeline = {}}
								);
								surface_state = &context->m_surfaces.back();
							}
							auto width = source.GetWidth();
							auto height = source.GetHeight();
							auto format = source.GetFormat();
							if (surface_state->width != width ||
							    surface_state->height != height ||
							    surface_state->source_format != format ||
							    surface_state->vertical_sync != present->vertical_sync) {
								wgpu::SurfaceCapabilities capabilities;
								if (surface_state->surface.GetCapabilities(
								        context->m_adapter,
								        &capabilities
								    ) != wgpu::Status::Success) {
									throw std::runtime_error(
									    "WebGPU surface capability query failed"
									);
								}
								auto formats =
								    std::span(capabilities.formats, capabilities.formatCount);
								auto target_format = PresentationCopyFormat(format);
								if (std::ranges::find(formats, target_format) ==
								    formats.end()) {
									if (target_format == wgpu::TextureFormat::RGBA8Unorm) {
										target_format = wgpu::TextureFormat::BGRA8Unorm;
									} else if (
									    target_format == wgpu::TextureFormat::BGRA8Unorm
									) {
										target_format = wgpu::TextureFormat::RGBA8Unorm;
									}
									if (std::ranges::find(formats, target_format) ==
									    formats.end()) {
										throw std::invalid_argument(
										    "WebGPU surface has no supported presentation "
										    "format for the source texture"
										);
									}
								}
								bool convert =
								    target_format != PresentationCopyFormat(format) ||
								    !(capabilities.usages & wgpu::TextureUsage::CopyDst);
								if (convert &&
								    !(capabilities.usages &
								      wgpu::TextureUsage::RenderAttachment)) {
									throw std::invalid_argument(
									    "WebGPU surface does not support presentation format "
									    "conversion"
									);
								}
								if (convert &&
								    (!surface_state->conversion_pipeline ||
								     surface_state->format != target_format)) {
									surface_state->conversion_pipeline =
									    CreatePresentationConversionPipeline(
									        context->m_device,
									        target_format
									    );
								} else if (!convert) {
									surface_state->conversion_pipeline = nullptr;
								}
								wgpu::SurfaceConfiguration config;
								config.device = context->m_device;
								config.format = target_format;
								config.width = width;
								config.height = height;
								config.usage = convert ? wgpu::TextureUsage::RenderAttachment :
								                         wgpu::TextureUsage::CopyDst;
								config.presentMode = wgpu::PresentMode::Fifo;
#if !defined(__EMSCRIPTEN__)
								if (!present->vertical_sync) {
									auto modes = std::span(
									    capabilities.presentModes,
									    capabilities.presentModeCount
									);
									if (std::ranges::find(
									        modes,
									        wgpu::PresentMode::Immediate
									    ) != modes.end()) {
										config.presentMode = wgpu::PresentMode::Immediate;
									} else if (
									    std::ranges::find(modes, wgpu::PresentMode::Mailbox) !=
									    modes.end()
									) {
										config.presentMode = wgpu::PresentMode::Mailbox;
									}
								}
#endif // !defined(__EMSCRIPTEN__)
								surface_state->surface.Configure(&config);
								if (context->m_errors->Failed()) {
									throw std::runtime_error(
									    std::format(
									        "WebGPU surface configuration failed: {}",
									        context->m_errors->Message()
									    )
									);
								}
								surface_state->width = width;
								surface_state->height = height;
								surface_state->format = target_format;
								surface_state->source_format = format;
								surface_state->vertical_sync = present->vertical_sync;
							}
							surface = surface_state->surface;
							/// Blocking here is inherent to acquiring a surface image:
							/// the texture is only handed out once the presentation
							/// engine frees one, and there is no asynchronous form of
							/// this call.
							surface.GetCurrentTexture(&current);
							if (surface_state->conversion_pipeline) {
								wgpu::TextureDescriptor descriptor{
								    .usage = wgpu::TextureUsage::CopyDst |
								        wgpu::TextureUsage::TextureBinding,
								    .dimension = wgpu::TextureDimension::e2D,
								    .size = {width, height, 1u},
								    .format = PresentationCopyFormat(format)
								};
								conversion_texture = context->m_device.CreateTexture(&descriptor);
								conversion_pipeline = surface_state->conversion_pipeline;
							}
						}
						if (!current.texture) {
							throw std::runtime_error(
							    "WebGPU surface current texture is invalid"
							);
						}
						presentations.emplace_back(
						    webgpu::PresentationWork{
						        present->source,
						        surface,
						        current.texture,
						        std::move(conversion_texture),
						        std::move(conversion_pipeline)
						    }
						);
					}
				}
			}
			presentation_offsets.back() = presentations.size();

			/// Phase 1b: map every upload buffer the plan writes through a host
			/// mapping. Mapping waits for the buffer's earlier GPU use, so issuing it
			/// from inside a batch would both block the parallel recording pass and let
			/// two batches sharing one upload buffer map, write, and unmap it
			/// concurrently. Mapping once here leaves the recording pass with nothing
			/// but plain memory writes.
			std::vector<wgpu::Buffer> upload_mappings;
			auto release_upload_mappings = [&upload_mappings]() {
				std::ranges::for_each(upload_mappings, [](wgpu::Buffer const& buffer) {
					buffer.Unmap();
				});
				upload_mappings.clear();
			};
			try {
				for (auto const& batch : plan.batches) {
					for (auto const& node : batch.nodes) {
						for (auto const& command : node.commands) {
							auto const* write = std::get_if<WriteBuffer>(&command);
							if (!write) {
								continue;
							}
							auto const* buffer = std::get_if<wgpu::Buffer>(
							    &resources[write->resource].get().impl
							);
							if (!buffer) {
								throw std::invalid_argument(
								    "WebGPU command requires a buffer resource"
								);
							}
							if (!(buffer->GetUsage() & wgpu::BufferUsage::MapWrite)) {
								continue;
							}
							if (buffer->GetMapState() == wgpu::BufferMapState::Mapped) {
								/// Already mapped by the caller: leave it mapped, and
								/// leave unmapping it to the caller as well.
								continue;
							}
							auto const mapped = std::ranges::any_of(
							    upload_mappings,
							    [buffer](wgpu::Buffer const& candidate) {
								    return candidate.Get() == buffer->Get();
							    }
							);
							if (mapped) {
								continue;
							}
							auto status = wgpu::MapAsyncStatus::Error;
							std::string error;
							auto future = buffer->MapAsync(
							    wgpu::MapMode::Write,
							    0u,
							    wgpu::kWholeMapSize,
							    wgpu::CallbackMode::WaitAnyOnly,
							    [&](wgpu::MapAsyncStatus result, wgpu::StringView message) {
								    status = result;
								    if (message.data && message.length != 0u) {
									    error.assign(message.data, message.length);
								    }
							    }
							);
							/// A mapping is a wait-list event, not a queue-serial one, so
							/// waiting for it here does not take the device-wide lock that
							/// a long queue-serial wait would. It is also serial: this is
							/// the preparation phase, before any batch records.
							/// @brief Progress polling releases the fallback mutex between calls;
							/// a blocking WaitAny must not prevent another thread's submit.
							if (api_lock.owns_lock()) {
								api_lock.unlock();
							}
							wgpu::WaitStatus wait_status;
#if defined(__EMSCRIPTEN__)
							/// @brief Browser futures progress while Asyncify suspends this call.
							wait_status = context->m_instance.WaitAny(future, UINT64_MAX);
#else
							if (context->m_errors->implicit_synchronization) {
								wait_status = context->m_instance.WaitAny(
								    future,
								    (std::numeric_limits<std::uint64_t>::max)()
								);
							} else {
								do {
									{
										auto progress_lock = context->m_errors->LockApi();
										wait_status = context->m_instance.WaitAny(future, 0u);
									}
									if (wait_status == wgpu::WaitStatus::TimedOut) {
										std::this_thread::yield();
									}
								} while (wait_status == wgpu::WaitStatus::TimedOut);
							}
#endif // defined(__EMSCRIPTEN__)
							api_lock = context->m_errors->LockApi();
							if (wait_status != wgpu::WaitStatus::Success) {
								throw std::runtime_error(
								    "Failed to wait for a WebGPU upload buffer mapping"
								);
							}
							if (status != wgpu::MapAsyncStatus::Success) {
								throw std::runtime_error(
								    error.empty() ? "Failed to map a WebGPU upload buffer" :
								                    error
								);
							}
							upload_mappings.emplace_back(*buffer);
						}
					}
				}
			} catch (...) {
				release_upload_mappings();
				throw;
			}

			auto const encoding_count = plan.batches.size();
			/** @brief Each batch's optional upload precedes its draws in queue order.
			 * This preserves snapshots even when batches or submissions share the page.
			 */
			std::vector<wgpu::CommandBuffer> command_buffers(encoding_count * 2u);
			std::vector<std::exception_ptr> recording_errors(encoding_count);
			std::atomic_bool cancelled = false;

			if (api_lock.owns_lock()) {
				api_lock.unlock();
			}
			if (encoding_count == 1u) {
				/// A single encoder needs no parallel task dispatch.
				execution.RecordOneBatch(
				    0u,
				    plan,
				    resources,
				    bound_resources,
				    views,
				    pipelines,
				    resource_groups,
				    presentations,
				    presentation_offsets,
				    command_buffers,
				    recording_errors,
				    cancelled,
				    stop_token
				);
			} else {
#if defined(__EMSCRIPTEN__)
				for (std::size_t index = 0u; index < encoding_count; ++index) {
					execution.RecordOneBatch(
					    index,
					    plan,
					    resources,
					    bound_resources,
					    views,
					    pipelines,
					    resource_groups,
					    presentations,
					    presentation_offsets,
					    command_buffers,
					    recording_errors,
					    cancelled,
					    stop_token
					);
				}
#else
				execution.RecordBatches(
				    plan,
				    resources,
				    bound_resources,
				    views,
				    pipelines,
				    resource_groups,
				    presentations,
				    presentation_offsets,
				    command_buffers,
				    recording_errors,
				    cancelled,
				    stop_token
				);
#endif // defined(__EMSCRIPTEN__)
			}

			api_lock = context->m_errors->LockApi();
			/// Every batch has finished recording, so the upload buffers can be
			/// flushed and released. They must be unmapped before the queue is asked to
			/// execute the recorded work, which is why this is not left to scope exit.
			release_upload_mappings();
			for (auto const& error : recording_errors) {
				if (error) {
					std::rethrow_exception(error);
				}
			}
			if (cancelled.load(std::memory_order_acquire) || stop_token.stop_requested()) {
				{
					std::unique_lock<std::mutex> state_lock(token_state->mutex);
					token_state->stopped.store(true, std::memory_order_release);
					token_state->complete.store(true, std::memory_order_release);
				}
				token_state->condition.notify_all();
				return MakeCompletionToken(
				    webgpu::CompletionToken{context->m_instance, std::move(token_state), {}}
				);
			}

			auto queue = context->m_device.GetQueue();
			{
				std::erase_if(command_buffers, [](auto const& buffer) { return !buffer; });
				queue.Submit(command_buffers.size(), command_buffers.data());
			}
			/// A submit Dawn rejects is reported only through the device's uncaptured-error
			/// callback, which the queue-work future below does not observe: without this the
			/// graph would be reported as done even though its work never ran, and the next
			/// readback would wait for that work forever.
			if (context->m_errors && context->m_errors->Failed()) {
				throw std::runtime_error(
				    std::format("WebGPU submit failed: {}", context->m_errors->Message())
				);
			}
#if !defined(__EMSCRIPTEN__)
			for (auto const& work : presentations) {
				auto status = work.surface.Present();
				if (status != wgpu::Status::Success) {
					std::unique_lock<std::mutex> state_lock(token_state->mutex);
					if (!token_state->error) {
						token_state->error = std::make_exception_ptr(
						    std::runtime_error("WebGPU surface present failed")
						);
					}
				}
			}
#endif // !defined(__EMSCRIPTEN__)
			/** @note Browser Canvas presentation occurs when control returns to the
			 * event loop; Surface::Present is a native-only operation.
			 */
			completion_future = queue.OnSubmittedWorkDone(
			    wgpu::CallbackMode::AllowSpontaneous,
			    [token_state](
			        wgpu::QueueWorkDoneStatus status,
			        wgpu::StringView message
			    ) noexcept {
				    /// May run inline or on a Dawn thread. Capture only CPU state:
				    /// no submissions, GPU-object destruction or user receiver calls.
				    std::exception_ptr error;
				    try {
					    if (status != wgpu::QueueWorkDoneStatus::Success) {
						    error = std::make_exception_ptr(
						        std::runtime_error(
						            std::format(
						                "WebGPU queue work failed with status {}: {}",
						                static_cast<int>(status),
						                std::string_view(message.data, message.length)
						            )
						        )
						    );
					    }
				    } catch (...) {
					    error = std::current_exception();
				    }
				    webgpu::PublishCompletion(token_state, std::move(error));
			    }
			);
			/// Keep the zero-timeout pump for driver progress and device-loss fallback.
			/// Normal completion need not wait for its next round. Never introduce
			/// a long WaitAny holding the device-wide lock.
			if (api_lock.owns_lock()) {
				api_lock.unlock();
			}
			context->Watch(completion_future, token_state);
		} catch (...) {
			{
				std::unique_lock<std::mutex> state_lock(token_state->mutex);
				token_state->error = std::current_exception();
				token_state->complete.store(true, std::memory_order_release);
			}
			token_state->condition.notify_all();
		}
		return MakeCompletionToken(
		    webgpu::CompletionToken{
		        context->m_instance,
		        std::move(token_state),
		        completion_future
		    }
		);

	}

} // namespace fyuu_rhi::execution
