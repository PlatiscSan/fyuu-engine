module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#if defined(__EMSCRIPTEN__)
#include <list>
#endif
#include <vector>

#include <algorithm>

#include <cstring>

#include <string>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#if defined(__EMSCRIPTEN__)
#include <atomic>
#endif

#include <optional>
#include <variant>

#include <string_view>

#include <span>

#if defined(__EMSCRIPTEN__)
#include <bit>
#endif
#endif
#if defined(_WIN32)
#include <Windows.h>
#endif
#include <boost/scope/defer.hpp>
#include <slang.h>
#if defined(__EMSCRIPTEN__)
#include <emscripten/wasm_worker.h>
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#include <tbb/parallel_for.h>
#include <tbb/task_arena.h>
#endif

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif
import plastic;
import :core;
import :slang_compiler;
import :resource;
import :execution;
import :execution_dispatching;
import :logical_device_dispatching;
import :webgpu_shared_handle;
import :webgpu_instance;
import :webgpu_logical_device;
import :webgpu_resource;
import :webgpu_pipeline;
import :webgpu_execution;

namespace fyuu_rhi::webgpu {
	bool operator==(CommandScheduler const& lhs, CommandScheduler const& rhs) noexcept {
		return lhs && rhs ? lhs->Get() == rhs->Get() : !lhs && !rhs;
	}
} // namespace fyuu_rhi::webgpu

namespace {
	/** @brief Appends a native object while preserving graph registration order. */
	template <class Object>
	void AppendCommandObject(
	    std::vector<Object>& objects,
	    std::size_t index,
	    Object const& object
	) {
		if (index != objects.size()) {
			throw std::logic_error("Command graph bindings must be appended in registration order");
		}
		objects.emplace_back(object);
	}
} // namespace

namespace fyuu_rhi {
	webgpu::CommandScheduler CreateScheduler<webgpu::LogicalDevice>::operator()() const {
		return logical_device;
	}

	void AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::Resource>::operator()(
	    std::size_t index,
	    webgpu::Resource const& resource
	) const {
		AppendCommandObject(bindings.resources, index, resource);
	}

	void AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::View>::operator()(
	    std::size_t index,
	    webgpu::View const& view
	) const {
		AppendCommandObject(bindings.views, index, view);
	}

	void AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::Pipeline>::operator()(
	    std::size_t index,
	    webgpu::Pipeline const& pipeline
	) const {
		AppendCommandObject(bindings.pipelines, index, pipeline);
	}

	void AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::ResourceGroup>::operator()(
	    std::size_t index,
	    webgpu::ResourceGroup const& group
	) const {
		AppendCommandObject(bindings.resource_groups, index, group);
	}
} // namespace fyuu_rhi

namespace {
	namespace gpu = fyuu_rhi::webgpu;
	namespace ex = fyuu_rhi::execution;

	void CheckStatus(bool success, char const* message) {
		if (!success) {
			throw std::runtime_error(message);
		}
	}

#if !defined(__EMSCRIPTEN__)
	/** @brief WaitAnyOnly keeps the callback on the submitting thread. */
	void MapBuffer(wgpu::Instance const& instance, wgpu::Buffer const& buffer, wgpu::MapMode mode) {
		auto status = wgpu::MapAsyncStatus::Error;
		auto future = buffer.MapAsync(
		    mode,
		    0,
		    wgpu::kWholeMapSize,
		    wgpu::CallbackMode::WaitAnyOnly,
		    [](wgpu::MapAsyncStatus result,
			   wgpu::StringView,
			   wgpu::MapAsyncStatus* state) noexcept {
			    if (result == wgpu::MapAsyncStatus::Success) {
				    *state = result;
			    }
		    },
		    &status
		);
		CheckStatus(
		    instance.WaitAny(future, (std::numeric_limits<std::uint64_t>::max)()) ==
		            wgpu::WaitStatus::Success &&
		        status == wgpu::MapAsyncStatus::Success,
		    "WebGPU buffer mapping failed"
		);
	}
#endif

	[[nodiscard]] wgpu::Extent3D CopyExtent(
	    fyuu_rhi::TextureRegion const& region,
	    wgpu::Texture const& texture
	) {
		bool const volume = texture.GetDimension() == wgpu::TextureDimension::e3D;
		if (volume ? region.base_array_layer || region.array_layer_count != 1 :
		             region.offset_z || region.depth != 1) {
			throw std::invalid_argument("WebGPU copy layers do not match the texture dimension");
		}
		return {region.width, region.height, volume ? region.depth : region.array_layer_count};
	}

	[[nodiscard]] wgpu::TexelCopyTextureInfo CopyRegion(
	    wgpu::Texture const& texture,
	    fyuu_rhi::TextureRegion const& region
	) {
		return {
		    .texture = texture,
		    .mipLevel = region.mip_level,
		    .origin = {
		        region.offset_x,
		        region.offset_y,
		        texture.GetDimension() == wgpu::TextureDimension::e3D ? region.offset_z :
		                                                                region.base_array_layer
		    }
		};
	}

	[[nodiscard]] wgpu::TexelCopyBufferInfo CopyLayout(
	    wgpu::Buffer const& buffer,
	    fyuu_rhi::TextureDataLayout const& layout
	) {
		return {
		    .layout =
		        {.offset = layout.offset,
				 .bytesPerRow = layout.bytes_per_row,
				 .rowsPerImage = layout.rows_per_image},
		    .buffer = buffer
		};
	}

	struct Presentation {
		wgpu::Surface surface;
		wgpu::Texture image;
	};

