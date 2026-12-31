module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#include <vector>
#include <map>

#include <algorithm>

#include <cstring>

#include <cstdint>
#include <type_traits>

#include <array>

#include <optional>
#include <variant>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#include <dispatch/dispatch.h>
#include <boost/scope/scope_exit.hpp>
#include <tbb/parallel_for.h>
#include <tbb/task_arena.h>
#endif // defined(__APPLE__)

module fyuu_rhi;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :resource_dispatching;
import :pipeline;
import :execution;
import :logical_device_dispatching;
import :execution_dispatching;
import :metal_shared_handle;
import :metal_instance;
import :metal_logical_device;
import :metal_resource;
import :metal_pipeline;
import :metal_execution;

namespace fyuu_rhi::metal {
	bool operator==(CommandScheduler const& lhs, CommandScheduler const& rhs) noexcept {
		return lhs.Get().get() == rhs.Get().get();
	}
} // namespace fyuu_rhi::metal

namespace {
	namespace ex = fyuu_rhi::execution;
	namespace metal = fyuu_rhi::metal;
	namespace pipeline = fyuu_rhi::pipeline;
	using Bits = fyuu_rhi::ResourceFlagBits;
	using Bindings = metal::CommandExecutionBindings;
	using Batch = ex::details::ExecutionBatch;
	using Device = metal::LogicalDevice;

	template <class T>
	void AppendCommandObject(std::vector<T>& objects, std::size_t index, T const& object) {
		if (index != objects.size()) {
			throw std::logic_error("Metal command binding index is out of order");
		}
		objects.emplace_back(object);
	}

	metal::Buffer GetBuffer(Bindings const& bindings, std::size_t index) {
		return std::visit(
		    []<class T>(T const& item) -> metal::Buffer {
			    if constexpr (std::is_same_v<T, metal::Buffer>) {
				    return item;
			    } else {
				    throw std::invalid_argument("Expected a Metal buffer");
			    }
		    },
		    bindings.resources.at(index)
		);
	}

	metal::Texture GetTexture(Bindings const& bindings, std::size_t index) {
		return std::visit(
		    []<class T>(T const& item) -> metal::Texture {
			    if constexpr (std::is_same_v<T, metal::Texture>) {
				    return item;
			    } else {
				    throw std::invalid_argument("Expected a Metal texture");
			    }
		    },
		    bindings.resources.at(index)
		);
	}

	metal::TextureView GetView(
	    Bindings const& bindings,
	    std::size_t index,
	    metal::Texture const& source,
	    ex::RenderArea const& area
	) {
		return std::visit(
		    [&]<class T>(T const& item) -> metal::TextureView {
			    if constexpr (std::is_same_v<T, metal::TextureView>) {
				    if (!(item.GetUsage() & T::Attachment) ||
					    item->parentTexture() != source.Get().get() || area.x < 0 || area.y < 0 ||
					    static_cast<std::size_t>(area.x) + area.width > item->width() ||
					    static_cast<std::size_t>(area.y) + area.height > item->height()) {
					    throw std::invalid_argument("Invalid Metal attachment view or render area");
				    }
				    return item;
			    } else {
				    throw std::invalid_argument("Expected a Metal attachment view");
			    }
		    },
		    bindings.views.at(index)
		);
	}

	void CheckRange(std::size_t capacity, std::size_t offset, std::size_t size) {
		if (!size || offset > capacity || size > capacity - offset) {
			throw std::out_of_range("Metal command range exceeds its resource");
		}
	}

	MTL::LoadAction LoadAction(ex::LoadOperation load) {
		switch (load) {
			case ex::LoadOperation::Load:
				return MTL::LoadActionLoad;
			case ex::LoadOperation::Discard:
				return MTL::LoadActionDontCare;
			default:
				return MTL::LoadActionClear;
		}
	}

	MTL::StoreAction StoreAction(ex::StoreOperation store, bool resolve = false) {
		if (resolve) {
			return store == ex::StoreOperation::Store ? MTL::StoreActionStoreAndMultisampleResolve :
			                                            MTL::StoreActionMultisampleResolve;
		}
		return store == ex::StoreOperation::Store ? MTL::StoreActionStore :
		                                            MTL::StoreActionDontCare;
	}