	[[nodiscard]] Presentation PreparePresentation(
	    gpu::LogicalDevice const& device,
	    ex::PlatformHandle const& target,
	    wgpu::Texture const& texture,
	    ex::Present const& command
	) {
		auto const instance = device.GetInstance();
		if (command.mode != ex::PresentationMode::Windowed) {
			throw std::invalid_argument("WebGPU presentation requires a host-managed window");
		}
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
		auto surface = std::visit(
		    [&]<class T>(T const& window) -> wgpu::Surface {
			    if constexpr (std::is_same_v<T, ex::X11PlatformHandle>) {
				    wgpu::SurfaceSourceXlibWindow source{};
				    source.display = window.display;
				    source.window = window.window;
				    wgpu::SurfaceDescriptor const descriptor{.nextInChain = &source};
				    return instance->CreateSurface(&descriptor);
			    } else if constexpr (std::is_same_v<T, ex::WaylandPlatformHandle>) {
				    wgpu::SurfaceSourceWaylandSurface source{};
				    source.display = window.display;
				    source.surface = window.surface;
				    wgpu::SurfaceDescriptor const descriptor{.nextInChain = &source};
				    return instance->CreateSurface(&descriptor);
			    } else {
				    throw std::invalid_argument("WebGPU presentation requires X11 or Wayland");
			    }
		    },
		    target
		);
#else
#if defined(__EMSCRIPTEN__)
		wgpu::EmscriptenSurfaceSourceCanvasHTMLSelector source{};
		source.selector = target.c_str();
#elif defined(_WIN32)
		wgpu::SurfaceSourceWindowsHWND source{};
		source.hinstance = GetModuleHandle(nullptr);
		source.hwnd = target;
#elif defined(__ANDROID__)
		wgpu::SurfaceSourceAndroidNativeWindow source{};
		source.window = target;
#elif defined(__APPLE__)
		wgpu::SurfaceSourceMetalLayer source{};
		source.layer = target;
#endif
		wgpu::SurfaceDescriptor const descriptor{.nextInChain = &source};
		auto surface = instance->CreateSurface(&descriptor);
#endif
		CheckStatus(static_cast<bool>(surface), "WebGPU surface creation failed");
		wgpu::SurfaceConfiguration config{
		    .device = *device,
		    .format = texture.GetFormat(),
		    .usage = wgpu::TextureUsage::CopyDst | wgpu::TextureUsage::RenderAttachment,
		    .width = texture.GetWidth(),
		    .height = texture.GetHeight()
		};
#if !defined(__EMSCRIPTEN__)
		wgpu::SurfaceCapabilities caps;
		CheckStatus(
		    surface.GetCapabilities(device->GetAdapter(), &caps) == wgpu::Status::Success &&
		        caps.formatCount,
		    "WebGPU surface capabilities unavailable"
		);
		auto const formats = std::span(caps.formats, caps.formatCount);
		if (std::ranges::find(formats, config.format) == formats.end() ||
		    !(caps.usages & wgpu::TextureUsage::CopyDst)) {
			config.format = formats.front();
			config.usage = wgpu::TextureUsage::RenderAttachment;
		}
		auto const modes = std::span(caps.presentModes, caps.presentModeCount);
		if (!command.vertical_sync &&
		    std::ranges::find(modes, wgpu::PresentMode::Immediate) != modes.end()) {
			config.presentMode = wgpu::PresentMode::Immediate;
		}
#else
		config.format = wgpu::TextureFormat::BGRA8Unorm;
#endif
		surface.Configure(&config);
		wgpu::SurfaceTexture frame;
		surface.GetCurrentTexture(&frame);
		using Status = wgpu::SurfaceGetCurrentTextureStatus;
		CheckStatus(
		    (frame.status == Status::SuccessOptimal || frame.status == Status::SuccessSuboptimal) &&
		        frame.texture,
		    "WebGPU surface acquisition failed"
		);
		return {std::move(surface), std::move(frame.texture)};
	}

	/** @brief A single WebGPU queue preserves the plan's dependency order across all node types. */
	struct RecordCommand {
		gpu::LogicalDevice const& device;
		gpu::CommandExecutionBindings const& bindings;
		ex::details::IOperation* operation;
		wgpu::Queue queue{device->GetQueue()};
		wgpu::CommandEncoder encoder{device->CreateCommandEncoder()};
		wgpu::RenderPassEncoder render;
		wgpu::ComputePassEncoder compute;
		gpu::Pipeline const* pipeline{};
		std::vector<std::vector<std::byte>> constants;
		std::vector<Presentation> frames;
		wgpu::Buffer upload;
		std::size_t upload_offset{};
		bool stopped{};

		[[nodiscard]] wgpu::Buffer Buffer(std::size_t slot) const {
			auto const& resource = bindings.resources.at(slot);
			if (auto const* buffer = std::get_if<wgpu::Buffer>(&resource.Get());
			    buffer && *buffer) {
				return *buffer;
			}
			throw std::invalid_argument("Expected a WebGPU buffer");
		}

		[[nodiscard]] wgpu::Texture Texture(std::size_t slot) const {
			auto const& resource = bindings.resources.at(slot);
			if (auto const* texture = std::get_if<wgpu::Texture>(&resource.Get());
			    texture && *texture) {
				return *texture;
			}
			throw std::invalid_argument("Expected a WebGPU texture");
		}

		[[nodiscard]] wgpu::TextureView TextureViewHandle(std::size_t slot) const {
			auto const& view = bindings.views.at(slot);
			if (auto const* texture = std::get_if<gpu::TextureView>(&view.Get());
			    texture && texture->handle) {
				return texture->handle;
			}
			throw std::invalid_argument("Expected a WebGPU texture view");
		}

		void EndCompute() {
			if (compute) {
				compute.End();
				compute = nullptr;
			}
		}

		void Submit() {
			EndCompute();
			auto commands = encoder.Finish();
			if (operation->StopRequested()) {
				stopped = true;
				return;
			}
			queue.Submit(1, &commands);
#if !defined(__EMSCRIPTEN__)
			auto status = wgpu::QueueWorkDoneStatus::Error;
			auto future = queue.OnSubmittedWorkDone(
			    wgpu::CallbackMode::WaitAnyOnly,
			    [](wgpu::QueueWorkDoneStatus result,
				   wgpu::StringView,
				   wgpu::QueueWorkDoneStatus* state) noexcept {
				    if (result == wgpu::QueueWorkDoneStatus::Success) {
					    *state = result;
				    }
			    },
			    &status
			);
			CheckStatus(
			    device.GetInstance()->WaitAny(
			        future,
			        (std::numeric_limits<std::uint64_t>::max)()
			    ) == wgpu::WaitStatus::Success &&
			        status == wgpu::QueueWorkDoneStatus::Success,
			    "WebGPU queue completion failed"
			);
			for (auto& frame : frames) {
				CheckStatus(
				    frame.surface.Present() == wgpu::Status::Success,
				    "WebGPU presentation failed"
				);
			}
#endif
			frames.clear();
		}

		void CopyBufferRange(
		    wgpu::Buffer const& source,
		    wgpu::Buffer const& destination,
		    std::size_t source_offset,
		    std::size_t destination_offset,
		    std::size_t size
		) {
			if (source_offset % 4 || destination_offset % 4 || size % 4) {
				/** @brief R8 copies allow byte offsets without touching adjacent bytes. */
				wgpu::TextureDescriptor const desc{
				    .usage = wgpu::TextureUsage::CopySrc | wgpu::TextureUsage::CopyDst,
				    .size =
				        {static_cast<std::uint32_t>((std::min)(size, std::size_t{4096})), 1, 1},
				    .format = wgpu::TextureFormat::R8Uint
				};
				wgpu::TexelCopyTextureInfo const scratch{.texture = device->CreateTexture(&desc)};
				for (std::size_t i = 0; i < size; i += desc.size.width) {
					wgpu::Extent3D const extent{
					    static_cast<std::uint32_t>(
					        (std::min)(size - i, std::size_t{desc.size.width})
					    ),
					    1,
					    1
					};
					wgpu::TexelCopyBufferInfo const from{
					    .layout = {.offset = source_offset + i},
					    .buffer = source
					};
					wgpu::TexelCopyBufferInfo const to{
					    .layout = {.offset = destination_offset + i},
					    .buffer = destination
					};
					encoder.CopyBufferToTexture(&from, &scratch, &extent);
					encoder.CopyTextureToBuffer(&scratch, &to, &extent);
				}
				return;
			}
			encoder.CopyBufferToBuffer(
			    source,
			    source_offset,
			    destination,
			    destination_offset,
			    size
			);
		}

		void operator()(ex::WriteBuffer const& cmd) {
			auto buffer = Buffer(cmd.resource);
			auto const size = buffer.GetSize();
			if (cmd.offset > size || cmd.data.size() > size - cmd.offset) {
				throw std::invalid_argument("WebGPU write exceeds buffer capacity");
			}
			if (!cmd.data.empty()) {
				CopyBufferRange(upload, buffer, upload_offset, cmd.offset, cmd.data.size());
			}
		}

		void operator()(ex::CopyBuffer const& cmd) {
			CopyBufferRange(
			    Buffer(cmd.source),
			    Buffer(cmd.destination),
			    cmd.source_offset,
			    cmd.destination_offset,
			    cmd.size
			);
		}

		void operator()(ex::CopyBufferToTexture const& cmd) {
			auto const source = CopyLayout(Buffer(cmd.source), cmd.source_layout);
			auto const destination = CopyRegion(Texture(cmd.destination), cmd.destination_region);
			auto const extent = CopyExtent(cmd.destination_region, destination.texture);
			encoder.CopyBufferToTexture(&source, &destination, &extent);
		}

		void operator()(ex::CopyTextureToBuffer const& cmd) {
			auto const source = CopyRegion(Texture(cmd.source), cmd.source_region);
			auto const destination = CopyLayout(Buffer(cmd.destination), cmd.destination_layout);
			auto const extent = CopyExtent(cmd.source_region, source.texture);
			encoder.CopyTextureToBuffer(&source, &destination, &extent);
		}

		void operator()(ex::CopyTexture const& cmd) {
			auto const source = CopyRegion(Texture(cmd.source), cmd.source_region);
			auto const destination = CopyRegion(Texture(cmd.destination), cmd.destination_region);
			auto const extent = CopyExtent(cmd.source_region, source.texture);
			auto const target = CopyExtent(cmd.destination_region, destination.texture);
			if (extent.width != target.width || extent.height != target.height ||
			    extent.depthOrArrayLayers != target.depthOrArrayLayers) {
				throw std::invalid_argument("WebGPU texture copy extents differ");
			}
			encoder.CopyTextureToTexture(&source, &destination, &extent);
		}