	MTL::RenderCommandEncoder* BeginRendering(
	    MTL::CommandBuffer* commands,
	    Bindings const& bindings,
	    ex::BeginRendering const& cmd
	) {
		if (cmd.colors.size() > 8) {
			throw std::invalid_argument("Too many Metal color attachments");
		}
		auto pass = NS::TransferPtr(MTL::RenderPassDescriptor::alloc()->init());
		if (!pass) {
			return nullptr;
		}
		for (std::size_t i = 0; i < cmd.colors.size(); ++i) {
			auto const& color = cmd.colors[i];
			auto texture = GetTexture(bindings, color.resource);
			auto view = GetView(bindings, color.view, texture, cmd.area);
			auto* target = pass->colorAttachments()->object(i);
			target->setTexture(view.Get().get());
			target->setLoadAction(LoadAction(color.load));
			target->setStoreAction(StoreAction(color.store, color.resolve_view.has_value()));
			auto const clear = color.load == ex::LoadOperation::ClearDefault ?
			    std::get<fyuu_rhi::ColorClearValue>(texture.GetClearValue()) :
			    color.clear;
			target->setClearColor(MTL::ClearColor{clear.red, clear.green, clear.blue, clear.alpha});
			if (color.resolve_view) {
				auto resolve = GetView(
				    bindings,
				    *color.resolve_view,
				    GetTexture(bindings, color.resolve_resource.value()),
				    cmd.area
				);
				if (view->sampleCount() <= 1 || resolve->sampleCount() != 1 ||
				    view->pixelFormat() != resolve->pixelFormat()) {
					throw std::invalid_argument("Invalid Metal multisample resolve");
				}
				target->setResolveTexture(resolve.Get().get());
			}
		}
		if (cmd.depth_stencil) {
			auto const& attachment = *cmd.depth_stencil;
			auto texture = GetTexture(bindings, attachment.resource);
			auto view = GetView(bindings, attachment.view, texture, cmd.area);
			auto const clear = std::get<fyuu_rhi::DepthStencilClearValue>(texture.GetClearValue());
			auto* depth = pass->depthAttachment();
			depth->setTexture(view.Get().get());
			depth->setLoadAction(LoadAction(attachment.depth_load));
			depth->setStoreAction(StoreAction(attachment.depth_store));
			depth->setClearDepth(
			    attachment.depth_load == ex::LoadOperation::ClearDefault ? clear.depth :
			                                                               attachment.clear_depth
			);
			auto const format = view->pixelFormat();
			if (!(view.GetUsage() & metal::TextureView::DepthOnly) &&
			    (format == MTL::PixelFormatDepth32Float_Stencil8 ||
			     format == MTL::PixelFormatDepth24Unorm_Stencil8)) {
				auto* stencil = pass->stencilAttachment();
				stencil->setTexture(view.Get().get());
				stencil->setLoadAction(LoadAction(attachment.stencil_load));
				stencil->setStoreAction(StoreAction(attachment.stencil_store));
				stencil->setClearStencil(
				    attachment.stencil_load == ex::LoadOperation::ClearDefault ?
				        clear.stencil :
				        attachment.clear_stencil
				);
			}
		}
		auto* encoder = commands->renderCommandEncoder(pass.get());
		if (!encoder) {
			return nullptr;
		}
		auto const& area = cmd.area;
		encoder->setViewport(
		    MTL::Viewport{
		        double(area.x),
		        double(area.y),
		        double(area.width),
		        double(area.height),
		        0,
		        1
		    }
		);
		encoder->setScissorRect(
		    MTL::ScissorRect{
		        static_cast<NS::UInteger>(area.x),
		        static_cast<NS::UInteger>(area.y),
		        area.width,
		        area.height
		    }
		);
		return encoder;
	}

	struct Encoding {
		MTL::RenderCommandEncoder* render{};
		MTL::ComputeCommandEncoder* compute{};
		metal::Layout const* layout{};
	};

	void UseResource(Encoding const& state, MTL::Resource* resource, bool writable) {
		MTL::ResourceUsage usage = MTL::ResourceUsageRead;
		if (writable) {
			usage |= MTL::ResourceUsageWrite;
		}
		if (state.compute) {
			state.compute->useResource(resource, usage);
		} else {
			state.render->useResource(
			    resource,
			    usage,
			    MTL::RenderStageVertex | MTL::RenderStageFragment
			);
		}
	}

	void BindBufferRange(
	    Encoding const& state,
	    MTL::Buffer* buffer,
	    std::size_t offset,
	    std::size_t size,
	    std::uint32_t slot
	) {
		CheckRange(buffer->length(), offset, size);
		if (slot >= 31 || offset % 4) {
			throw std::invalid_argument("Invalid Metal buffer slot or offset");
		}
		if (state.compute) {
			state.compute->setBuffer(buffer, offset, slot);
		} else {
			state.render->setVertexBuffer(buffer, offset, slot);
			state.render->setFragmentBuffer(buffer, offset, slot);
		}
	}