		void operator()(ex::BeginRendering const& cmd) {
			std::vector<wgpu::RenderPassColorAttachment> colors;
			colors.reserve(cmd.colors.size());
			for (auto const& attachment : cmd.colors) {
				auto clear = attachment.clear;
				if (attachment.load == ex::LoadOperation::ClearDefault) {
					auto const value =
					    bindings.resources.at(attachment.resource).GetAdditionalData();
					auto const* color = std::get_if<fyuu_rhi::ColorClearValue>(&value);
					if (!color) {
						throw std::invalid_argument("Missing WebGPU color clear default");
					}
					clear = *color;
				}
				colors.push_back(
				    {.view = TextureViewHandle(attachment.view),
					 .resolveTarget = attachment.resolve_view ?
					     TextureViewHandle(*attachment.resolve_view) :
					     wgpu::TextureView{},
					 .loadOp = attachment.load == ex::LoadOperation::Load ? wgpu::LoadOp::Load :
					                                                        wgpu::LoadOp::Clear,
					 .storeOp = attachment.store == ex::StoreOperation::Store ?
					     wgpu::StoreOp::Store :
					     wgpu::StoreOp::Discard,
					 .clearValue = {clear.red, clear.green, clear.blue, clear.alpha}}
				);
			}
			wgpu::RenderPassDepthStencilAttachment depth{};
			if (cmd.depth_stencil) {
				auto const& attachment = *cmd.depth_stencil;
				depth.view = TextureViewHandle(attachment.view);
				auto clear = fyuu_rhi::DepthStencilClearValue{
				    attachment.clear_depth,
				    attachment.clear_stencil
				};
				if (attachment.depth_load == ex::LoadOperation::ClearDefault ||
				    attachment.stencil_load == ex::LoadOperation::ClearDefault) {
					auto const value =
					    bindings.resources.at(attachment.resource).GetAdditionalData();
					auto const* defaults = std::get_if<fyuu_rhi::DepthStencilClearValue>(&value);
					if (!defaults) {
						throw std::invalid_argument("Missing WebGPU depth/stencil clear default");
					}
					if (attachment.depth_load == ex::LoadOperation::ClearDefault) {
						clear.depth = defaults->depth;
					}
					if (attachment.stencil_load == ex::LoadOperation::ClearDefault) {
						clear.stencil = defaults->stencil;
					}
				}
				depth.depthLoadOp = attachment.depth_load == ex::LoadOperation::Load ?
				    wgpu::LoadOp::Load :
				    wgpu::LoadOp::Clear;
				depth.depthStoreOp = attachment.depth_store == ex::StoreOperation::Store ?
				    wgpu::StoreOp::Store :
				    wgpu::StoreOp::Discard;
				depth.depthClearValue = clear.depth;
				auto const format = Texture(attachment.resource).GetFormat();
				if (format == wgpu::TextureFormat::Depth24PlusStencil8 ||
				    format == wgpu::TextureFormat::Depth32FloatStencil8) {
					depth.stencilLoadOp = attachment.stencil_load == ex::LoadOperation::Load ?
					    wgpu::LoadOp::Load :
					    wgpu::LoadOp::Clear;
					depth.stencilStoreOp = attachment.stencil_store == ex::StoreOperation::Store ?
					    wgpu::StoreOp::Store :
					    wgpu::StoreOp::Discard;
					depth.stencilClearValue = clear.stencil;
				}
			}
			wgpu::RenderPassDescriptor const desc{
			    .colorAttachmentCount = colors.size(),
			    .colorAttachments = colors.data(),
			    .depthStencilAttachment = cmd.depth_stencil ? &depth : nullptr
			};
			render = encoder.BeginRenderPass(&desc);
			auto const& area = cmd.area;
			render.SetViewport(
			    static_cast<float>(area.x),
			    static_cast<float>(area.y),
			    static_cast<float>(area.width),
			    static_cast<float>(area.height),
			    0,
			    1
			);
			render.SetScissorRect(
			    static_cast<std::uint32_t>(area.x),
			    static_cast<std::uint32_t>(area.y),
			    area.width,
			    area.height
			);
		}

		void operator()(ex::EndRendering const&) {
			render.End();
			render = nullptr;
			pipeline = nullptr;
		}

		void operator()(ex::BindPipeline const& cmd) {
			pipeline = &bindings.pipelines.at(cmd.pipeline);
			constants.clear();
			std::visit(
			    [&]<class T>(T const& handle) {
				    if constexpr (std::is_same_v<T, wgpu::RenderPipeline>) {
					    CheckStatus(
					        static_cast<bool>(render),
					        "WebGPU graphics bindings require an active render pass"
					    );
					    render.SetPipeline(handle);
				    } else {
					    CheckStatus(
					        !render,
					        "Cannot bind a WebGPU compute pipeline during rendering"
					    );
					    if (!compute) {
						    compute = encoder.BeginComputePass();
					    }
					    compute.SetPipeline(handle);
				    }
			    },
			    pipeline->Get()
			);
		}

		void operator()(ex::BindResourceGroup const& cmd) {
			auto const& group = bindings.resource_groups.at(cmd.group);
			if (!pipeline ||
			    !std::visit(
			        [&]<class T>(T const& handle) {
				        auto const* bound = std::get_if<T>(&pipeline->Get());
				        return bound && bound->Get() == handle.Get();
			        },
			        group.pipeline
			    )) {
				throw std::invalid_argument(
				    "WebGPU resource group does not match the bound pipeline"
				);
			}
			if (!cmd.additional_buffer_offsets.empty()) {
				throw std::invalid_argument(
				    "WebGPU automatic layouts do not allow dynamic buffer offsets"
				);
			}
			for (auto const& binding : group.groups) {
				if (render) {
					render.SetBindGroup(binding.space, binding.handle);
				} else {
					compute.SetBindGroup(binding.space, binding.handle);
				}
			}
		}

		void operator()(ex::SetPipelineConstants const& cmd) {
			CheckStatus(pipeline != nullptr, "WebGPU pipeline constants require a bound pipeline");
			pipeline->GetLayout().With([&](gpu::ProgramBindings const& program) {
				bool const immediate = pipeline->UsesNativeImmediates();
				program.modules.WithLayouts(SLANG_WGSL, [&](auto* layout, auto*) {
					using Category = slang::ParameterCategory;
					std::uint32_t slot = 0;
					bool const allocate = !immediate && constants.empty();
					for (unsigned i = 0; i < layout->getParameterCount(); ++i) {
						auto* variable = layout->getParameterByIndex(i);
						if (!fyuu_rhi::shader::HasCategory(variable, Category::PushConstantBuffer)) {
							continue;
						}
						auto* type = variable->getTypeLayout();
						auto* block = type->getElementTypeLayout();
						auto const size = (block ? block : type)->getSize(Category::Uniform);
						if (slot == cmd.slot &&
						    (cmd.offset > size || cmd.data.size() > size - cmd.offset)) {
							throw std::invalid_argument(
							    "WebGPU constant update exceeds the reflected range"
							);
						}
						if (allocate) {
							constants.emplace_back((size + 15) & ~std::size_t{15});
						}
						++slot;
					}
					if (cmd.slot >= slot) {
						throw std::out_of_range("Invalid WebGPU pipeline constant slot");
					}
				});
				if (immediate) {
					if (render) {
						render.SetImmediates(cmd.offset, cmd.data.data(), cmd.data.size());
					} else {
						compute.SetImmediates(cmd.offset, cmd.data.data(), cmd.data.size());
					}
					return;
				}
				std::ranges::copy(cmd.data, constants[cmd.slot].begin() + cmd.offset);
			});
		}

		/** @brief Each draw sees its own uniform snapshot, even when later writes overlap. */
		void BindConstants() {
			if (constants.empty()) {
				return;
			}
			std::vector<wgpu::BindGroupEntry> entries;
			for (auto const& data : constants) {
				wgpu::BufferDescriptor const desc{
				    .usage = wgpu::BufferUsage::Uniform,
				    .size = data.size(),
				    .mappedAtCreation = true
				};
				auto buffer = device->CreateBuffer(&desc);
				auto* mapped = buffer.GetMappedRange();
				CheckStatus(mapped != nullptr, "WebGPU uniform allocation failed");
				std::memcpy(mapped, data.data(), data.size());
				buffer.Unmap();
				entries.push_back(
				    {.binding = static_cast<std::uint32_t>(entries.size()),
					 .buffer = std::move(buffer),
					 .size = data.size()}
				);
			}
			pipeline->GetLayout().With([&](gpu::ProgramBindings const& program) {
				auto const space = static_cast<std::uint32_t>(program.layouts.size() - 1);
				wgpu::BindGroupDescriptor const desc{
				    .layout = program.layouts.at(space),
				    .entryCount = entries.size(),
				    .entries = entries.data()
				};
				auto group = device->CreateBindGroup(&desc);
				if (render) {
					render.SetBindGroup(space, group);
				} else {
					compute.SetBindGroup(space, group);
				}
			});
		}

		void operator()(ex::BindVertexBuffer const& cmd) {
			CheckStatus(static_cast<bool>(render), "WebGPU vertex binding requires rendering");
			render.SetVertexBuffer(cmd.slot, Buffer(cmd.resource), cmd.offset);
		}

		void operator()(ex::BindIndexBuffer const& cmd) {
			CheckStatus(static_cast<bool>(render), "WebGPU index binding requires rendering");
			render.SetIndexBuffer(
			    Buffer(cmd.resource),
			    cmd.type == ex::IndexType::Uint16 ? wgpu::IndexFormat::Uint16 :
			                                        wgpu::IndexFormat::Uint32,
			    cmd.offset
			);
		}

		void operator()(ex::Viewport const& cmd) {
			CheckStatus(static_cast<bool>(render), "WebGPU viewport requires rendering");
			if (cmd.clip_space == ex::ClipSpace::YDown) {
				throw std::invalid_argument("WebGPU requires YUp clip space");
			}
			render.SetViewport(
			    cmd.x,
			    cmd.y,
			    cmd.width,
			    cmd.height,
			    cmd.minimum_depth,
			    cmd.maximum_depth
			);
		}

		void operator()(ex::Scissor const& cmd) {
			CheckStatus(static_cast<bool>(render), "WebGPU scissor requires rendering");
			render.SetScissorRect(
			    static_cast<std::uint32_t>(cmd.x),
			    static_cast<std::uint32_t>(cmd.y),
			    cmd.width,
			    cmd.height
			);
		}

		void operator()(ex::Draw const& cmd) {
			CheckStatus(render && pipeline, "WebGPU draw requires a graphics pipeline");
			BindConstants();
			render.Draw(cmd.vertex_count, cmd.instance_count, cmd.first_vertex, cmd.first_instance);
		}

		void operator()(ex::DrawIndexed const& cmd) {
			CheckStatus(render && pipeline, "WebGPU indexed draw requires a graphics pipeline");
			BindConstants();
			render.DrawIndexed(
			    cmd.index_count,
			    cmd.instance_count,
			    cmd.first_index,
			    cmd.vertex_offset,
			    cmd.first_instance
			);
		}

		void operator()(ex::Dispatch const& cmd) {
			CheckStatus(compute && pipeline, "WebGPU dispatch requires a compute pipeline");
			BindConstants();
			compute.DispatchWorkgroups(cmd.group_count_x, cmd.group_count_y, cmd.group_count_z);
		}

		void operator()(ex::DrawMeshTasks const&) {
			throw std::invalid_argument("WebGPU does not support mesh shaders");
		}

		void operator()(ex::TraceRays const&) {
			throw std::invalid_argument("WebGPU does not support ray tracing");
		}

		void operator()(ex::BuildAccelerationStructure const&) {
			throw std::invalid_argument("WebGPU does not support acceleration structures");
		}