	void BindGroup(
	    Encoding const& state,
	    metal::ResourceGroup const& group,
	    ex::BindResourceGroup const& command
	) {
		if (!state.layout ||
		    !std::visit(
		        [&](auto const& item) {
			        return item.GetLayout().id == state.layout->id;
		        },
		        group.pipeline
		    )) {
			throw std::invalid_argument("Metal resource group does not match the bound pipeline");
		}
		auto device = state.layout->device.GetDevice();
		std::map<std::uint32_t, NS::SharedPtr<MTL::Buffer>> arguments;
		auto const& offsets = command.additional_buffer_offsets;
		std::size_t next = 0;
		for (auto const& binding : group.bindings) {
			auto const slot = binding.slot;
			std::span<std::byte> destination;
			if (binding.argument_size) {
				if (device->argumentBuffersSupport() != MTL::ArgumentBuffersTier2) {
					throw std::runtime_error(
					    "Metal parameter blocks require tier 2 argument buffers"
					);
				}
				auto& block = arguments[slot];
				if (!block) {
					block = NS::TransferPtr(
					    device->newBuffer(binding.argument_size, MTL::ResourceStorageModeShared)
					);
					if (!block) {
						state.layout->device.LogAndThrow(
						    nullptr,
						    "Metal argument buffer allocation"
						);
					}
					std::memset(block->contents(), 0, block->length());
				}
				CheckRange(block->length(), binding.offset, sizeof(std::uint64_t));
				destination = {
				    static_cast<std::byte*>(block->contents()) + binding.offset,
				    block->length() - binding.offset
				};
			}
			std::visit(
			    [&]<class T>(T const& item) {
				    if constexpr (std::is_same_v<T, metal::BufferView>) {
					    auto const extra = offsets.empty() ? 0 : offsets.at(next++);
					    CheckRange(
					        item.header.buffer->length(),
					        item.header.offset,
					        item.header.size
					    );
					    CheckRange(
					        item.header.buffer->length() - item.header.offset,
					        extra,
					        item.header.size
					    );
					    auto const offset = item.header.offset + extra;
					    if (destination.empty()) {
						    if (arguments.contains(slot)) {
							    throw std::invalid_argument(
							        "Overlapping Metal argument and buffer slots"
							    );
						    }
						    BindBufferRange(
						        state,
						        item.header.buffer.Get().get(),
						        offset,
						        item.header.size,
						        slot
						    );
					    } else {
						    auto address = item.header.buffer->gpuAddress() + offset;
						    std::memcpy(destination.data(), &address, sizeof(address));
						    UseResource(
						        state,
						        item.header.buffer.Get().get(),
						        item.header.usage & metal::BufferViewHeader::Storage
						    );
					    }
				    } else {
					    MTL::Texture* texture = nullptr;
					    MTL::SamplerState* sampler = nullptr;
					    bool writable = false;
					    if constexpr (std::is_same_v<T, metal::TextureView>) {
						    texture = item.Get().get();
						    writable = item.GetUsage() & metal::TextureView::Storage;
					    } else if constexpr (std::is_same_v<T, metal::Sampler>) {
						    sampler = item.Get().get();
					    } else {
						    texture = item.texture.Get().get();
						    sampler = item.sampler.Get().get();
					    }
					    if (!destination.empty()) {
						    if (texture) {
							    auto const id = texture->gpuResourceID();
							    std::memcpy(destination.data(), &id, sizeof(id));
							    destination = destination.subspan(sizeof(id));
							    UseResource(state, texture, writable);
						    }
						    if (sampler) {
							    auto const id = sampler->gpuResourceID();
							    CheckRange(destination.size(), 0, sizeof(id));
							    std::memcpy(destination.data(), &id, sizeof(id));
						    }
					    } else {
						    if (texture) {
							    if (state.compute) {
								    state.compute->setTexture(texture, slot);
							    } else {
								    state.render->setVertexTexture(texture, slot);
								    state.render->setFragmentTexture(texture, slot);
							    }
						    }
						    if (sampler) {
							    auto const index = texture ? binding.sampler_slot : slot;
							    if (state.compute) {
								    state.compute->setSamplerState(sampler, index);
							    } else {
								    state.render->setVertexSamplerState(sampler, index);
								    state.render->setFragmentSamplerState(sampler, index);
							    }
						    }
					    }
				    }
			    },
			    binding.value
			);
		}
		if (next != offsets.size()) {
			throw std::invalid_argument("Unexpected Metal dynamic buffer offsets");
		}
		for (auto const& [slot, block] : arguments) {
			BindBufferRange(state, block.get(), 0, block->length(), slot);
		}
	}

	void CheckRegion(MTL::Texture* texture, fyuu_rhi::TextureRegion const& region) {
		if (region.mip_level >= texture->mipmapLevelCount() || texture->sampleCount() != 1) {
			throw std::invalid_argument("Invalid Metal copy level or sample count");
		}
		auto const level = region.mip_level;
		auto const type = texture->textureType();
		auto const faces =
		    (type == MTL::TextureTypeCube || type == MTL::TextureTypeCubeArray) ? 6u : 1u;
		CheckRange(
		    texture->arrayLength() * faces,
		    region.base_array_layer,
		    region.array_layer_count
		);
		CheckRange(
		    std::max<NS::UInteger>(1, texture->width() >> level),
		    region.offset_x,
		    region.width
		);
		CheckRange(
		    std::max<NS::UInteger>(1, texture->height() >> level),
		    region.offset_y,
		    region.height
		);
		CheckRange(
		    std::max<NS::UInteger>(1, texture->depth() >> level),
		    region.offset_z,
		    region.depth
		);
	}