		void operator()(ex::Present const& cmd) {
			auto texture = Texture(cmd.source);
			auto& frame = frames.emplace_back(PreparePresentation(
			    device,
			    bindings.presentation_targets.at(cmd.target),
			    texture,
			    cmd
			));
			wgpu::Extent3D const size{texture.GetWidth(), texture.GetHeight(), 1};
			wgpu::TexelCopyTextureInfo const from{.texture = texture};
			if (frame.image.GetFormat() == texture.GetFormat() &&
			    (frame.image.GetUsage() & wgpu::TextureUsage::CopyDst)) {
				wgpu::TexelCopyTextureInfo const to{.texture = frame.image};
				encoder.CopyTextureToTexture(&from, &to, &size);
				return;
			}
			/** @brief A render pass converts channel order and sRGB encoding for the surface. */
			wgpu::TextureDescriptor const desc{
			    .usage = wgpu::TextureUsage::CopyDst | wgpu::TextureUsage::TextureBinding,
			    .size = size,
			    .format = texture.GetFormat()
			};
			wgpu::TexelCopyTextureInfo const sampled{.texture = device->CreateTexture(&desc)};
			encoder.CopyTextureToTexture(&from, &sampled, &size);
			static constexpr char s_blit[] = R"(
				@group(0) @binding(0) var image: texture_2d<f32>;
				@vertex fn vertex(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
					let corner = vec2f(f32((i << 1u) & 2u), f32(i & 2u));
					return vec4f(corner * 2.0 - 1.0, 0.0, 1.0);
				}
				@fragment fn fragment(@builtin(position) p: vec4f) -> @location(0) vec4f {
					return textureLoad(image, vec2i(p.xy), 0);
				}
				)";
			wgpu::ShaderSourceWGSL const code(wgpu::ShaderSourceWGSL::Init{.code = s_blit});
			wgpu::ShaderModuleDescriptor const shader_desc{.nextInChain = &code};
			auto shader = device->CreateShaderModule(&shader_desc);
			wgpu::ColorTargetState const color{.format = frame.image.GetFormat()};
			wgpu::FragmentState const fragment{
			    .module = shader,
			    .targetCount = 1,
			    .targets = &color
			};
			wgpu::RenderPipelineDescriptor const pipeline_desc{
			    .vertex = {.module = shader},
			    .fragment = &fragment
			};
			auto blit = device->CreateRenderPipeline(&pipeline_desc);
			wgpu::BindGroupEntry const entry{
			    .binding = 0,
			    .textureView = sampled.texture.CreateView()
			};
			wgpu::BindGroupDescriptor const group_desc{
			    .layout = blit.GetBindGroupLayout(0),
			    .entryCount = 1,
			    .entries = &entry
			};
			auto group = device->CreateBindGroup(&group_desc);
			wgpu::RenderPassColorAttachment const attachment{
			    .view = frame.image.CreateView(),
			    .loadOp = wgpu::LoadOp::Clear,
			    .storeOp = wgpu::StoreOp::Store
			};
			wgpu::RenderPassDescriptor const pass_desc{
			    .colorAttachmentCount = 1,
			    .colorAttachments = &attachment
			};
			auto pass = encoder.BeginRenderPass(&pass_desc);
			pass.SetPipeline(blit);
			pass.SetBindGroup(0, group);
			pass.Draw(3);
			pass.End();
		}
	};

	/** @brief Workers resolve command alternatives without touching JavaScript or Dawn handles. */
	struct PreparedCommand {
		ex::CommandRecord const* source;
		void (*Encode)(RecordCommand&, ex::CommandRecord const&);
		std::size_t upload_offset;
	};

	struct PreparedNode {
		ex::details::ExecutionNode const* node;
		std::vector<PreparedCommand> commands;
		std::size_t upload_size{};
	};

	void PrepareNode(PreparedNode& prepared) {
		auto const& node = *prepared.node;
		prepared.commands.reserve(node.commands.size());
		bool rendering = false;
		bool bound = false;
		for (auto const& command : node.commands) {
			std::visit(
			    [&]<class T>(T const& cmd) {
				    if constexpr (std::is_same_v<T, ex::BeginRendering>) {
					    rendering = true;
				    } else if constexpr (std::is_same_v<T, ex::EndRendering>) {
					    rendering = false;
					    bound = false;
				    } else if constexpr (std::is_same_v<T, ex::BindPipeline>) {
					    bound = true;
				    } else if constexpr (
				        std::is_same_v<T, ex::BindResourceGroup> ||
				        std::is_same_v<T, ex::SetPipelineConstants> ||
				        std::is_same_v<T, ex::Draw> || std::is_same_v<T, ex::DrawIndexed> ||
				        std::is_same_v<T, ex::Dispatch>
				    ) {
					    if (!bound) {
						    throw std::invalid_argument("WebGPU command requires a bound pipeline");
					    }
				    }
				    if constexpr (
				        std::is_same_v<T, ex::Draw> || std::is_same_v<T, ex::DrawIndexed>
				    ) {
					    if (!rendering) {
						    throw std::invalid_argument("WebGPU draw requires a render pass");
					    }
				    }
				    prepared.commands.push_back(
				        {&command,
						 [](RecordCommand& record, ex::CommandRecord const& source) {
					         record(std::get<T>(source));
				         },
						 prepared.upload_size}
				    );
				    if constexpr (std::is_same_v<T, ex::WriteBuffer>) {
					    if (cmd.data.size() >
						    (std::numeric_limits<std::size_t>::max)() - prepared.upload_size - 3) {
						    throw std::length_error("WebGPU staging buffer size overflow");
					    }
					    prepared.upload_size += (cmd.data.size() + 3) & ~std::size_t{3};
				    }
			    },
			    command
			);
		}
	}

#if defined(__EMSCRIPTEN__)
	/** @brief The owner retains each job through the final worker and GPU callbacks. */
	struct BrowserSubmission {
		ex::details::IOperation* operation;
		gpu::CommandScheduler const& scheduler;
		gpu::CommandExecutionBindings const& bindings;
		std::optional<ex::ReadbackOutput> output;
		std::vector<PreparedNode> nodes;
		std::vector<std::byte> bytes;
		wgpu::Buffer readback;
		std::atomic_size_t next{};
		std::atomic_size_t workers{};
		std::atomic_bool preparation_failed{};
		std::size_t pending{1};
		bool started{};
		bool stopped{};
		bool failed{};
	};

	static thread_local std::list<BrowserSubmission> s_submissions;

	/** @brief Detach before invoking a receiver that can destroy its scheduler and graph. */
	void CompleteSubmission(BrowserSubmission* job) noexcept {
		if (--job->pending) {
			return;
		}
		auto* operation = job->operation;
		auto bytes = std::move(job->bytes);
		bool const failed = job->failed;
		bool const stopped = job->stopped;
		bool const read = job->output.has_value();
		for (auto it = s_submissions.begin(); it != s_submissions.end(); ++it) {
			if (&*it == job) {
				s_submissions.erase(it);
				break;
			}
		}
		if (failed) {
			try {
				throw std::runtime_error("WebGPU command submission failed");
			} catch (...) {
				operation->SetError(std::current_exception());
			}
		} else if (stopped) {
			operation->SetStopped();
		} else if (read) {
			operation->SetValue(std::move(bytes));
		} else {
			operation->SetValue();
		}
	}
#endif

	/** @brief The operation owns all borrowed graph data until the single receiver notification. */
	struct ExecuteOperation {
		ex::details::IOperation* operation;
		gpu::CommandScheduler const& scheduler;
		gpu::CommandExecutionBindings const& bindings;
		std::span<ex::details::ExecutionBatch const> batches;
		std::optional<ex::ReadbackOutput> output;

#if defined(__EMSCRIPTEN__)
		BrowserSubmission* job;
#endif
		void operator()() const noexcept {
#if defined(__EMSCRIPTEN__)
			boost::scope::defer_guard finish{[&]() noexcept {
				CompleteSubmission(job);
			}};
#else
			std::vector<std::byte> bytes;
#endif
			bool stopped = false;
			try {
				if (operation->StopRequested()) {
#if defined(__EMSCRIPTEN__)
					job->stopped = true;
#else
					operation->SetStopped();
#endif
					return;
				}
#if defined(__EMSCRIPTEN__)
				auto const& nodes = job->nodes;
				CheckStatus(
				    !job->preparation_failed.load(),
				    "WebGPU worker command preparation failed"
				);
#else
				std::vector<PreparedNode> nodes;
				for (auto const& batch : batches) {
					for (auto const& node : batch.nodes) {
						nodes.push_back({&node});
					}
				}
				tbb::parallel_for(std::size_t{}, nodes.size(), [&](std::size_t index) {
					PrepareNode(nodes[index]);
				});
#endif
				for (auto const& resource : bindings.resources) {
					CheckStatus(
					    resource && resource.GetLogicalDevice() == scheduler,
					    "Invalid WebGPU command resource or device"
					);
				}
				for (auto const& view : bindings.views) {
					CheckStatus(
					    view && view.GetLogicalDevice() == scheduler,
					    "Invalid WebGPU command view or device"
					);
				}
				for (auto const& pipeline : bindings.pipelines) {
					CheckStatus(
					    pipeline && pipeline.GetLogicalDevice() == scheduler,
					    "Invalid WebGPU command pipeline or device"
					);
				}
				for (auto const& group : bindings.resource_groups) {
					CheckStatus(
					    group.device == scheduler,
					    "WebGPU resource group belongs to a different device"
					);
				}
				scheduler.WithDevice([&](wgpu::Device const& device) {
					static constexpr std::array s_filters{
					    wgpu::ErrorFilter::Internal,
					    wgpu::ErrorFilter::OutOfMemory,
					    wgpu::ErrorFilter::Validation
					};
					for (auto filter : s_filters) {
						device.PushErrorScope(filter);
					}
					std::size_t remaining = s_filters.size();
					boost::scope::defer_guard drain{[&]() noexcept {
						while (remaining) {
							--remaining;
							device.PopErrorScope(
							    wgpu::CallbackMode::AllowSpontaneous,
							    [](wgpu::PopErrorScopeStatus,
								   wgpu::ErrorType,
								   wgpu::StringView) noexcept {}
							);
						}
					}};
					RecordCommand record{scheduler, bindings, operation};
					wgpu::Buffer readback;
					if (output) {
						readback = record.Buffer(output->slot);
						CheckStatus(
						    static_cast<bool>(readback.GetUsage() & wgpu::BufferUsage::MapRead),
						    "WebGPU readback requires a DeviceReadback buffer"
						);
					}
					for (auto const& prepared : nodes) {
						/** @brief All device writes in this node share a single staging allocation. */
						if (prepared.upload_size) {
							wgpu::BufferDescriptor const desc{
							    .usage = wgpu::BufferUsage::CopySrc,
							    .size = prepared.upload_size,
							    .mappedAtCreation = true
							};
							record.upload = device.CreateBuffer(&desc);
							auto* mapped = static_cast<std::byte*>(record.upload.GetMappedRange());
							CheckStatus(mapped != nullptr, "WebGPU staging allocation failed");
							for (auto const& command : prepared.commands) {
								auto const* write = std::get_if<ex::WriteBuffer>(command.source);
								if (write && !write->data.empty()) {
									std::memcpy(
									    mapped + command.upload_offset,
									    write->data.data(),
									    write->data.size()
									);
								}
							}
							record.upload.Unmap();
						}
						for (auto const& command : prepared.commands) {
							record.upload_offset = command.upload_offset;
							command.Encode(record, *command.source);
						}
						record.EndCompute();
						record.pipeline = nullptr;
					}
					record.Submit();
					stopped = record.stopped;
#if defined(__EMSCRIPTEN__)
					if (stopped) {
						return;
					}
					/** @brief Pop every scope now so the next submission can start before GPU completion. */
					while (remaining) {
						--remaining;
						++job->pending;
						device.PopErrorScope(
						    wgpu::CallbackMode::AllowSpontaneous,
						    [](wgpu::PopErrorScopeStatus status,
							   wgpu::ErrorType type,
							   wgpu::StringView message,
							   BrowserSubmission* state) noexcept {
							    if (status != wgpu::PopErrorScopeStatus::Success ||
								    type != wgpu::ErrorType::NoError) {
								    state->failed = true;
								    state->scheduler.WriteLog(
								        fyuu_rhi::log::Level::Error,
								        std::string_view(message)
								    );
							    }
							    CompleteSubmission(state);
						    },
						    job
						);
					}
					++job->pending;
					record.queue.OnSubmittedWorkDone(
					    wgpu::CallbackMode::AllowSpontaneous,
					    [](wgpu::QueueWorkDoneStatus status,
						   wgpu::StringView,
						   BrowserSubmission* state) noexcept {
						    state->failed |= status != wgpu::QueueWorkDoneStatus::Success;
						    CompleteSubmission(state);
					    },
					    job
					);
					if (output) {
						job->bytes.resize(static_cast<std::size_t>(readback.GetSize()));
						job->readback = std::move(readback);
						++job->pending;
						job->readback.MapAsync(
						    wgpu::MapMode::Read,
						    0,
						    wgpu::kWholeMapSize,
						    wgpu::CallbackMode::AllowSpontaneous,
						    [](wgpu::MapAsyncStatus status,
							   wgpu::StringView,
							   BrowserSubmission* state) noexcept {
							    if (status == wgpu::MapAsyncStatus::Success) {
								    if (auto const* data = state->readback.GetConstMappedRange()) {
									    std::memcpy(state->bytes.data(), data, state->bytes.size());
								    } else {
									    state->failed = true;
								    }
								    state->readback.Unmap();
							    } else {
								    state->failed = true;
							    }
							    CompleteSubmission(state);
						    },
						    job
						);
					}
#else
					struct Result {
						std::string message;
						bool failed{};
					};
					Result result;
					while (remaining) {
						--remaining;
						auto future = device.PopErrorScope(
						    wgpu::CallbackMode::WaitAnyOnly,
						    [](wgpu::PopErrorScopeStatus status,
							   wgpu::ErrorType type,
							   wgpu::StringView message,
							   Result* state) noexcept {
							    if (status == wgpu::PopErrorScopeStatus::Success &&
								    type != wgpu::ErrorType::NoError && !state->failed) {
								    state->failed = true;
								    try {
									    state->message.assign(std::string_view(message));
								    } catch (...) {
									    /// @brief Keep the failure even when the diagnostic cannot be allocated.
								    }
							    }
						    },
						    &result
						);
						CheckStatus(
						    scheduler.GetInstance()->WaitAny(
						        future,
						        (std::numeric_limits<std::uint64_t>::max)()
						    ) == wgpu::WaitStatus::Success,
						    "WebGPU error scope wait failed"
						);
					}
					if (result.failed) {
						throw std::runtime_error(
						    result.message.empty() ? "WebGPU submission failed" : result.message
						);
					}
					if (!stopped && output) {
						bytes.resize(static_cast<std::size_t>(readback.GetSize()));
						MapBuffer(*scheduler.GetInstance(), readback, wgpu::MapMode::Read);
						boost::scope::defer_guard unmap{[&]() noexcept {
							readback.Unmap();
						}};
						auto const* data = readback.GetConstMappedRange();
						CheckStatus(data != nullptr, "Missing WebGPU readback range");
						std::memcpy(bytes.data(), data, bytes.size());
					}
#endif
				});
#if defined(__EMSCRIPTEN__)
				job->stopped = stopped;
			} catch (std::exception const& error) {
				scheduler.WriteLog(fyuu_rhi::log::Level::Error, error.what());
				job->failed = true;
			} catch (...) {
				job->failed = true;
			}
#else
			} catch (std::exception const& error) {
				scheduler.WriteLog(fyuu_rhi::log::Level::Error, error.what());
				operation->SetError(std::current_exception());
				return;
			} catch (...) {
				operation->SetError(std::current_exception());
				return;
			}
			if (stopped) {
				operation->SetStopped();
			} else if (output) {
				operation->SetValue(std::move(bytes));
			} else {
				operation->SetValue();
			}
#endif
		}
	};