	template <class T>
	void CopyTexture(MTL::BlitCommandEncoder* blit, Bindings const& bindings, T const& cmd) {
		if constexpr (std::is_same_v<T, ex::CopyTexture>) {
			auto source = GetTexture(bindings, cmd.source);
			auto destination = GetTexture(bindings, cmd.destination);
			auto const& a = cmd.source_region;
			auto const& b = cmd.destination_region;
			CheckRegion(source.Get().get(), a);
			CheckRegion(destination.Get().get(), b);
			if (a.width != b.width || a.height != b.height || a.depth != b.depth ||
			    a.array_layer_count != b.array_layer_count ||
			    source->pixelFormat() != destination->pixelFormat()) {
				throw std::invalid_argument("Incompatible Metal texture copy regions");
			}
			for (std::size_t i = 0; i < a.array_layer_count; ++i) {
				blit->copyFromTexture(
				    source.Get().get(),
				    a.base_array_layer + i,
				    a.mip_level,
				    MTL::Origin{a.offset_x, a.offset_y, a.offset_z},
				    MTL::Size{a.width, a.height, a.depth},
				    destination.Get().get(),
				    b.base_array_layer + i,
				    b.mip_level,
				    MTL::Origin{b.offset_x, b.offset_y, b.offset_z}
				);
			}
		} else {
			constexpr bool upload = std::is_same_v<T, ex::CopyBufferToTexture>;
			auto buffer = GetBuffer(bindings, upload ? cmd.source : cmd.destination);
			auto texture = GetTexture(bindings, upload ? cmd.destination : cmd.source);
			fyuu_rhi::TextureRegion region;
			fyuu_rhi::TextureDataLayout layout;
			if constexpr (upload) {
				region = cmd.destination_region;
				layout = cmd.source_layout;
			} else {
				region = cmd.source_region;
				layout = cmd.destination_layout;
			}
			CheckRegion(texture.Get().get(), region);
			auto const row = static_cast<std::size_t>(layout.bytes_per_row);
			auto const image = row * layout.rows_per_image;
			auto const format = texture->pixelFormat();
			auto entry = metal::s_formats.begin();
			while (entry != metal::s_formats.end() && entry->second.native != format) {
				++entry;
			}
			if (entry == metal::s_formats.end()) {
				throw std::invalid_argument("Invalid Metal copy format");
			}
			auto bytes = entry->second.texel_bytes;
			std::size_t width = region.width, height = region.height;
			if (!bytes) {
				auto const flag = entry->first;
				if (flag >= Bits::Bc1Unorm && flag <= Bits::Bc7UnormSrgb) {
					width = (width + 3) / 4;
					height = (height + 3) / 4;
					bytes = (flag == Bits::Bc1Unorm || flag == Bits::Bc1UnormSrgb ||
					         flag == Bits::Bc4Unorm || flag == Bits::Bc4Snorm) ?
					    8 :
					    16;
				} else if (flag == Bits::D16Unorm) {
					bytes = 2;
				} else if (
				    flag == Bits::R10G10B10A2Unorm || flag == Bits::R10G10B10A2Uint ||
				    flag == Bits::R11G11B10Float || flag == Bits::R9G9B9E5SharedExp ||
				    flag == Bits::D32Float || flag == Bits::R8G8B8A8Srgb ||
				    flag == Bits::B8G8R8A8Srgb
				) {
					bytes = 4;
				} else {
					throw std::invalid_argument("Unsupported Metal buffer copy format");
				}
			}
			auto const count = std::size_t(region.array_layer_count) * region.depth;
			if (row < width * bytes || layout.rows_per_image < height ||
			    layout.offset > buffer->length() ||
			    count - 1 > (buffer->length() - layout.offset) / image) {
				throw std::invalid_argument("Invalid Metal texture copy footprint");
			}
			CheckRange(
			    buffer->length(),
			    layout.offset + (count - 1) * image,
			    (height - 1) * row + width * bytes
			);
			auto const origin = MTL::Origin{region.offset_x, region.offset_y, region.offset_z};
			auto const size = MTL::Size{region.width, region.height, region.depth};
			for (std::size_t i = 0; i < region.array_layer_count; ++i) {
				auto const offset = layout.offset + i * image;
				auto const slice = region.base_array_layer + i;
				if constexpr (upload) {
					blit->copyFromBuffer(
					    buffer.Get().get(),
					    offset,
					    row,
					    region.depth > 1 ? image : 0,
					    size,
					    texture.Get().get(),
					    slice,
					    region.mip_level,
					    origin
					);
				} else {
					blit->copyFromTexture(
					    texture.Get().get(),
					    slice,
					    region.mip_level,
					    origin,
					    size,
					    buffer.Get().get(),
					    offset,
					    row,
					    region.depth > 1 ? image : 0
					);
				}
			}
		}
	}

	void RecordNode(
	    MTL::CommandBuffer* commands,
	    Device const& scheduler,
	    Bindings const& bindings,
	    ex::details::ExecutionNode const& node
	) {
		Encoding state{};
		MTL::BlitCommandEncoder* blit = nullptr;
		metal::RenderLayout const* graphics = nullptr;
		metal::ComputeLayout const* compute = nullptr;
		ex::BindIndexBuffer const* indices = nullptr;
		std::map<std::uint32_t, std::vector<std::byte>> constants;
		boost::scope::scope_exit end_encoding{[&]() noexcept {
			if (state.render) {
				state.render->endEncoding();
			}
			if (state.compute) {
				state.compute->endEncoding();
			}
			if (blit) {
				blit->endEncoding();
			}
		}};
		for (auto const& command : node.commands) {
			std::visit(
			    [&]<class T>(T const& cmd) {
				    if constexpr (std::is_same_v<T, ex::BeginRendering>) {
					    if (state.compute) {
						    state.compute->endEncoding();
						    state = {};
						    compute = nullptr;
					    }
					    if (blit) {
						    blit->endEncoding();
						    blit = nullptr;
					    }
					    state.render = BeginRendering(commands, bindings, cmd);
					    if (!state.render) {
						    scheduler.LogAndThrow(
						        nullptr,
						        "MTL::CommandBuffer::renderCommandEncoder"
						    );
					    }
				    } else if constexpr (std::is_same_v<T, ex::EndRendering>) {
					    state.render->endEncoding();
					    state = {};
					    indices = nullptr;
					    graphics = nullptr;
				    } else if constexpr (std::is_same_v<T, ex::BindPipeline>) {
					    constants.clear();
					    std::visit(
					        [&]<class P>(P const& pipeline_state) {
						        auto const& layout = pipeline_state.GetLayout();
						        if (layout.device != scheduler) {
							        throw std::invalid_argument(
							            "Metal pipeline belongs to another device"
							        );
						        }
						        state.layout = &layout;
						        if constexpr (std::is_same_v<P, metal::RenderPipeline>) {
							        if (!state.render) {
								        throw std::invalid_argument(
								            "Metal graphics pipeline requires rendering"
								        );
							        }
							        graphics = &layout;
							        auto const& raster = layout.rasterization;
							        state.render->setRenderPipelineState(
							            pipeline_state.Get().get()
							        );
							        state.render->setDepthStencilState(
							            pipeline_state.GetDepthStencilState().get()
							        );
							        state.render->setFrontFacingWinding(
							            raster.front_face == pipeline::FrontFace::Clockwise ?
							                MTL::WindingClockwise :
							                MTL::WindingCounterClockwise
							        );
							        state.render->setCullMode(
							            raster.cull_mode == pipeline::CullMode::Back ?
							                MTL::CullModeBack :
							                raster.cull_mode == pipeline::CullMode::Front ?
							                MTL::CullModeFront :
							                MTL::CullModeNone
							        );
							        state.render->setDepthBias(
							            static_cast<float>(raster.depth_bias.constant),
							            raster.depth_bias.slope_scale,
							            raster.depth_bias.clamp
							        );
						        } else {
							        if (state.render) {
								        throw std::invalid_argument(
								            "Cannot bind Metal compute during rendering"
								        );
							        }
							        if (!state.compute) {
								        state.compute = commands->computeCommandEncoder();
							        }
							        if (!state.compute) {
								        scheduler.LogAndThrow(
								            nullptr,
								            "MTL::CommandBuffer::computeCommandEncoder"
								        );
							        }
							        compute = &layout;
							        state.compute->setComputePipelineState(
							            pipeline_state.Get().get()
							        );
						        }
					        },
					        bindings.pipelines.at(cmd.pipeline)
					    );
				    } else if constexpr (std::is_same_v<T, ex::BindResourceGroup>) {
					    BindGroup(state, bindings.resource_groups.at(cmd.group), cmd);
				    } else if constexpr (std::is_same_v<T, ex::SetPipelineConstants>) {
					    if (!state.layout) {
						    throw std::invalid_argument("Metal constants require a bound pipeline");
					    }
					    auto range = metal::GetConstantRange(*state.layout, cmd.slot);
					    CheckRange(range.size, cmd.offset, cmd.data.size());
					    auto& bytes = constants[cmd.slot];
					    bytes.resize(range.size);
					    std::memcpy(bytes.data() + cmd.offset, cmd.data.data(), cmd.data.size());
					    if (bytes.size() > 4096) {
						    auto buffer = NS::TransferPtr(scheduler.GetDevice()->newBuffer(
						        bytes.data(),
						        bytes.size(),
						        MTL::ResourceStorageModeShared
						    ));
						    if (!buffer) {
							    scheduler.LogAndThrow(
							        nullptr,
							        "Metal pipeline constants allocation"
							    );
						    }
						    BindBufferRange(state, buffer.get(), 0, bytes.size(), range.index);
					    } else if (state.compute) {
						    state.compute->setBytes(bytes.data(), bytes.size(), range.index);
					    } else {
						    state.render->setVertexBytes(bytes.data(), bytes.size(), range.index);
						    state.render->setFragmentBytes(bytes.data(), bytes.size(), range.index);
					    }
				    } else if constexpr (std::is_same_v<T, ex::Dispatch>) {
					    if (!compute) {
						    throw std::invalid_argument(
						        "Metal dispatch requires a compute pipeline"
						    );
					    }
					    state.compute->dispatchThreadgroups(
					        MTL::Size{cmd.group_count_x, cmd.group_count_y, cmd.group_count_z},
					        compute->threads
					    );
				    } else if constexpr (
				        std::is_same_v<T, ex::WriteBuffer> || std::is_same_v<T, ex::CopyBuffer> ||
				        std::is_same_v<T, ex::CopyTexture> ||
				        std::is_same_v<T, ex::CopyTextureToBuffer> ||
				        std::is_same_v<T, ex::CopyBufferToTexture>
				    ) {
					    if (!blit) {
						    blit = commands->blitCommandEncoder();
					    }
					    if (!blit) {
						    scheduler.LogAndThrow(
						        nullptr,
						        "MTL::CommandBuffer::blitCommandEncoder"
						    );
					    }
					    if constexpr (std::is_same_v<T, ex::WriteBuffer>) {
						    auto buffer = GetBuffer(bindings, cmd.resource);
						    CheckRange(buffer->length(), cmd.offset, cmd.data.size());
						    auto staging = NS::TransferPtr(scheduler.GetDevice()->newBuffer(
						        cmd.data.data(),
						        cmd.data.size(),
						        MTL::ResourceStorageModeShared
						    ));
						    if (!staging) {
							    scheduler.LogAndThrow(nullptr, "Metal upload allocation");
						    }
						    blit->copyFromBuffer(
						        staging.get(),
						        0,
						        buffer.Get().get(),
						        cmd.offset,
						        cmd.data.size()
						    );
					    } else if constexpr (std::is_same_v<T, ex::CopyBuffer>) {
						    auto source = GetBuffer(bindings, cmd.source);
						    auto destination = GetBuffer(bindings, cmd.destination);
						    CheckRange(source->length(), cmd.source_offset, cmd.size);
						    CheckRange(destination->length(), cmd.destination_offset, cmd.size);
						    blit->copyFromBuffer(
						        source.Get().get(),
						        cmd.source_offset,
						        destination.Get().get(),
						        cmd.destination_offset,
						        cmd.size
						    );
					    } else {
						    CopyTexture(blit, bindings, cmd);
					    }
				    } else if constexpr (
				        std::is_same_v<T, ex::Present> || std::is_same_v<T, ex::TraceRays> ||
				        std::is_same_v<T, ex::DrawMeshTasks> ||
				        std::is_same_v<T, ex::BuildAccelerationStructure>
				    ) {
					    throw std::logic_error(
					        "Metal presentation, mesh and ray tracing commands are not "
					        "implemented"
					    );
				    } else {
					    if (!state.render) {
						    throw std::invalid_argument("Metal command requires active rendering");
					    }
					    if constexpr (std::is_same_v<T, ex::Viewport>) {
						    if (cmd.clip_space == ex::ClipSpace::YDown) {
							    throw std::invalid_argument(
							        "Metal requires YUp or native clip space"
							    );
						    }
						    state.render->setViewport(
						        MTL::Viewport{
						            cmd.x,
						            cmd.y,
						            cmd.width,
						            cmd.height,
						            cmd.minimum_depth,
						            cmd.maximum_depth
						        }
						    );
					    } else if constexpr (std::is_same_v<T, ex::Scissor>) {
						    if (cmd.x < 0 || cmd.y < 0) {
							    throw std::invalid_argument("Negative Metal scissor origin");
						    }
						    state.render->setScissorRect(
						        MTL::ScissorRect{
						            static_cast<NS::UInteger>(cmd.x),
						            static_cast<NS::UInteger>(cmd.y),
						            cmd.width,
						            cmd.height
						        }
						    );
					    } else if constexpr (std::is_same_v<T, ex::BindVertexBuffer>) {
						    auto buffer = GetBuffer(bindings, cmd.resource);
						    if (cmd.slot >= 31 || cmd.offset >= buffer->length() ||
							    !buffer.GetFlags().Contains(Bits::VertexBuffer)) {
							    throw std::invalid_argument("Invalid Metal vertex buffer binding");
						    }
						    state.render->setVertexBuffer(
						        buffer.Get().get(),
						        cmd.offset,
						        30 - cmd.slot
						    );
					    } else if constexpr (std::is_same_v<T, ex::BindIndexBuffer>) {
						    indices = &cmd;
					    } else if constexpr (std::is_same_v<T, ex::Draw>) {
						    if (!graphics) {
							    throw std::invalid_argument(
							        "Metal draw requires a graphics pipeline"
							    );
						    }
						    state.render->drawPrimitives(
						        graphics->primitive,
						        cmd.first_vertex,
						        cmd.vertex_count,
						        cmd.instance_count,
						        cmd.first_instance
						    );
					    } else if constexpr (std::is_same_v<T, ex::DrawIndexed>) {
						    if (!graphics || !indices) {
							    throw std::invalid_argument(
							        "Metal indexed draw requires a pipeline and index buffer"
							    );
						    }
						    auto buffer = GetBuffer(bindings, indices->resource);
						    bool const small = indices->type == ex::IndexType::Uint16;
						    std::size_t const size = small ? 2 : 4;
						    if (!buffer.GetFlags().Contains(Bits::IndexBuffer) ||
							    indices->offset > buffer->length() || indices->offset % size) {
							    throw std::invalid_argument("Invalid Metal index buffer binding");
						    }
						    CheckRange(
						        (buffer->length() - indices->offset) / size,
						        cmd.first_index,
						        cmd.index_count
						    );
						    state.render->drawIndexedPrimitives(
						        graphics->primitive,
						        cmd.index_count,
						        small ? MTL::IndexTypeUInt16 : MTL::IndexTypeUInt32,
						        buffer.Get().get(),
						        indices->offset + size * cmd.first_index,
						        cmd.instance_count,
						        cmd.vertex_offset,
						        cmd.first_instance
						    );
					    }
				    }
			    },
			    command
			);
		}
	}