#if defined(__EMSCRIPTEN__)
	/** @brief Only the WebGPU owner touches native handles. Worker results can finish out of order. */
	void RunReady() {
		static thread_local bool s_encoding{};
		if (s_encoding) {
			return;
		}
		s_encoding = true;
		boost::scope::defer_guard release{[]() noexcept {
			s_encoding = false;
		}};
		for (;;) {
			auto ready = std::ranges::find_if(s_submissions, [](BrowserSubmission const& job) {
				return !job.started && job.workers.load(std::memory_order_acquire) == 0;
			});
			if (ready == s_submissions.end()) {
				return;
			}
			ready->started = true;
			ExecuteOperation{
			    ready->operation,
			    ready->scheduler,
			    ready->bindings,
			    {},
			    ready->output,
			    &*ready
			}();
		}
	}

	void PrepareWorker(int address, int first) {
		auto* job = std::bit_cast<BrowserSubmission*>(address);
		/** @brief Acquire the node storage published before the owner dispatched this worker. */
		auto const published = job->workers.load(std::memory_order_acquire);
		if (!published) {
			return;
		}
		try {
			for (auto index = static_cast<std::size_t>(first); index < job->nodes.size();
			     index = job->next.fetch_add(1, std::memory_order_relaxed)) {
				PrepareNode(job->nodes[index]);
			}
		} catch (...) {
			job->preparation_failed.store(true, std::memory_order_relaxed);
		}
		if (job->workers.fetch_sub(1, std::memory_order_acq_rel) == 1) {
			emscripten_wasm_worker_post_function_v(EMSCRIPTEN_WASM_WORKER_ID_PARENT, RunReady);
		}
	}
#endif
} // namespace

namespace fyuu_rhi {
	void EnqueueOperation<webgpu::CommandScheduler, webgpu::CommandExecutionBindings>::operator()(
	    execution::details::IOperation* op,
	    webgpu::CommandScheduler const& scheduler,
	    webgpu::CommandExecutionBindings const& bindings,
	    std::span<execution::details::ExecutionBatch const> batches,
	    std::optional<execution::ReadbackOutput> const& output
	) const {
		if (!scheduler) {
			throw std::logic_error("Cannot submit with an empty WebGPU scheduler");
		}
#if defined(__EMSCRIPTEN__)
		static thread_local std::vector<emscripten_wasm_worker_t> s_workers;
		static thread_local std::size_t s_next_worker{};
		std::vector<PreparedNode> nodes;
		for (auto const& batch : batches) {
			for (auto const& node : batch.nodes) {
				nodes.push_back({&node});
			}
		}
		static constexpr std::size_t s_pool_size = 4;
		auto const count = std::clamp<std::size_t>(nodes.size(), 1, s_pool_size);
		s_workers.reserve(s_pool_size);
		while (s_workers.size() < s_pool_size) {
			auto worker = emscripten_malloc_wasm_worker(256 * 1024);
			CheckStatus(worker != 0, "WebGPU command worker creation failed");
			s_workers.push_back(worker);
		}
		auto& job = s_submissions.emplace_back(op, scheduler, bindings, output, std::move(nodes));
		job.next.store(count, std::memory_order_relaxed);
		job.workers.store(count, std::memory_order_release);
		for (std::size_t i = 0; i < count; ++i) {
			auto const worker = s_workers[s_next_worker++ % s_workers.size()];
			emscripten_wasm_worker_post_function_vii(
			    worker,
			    PrepareWorker,
			    std::bit_cast<int>(&job),
			    static_cast<int>(i)
			);
		}
#else
		tbb::this_task_arena::enqueue(ExecuteOperation{op, scheduler, bindings, batches, output});
#endif
	}
} // namespace fyuu_rhi