	struct Recorded {
		ex::details::ExecutionNode const* node;
		std::size_t batch;
		NS::SharedPtr<MTL::CommandBuffer> commands;
	};

	std::vector<std::byte> Finish(metal::Buffer& readback) {
		auto mapping = readback.BeginMap({});
		return {mapping.m_data.begin(), mapping.m_data.end()};
	}

	void Submit(
	    ex::details::IOperation* op,
	    Device const& scheduler,
	    Bindings const& bindings,
	    std::span<Batch const> batches,
	    metal::Buffer const& readback
	) {
		struct Cursor {
			std::size_t batch{};
			std::size_t node{};
			NS::SharedPtr<MTL::Event> event;
		};
		/**
		 * @brief Each queue signals its own event so a fast transfer cannot satisfy
		 * a wait for a draw. The same events cover every round of recording.
		 */
		std::array<Cursor, 3> queues{};
		std::size_t total = 0;
		for (std::size_t i = 0; i < batches.size(); ++i) {
			auto const& batch = batches[i];
			if (batch.queue == ex::QueueType::Present) {
				throw std::logic_error("Metal presentation is not implemented");
			}
			if (batch.nodes.empty()) {
				throw std::logic_error("Empty Metal batch");
			}
			total += batch.nodes.size();
			for (auto dependency : batch.dependencies) {
				if (dependency >= i) {
					throw std::logic_error("Invalid Metal batch dependency");
				}
				auto source = batches[dependency].queue;
				if (source != batch.queue) {
					auto& event = queues.at(static_cast<std::size_t>(source)).event;
					if (!event) {
						event = NS::TransferPtr(scheduler.GetDevice()->newEvent());
						if (!event) {
							scheduler.LogAndThrow(nullptr, "MTL::Device::newEvent");
						}
					}
				}
			}
		}
		/// @brief Callbacks can finish out of order. Each stores errors in its own submission slot.
		__block std::vector<NS::SharedPtr<MTL::CommandBuffer>> failures(total);
		auto group = dispatch_group_create();
		boost::scope::scope_exit release{[group]() noexcept {
			dispatch_release(group);
		}};
		auto target = dispatch_get_global_queue(QOS_CLASS_DEFAULT, 0);
		std::size_t submitted = 0;
		try {
			std::array<Recorded, 32> records{};
			while (submitted < total) {
				std::size_t count = 0;
				/// @brief Interleave ready queues while preserving submission order within each queue.
				while (count < records.size() && submitted + count < total) {
					auto before = count;
					for (std::size_t q = 0; q < queues.size() && count < records.size(); ++q) {
						auto& cursor = queues[q];
						while (
						    cursor.batch < batches.size() &&
						    static_cast<std::size_t>(batches[cursor.batch].queue) != q
						) {
							++cursor.batch;
						}
						if (cursor.batch == batches.size()) {
							continue;
						}
						auto const& batch = batches[cursor.batch];
						if (!cursor.node) {
							bool ready = true;
							for (auto dependency : batch.dependencies) {
								if (queues.at(static_cast<std::size_t>(batches[dependency].queue))
								        .batch <= dependency) {
									ready = false;
									break;
								}
							}
							if (!ready) {
								continue;
							}
						}
						records[count++] = {&batch.nodes[cursor.node++], cursor.batch, {}};
						if (cursor.node == batch.nodes.size()) {
							++cursor.batch;
							cursor.node = 0;
						}
					}
					if (count == before) {
						throw std::logic_error("Invalid Metal queue schedule");
					}
				}
				tbb::parallel_for(std::size_t{}, count, [&](std::size_t i) {
					auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
					auto& record = records[i];
					auto const& batch = batches[record.batch];
					auto commands = NS::RetainPtr(scheduler.GetQueue(batch.queue)->commandBuffer());
					if (!commands) {
						scheduler.LogAndThrow(nullptr, "MTL::CommandQueue::commandBuffer");
					}
					if (record.node == &batch.nodes.front()) {
						for (auto dependency : batch.dependencies) {
							auto source = batches[dependency].queue;
							if (source != batch.queue) {
								commands->encodeWait(
								    queues.at(static_cast<std::size_t>(source)).event.get(),
								    dependency + 1
								);
							}
						}
					}
					RecordNode(commands.get(), scheduler, bindings, *record.node);
					auto const& event = queues.at(static_cast<std::size_t>(batch.queue)).event;
					if (event && record.node == &batch.nodes.back()) {
						commands->encodeSignalEvent(event.get(), record.batch + 1);
					}
					record.commands = std::move(commands);
				});
				if (!submitted && op->StopRequested()) {
					op->SetStopped();
					return;
				}
				for (std::size_t i = 0; i < count; ++i) {
					auto const index = submitted++;
					auto commands = std::move(records[i].commands);
					dispatch_group_enter(group);
					commands->addCompletedHandler(^(MTL::CommandBuffer* completed) {
					  if (completed->status() != MTL::CommandBufferStatusCompleted) {
						  failures[index] = NS::RetainPtr(completed);
					  }
					  dispatch_group_leave(group);
					});
					commands->commit();
				}
			}
		} catch (...) {
			/// @brief Earlier commands may still use the graph. The error callback can release it.
			auto error = std::current_exception();
			dispatch_group_notify(group, target, ^{
			  op->SetError(error);
			});
			return;
		}
		auto device = scheduler;
		auto output = readback;
		/// @brief Once every queue has finished, read the result and notify the receiver once.
		dispatch_group_notify(group, target, ^{
		  try {
			  auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
			  for (auto const& failed : failures) {
				  if (failed) {
					  device.LogAndThrow(failed->error(), "Metal command execution");
				  }
			  }
			  if (output) {
				  auto buffer = output;
				  op->SetValue(Finish(buffer));
			  } else {
				  op->SetValue();
			  }
		  } catch (...) {
			  op->SetError(std::current_exception());
		  }
		});
	}

	struct ExecuteOperation {
		ex::details::IOperation* op;
		Device scheduler;
		Bindings const& bindings;
		std::span<Batch const> batches;
		std::optional<ex::ReadbackOutput> output;

		void operator()() const noexcept {
			try {
				if (op->StopRequested()) {
					op->SetStopped();
					return;
				}
				auto pool = NS::TransferPtr(NS::AutoreleasePool::alloc()->init());
				for (auto const& resource : bindings.resources) {
					if (!std::visit(
					        [&](auto const& item) {
						        return item.GetLogicalDevice() == scheduler;
					        },
					        resource
					    )) {
						throw std::invalid_argument(
						    "Metal command resource belongs to another device"
						);
					}
				}
				auto readback = output ? GetBuffer(bindings, output->slot) : metal::Buffer{};
				if (output && !readback.GetFlags().Contains(Bits::DeviceReadback)) {
					throw std::invalid_argument("Metal readback requires a DeviceReadback buffer");
				}
				Submit(op, scheduler, bindings, batches, readback);
			} catch (...) {
				op->SetError(std::current_exception());
			}
		}
	};
} // namespace

namespace fyuu_rhi {
	metal::CommandScheduler CreateScheduler<metal::LogicalDevice>::operator()() const {
		return logical_device;
	}

	void AppendCommandBinding<metal::CommandExecutionBindings, metal::Resource>::operator()(
	    std::size_t index,
	    metal::Resource const& object
	) const {
		AppendCommandObject(bindings.resources, index, object);
	}

	void AppendCommandBinding<metal::CommandExecutionBindings, metal::View>::operator()(
	    std::size_t index,
	    metal::View const& object
	) const {
		AppendCommandObject(bindings.views, index, object);
	}

	void AppendCommandBinding<metal::CommandExecutionBindings, metal::Pipeline>::operator()(
	    std::size_t index,
	    metal::Pipeline const& object
	) const {
		AppendCommandObject(bindings.pipelines, index, object);
	}

	void AppendCommandBinding<metal::CommandExecutionBindings, metal::ResourceGroup>::operator()(
	    std::size_t index,
	    metal::ResourceGroup const& object
	) const {
		AppendCommandObject(bindings.resource_groups, index, object);
	}

	void EnqueueOperation<metal::CommandScheduler, metal::CommandExecutionBindings>::operator()(
	    execution::details::IOperation* op,
	    metal::CommandScheduler const& scheduler,
	    metal::CommandExecutionBindings const& bindings,
	    std::span<execution::details::ExecutionBatch const> batches,
	    std::optional<execution::ReadbackOutput> const& output
	) const {
		if (!scheduler) {
			throw std::logic_error("Cannot submit with an empty Metal scheduler");
		}
		tbb::this_task_arena::enqueue(ExecuteOperation{op, scheduler, bindings, batches, output});
	}
} // namespace fyuu_rhi
#endif // defined(__APPLE__)
