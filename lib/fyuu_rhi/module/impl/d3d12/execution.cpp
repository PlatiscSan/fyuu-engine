module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>

#include <climits>

#include <tuple>
#include <type_traits>

#include <atomic>

#include <optional>
#include <variant>

#include <source_location>

#include <span>

#include <coroutine>
#endif // !defined(__cpp_lib_modules)
#include <boost/container_hash/hash.hpp>
#include <Windows.h>
#include <directx/d3d12.h>
#include <directx/d3dx12_property_format_table.h>
#include <wrl.h>
#include <D3D12MemAlloc.h>
#include <winrt/base.h>
#include <tbb/parallel_for.h>
#include <tbb/task_arena.h>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)

module fyuu_rhi;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :execution;
import :execution_dispatching;
import :logical_device_dispatching;
import :d3d12_execution;
import :cache_lru;
import :d3d12_logical_device;
import :resource;
import :d3d12_pipeline;
import :d3d12_resource;
import :d3d12_utility;

namespace {
	using DeviceContext = fyuu_rhi::d3d12::ID3D12DeviceContext;

	/** @brief Logs validation failures before throwing the requested standard exception. */
	template <class Error>
	[[noreturn]] void RejectExecution(
	    DeviceContext* context,
	    char const* message,
	    std::source_location const& location = std::source_location::current()
	) {
		context->WriteLog(fyuu_rhi::log::Level::Error, message, location);
		throw Error(message);
	}

	using fyuu_rhi::execution::AccessMode;
	using fyuu_rhi::execution::QueueType;
	using fyuu_rhi::execution::ResourceUsage;

	using fyuu_rhi::d3d12::ICommandQueue;

	D3D12_COMMAND_LIST_TYPE ListType(DeviceContext* context, QueueType queue) {
		switch (queue) {
			case QueueType::Graphics:
			case QueueType::Present:
				return D3D12_COMMAND_LIST_TYPE_DIRECT;
			case QueueType::Compute:
				return D3D12_COMMAND_LIST_TYPE_COMPUTE;
			case QueueType::Transfer:
				return D3D12_COMMAND_LIST_TYPE_COPY;
		}
		RejectExecution<std::invalid_argument>(context, "Unknown D3D12 queue type");
	}

	D3D12_RESOURCE_STATES State(
	    DeviceContext* context,
	    ResourceUsage usage,
	    AccessMode mode,
	    QueueType queue
	) {
		using enum ResourceUsage;
		auto const Has = [usage](ResourceUsage role) {
			return HasUsage(usage, role);
		};
		if (Has(AccelerationStructure)) {
			return D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
		}
		if (Has(ColorAttachment)) {
			return D3D12_RESOURCE_STATE_RENDER_TARGET;
		}
		if (Has(DepthStencilAttachment) && mode != AccessMode::Read) {
			return D3D12_RESOURCE_STATE_DEPTH_WRITE;
		}
		if (Has(Storage) && mode != AccessMode::Read) {
			return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
		}
		if (Has(CopyDestination)) {
			return D3D12_RESOURCE_STATE_COPY_DEST;
		}
		if (Has(ResolveDestination)) {
			return D3D12_RESOURCE_STATE_RESOLVE_DEST;
		}
		auto state = D3D12_RESOURCE_STATE_COMMON;
		if (Has(DepthStencilAttachment)) {
			state |= D3D12_RESOURCE_STATE_DEPTH_READ;
		}
		if (Has(Sampled) || Has(Storage)) {
			state |= D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
			if (ListType(context, queue) == D3D12_COMMAND_LIST_TYPE_DIRECT) {
				state |= D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			}
		}
		if (Has(AccelerationStructureInput)) {
			state |= D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
		}
		if (Has(Uniform) || Has(VertexBuffer)) {
			state |= D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
		}
		if (Has(IndexBuffer)) {
			state |= D3D12_RESOURCE_STATE_INDEX_BUFFER;
		}
		if (Has(Indirect)) {
			state |= D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
		}
		if (Has(CopySource) || Has(PresentationSource)) {
			state |= D3D12_RESOURCE_STATE_COPY_SOURCE;
		}
		if (Has(ResolveSource)) {
			state |= D3D12_RESOURCE_STATE_RESOLVE_SOURCE;
		}
		return state;
	}

	/** @brief Transfer ownership through COMMON when changing queue types. */
	void RecordBarrier(
	    ID3D12GraphicsCommandList* commands,
	    fyuu_rhi::d3d12::CommandExecutionBindings const& bindings,
	    std::span<fyuu_rhi::execution::details::ExecutionBatch const> batches,
	    fyuu_rhi::execution::details::ExecutionBarrier const& barrier,
	    bool release
	) {
		auto const& binding = bindings.resources.at(barrier.resource);
		auto* context = binding.logical_device.Get();
		auto* resource = binding.allocation->GetResource();
		auto const source = batches[barrier.source_batch].queue;
		auto const destination = batches[barrier.destination_batch].queue;
		auto before = State(context, barrier.source_usage, barrier.source_mode, source);
		auto after =
		    State(context, barrier.destination_usage, barrier.destination_mode, destination);
		D3D12_RESOURCE_BARRIER native{};
		if (before == after &&
		    (before == D3D12_RESOURCE_STATE_UNORDERED_ACCESS ||
		     before == D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE)) {
			if (!release) {
				native.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
				native.UAV.pResource = resource;
				commands->ResourceBarrier(1, &native);
			}
			return;
		}
		if (before == D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE ||
		    after == D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE) {
			RejectExecution<std::invalid_argument>(
			    context,
			    "D3D12 acceleration structure state cannot change"
			);
		}
		if (source != destination) {
			if (release) {
				after = D3D12_RESOURCE_STATE_COMMON;
			} else {
				before = D3D12_RESOURCE_STATE_COMMON;
			}
		}
		if (before == after) {
			return;
		}
		auto const desc = resource->GetDesc();
		if (desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER) {
			D3D12_HEAP_PROPERTIES heap{};
			if (HRESULT const hr = resource->GetHeapProperties(&heap, nullptr); FAILED(hr)) {
				context->LogAndThrow(hr, "GetHeapProperties");
			}
			if (heap.Type == D3D12_HEAP_TYPE_UPLOAD || heap.Type == D3D12_HEAP_TYPE_READBACK) {
				return;
			}
		}
		native.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		native.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
		std::visit(
		    [&](auto const& range) {
			    using Range = std::remove_cvref_t<decltype(range)>;
			    if constexpr (std::is_same_v<Range, fyuu_rhi::execution::TextureRange>) {
				    UINT const layers = desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ?
				        1u :
				        desc.DepthOrArraySize;
				    if (desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER ||
					    range.base_mip_level >= desc.MipLevels ||
					    range.mip_level_count > desc.MipLevels - range.base_mip_level ||
					    range.base_array_layer >= layers ||
					    range.array_layer_count > layers - range.base_array_layer) {
					    RejectExecution<std::out_of_range>(
					        context,
					        "D3D12 barrier texture range exceeds the resource"
					    );
				    }
				    auto key = std::tuple{context->GetDeviceID(), desc.Format};
				    using Key = decltype(key);
				    static thread_local fyuu_rhi::cache::
				        QueryCache<Key, UINT8, 64u, boost::hash<Key>>
				            s_plane_count;
				    auto const CreatePlaneCount = [&]() {
					    D3D12_FEATURE_DATA_FORMAT_INFO info{desc.Format};
					    if (HRESULT const hr = context->GetDevice()->CheckFeatureSupport(
					            D3D12_FEATURE_FORMAT_INFO,
					            &info,
					            sizeof(info)
					        );
						    FAILED(hr)) {
						    context->LogAndThrow(hr, "CheckFeatureSupport");
					    }
					    return info.PlaneCount;
				    };
				    auto const plane_count = s_plane_count.GetOrCreate(key, CreatePlaneCount);
				    for (UINT plane = 0; plane < plane_count; ++plane) {
					    for (UINT layer = 0; layer < range.array_layer_count; ++layer) {
						    for (UINT mip = 0; mip < range.mip_level_count; ++mip) {
							    native.Transition.Subresource = range.base_mip_level + mip +
							        (range.base_array_layer + layer + plane * layers) *
							            desc.MipLevels;
							    commands->ResourceBarrier(1, &native);
						    }
					    }
				    }
			    } else {
				    if constexpr (std::is_same_v<Range, fyuu_rhi::execution::BufferRange>) {
					    if (desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
						    range.offset != 0 || range.size != desc.Width) {
						    RejectExecution<std::invalid_argument>(
						        context,
						        "D3D12 legacy transitions require the entire buffer"
						    );
					    }
				    }
				    commands->ResourceBarrier(1, &native);
			    }
		    },
		    barrier.range
		);
	}

	using Microsoft::WRL::ComPtr;

	template <class T>
	ComPtr<T> PrivateObject(DeviceContext* context, ID3D12Object* owner, GUID const& key) {
		ComPtr<T> result;
		UINT bytes = sizeof(T*);
		if (HRESULT const hr = owner->GetPrivateData(key, &bytes, result.GetAddressOf());
		    FAILED(hr)) {
			context->LogAndThrow(hr, "GetPrivateData");
		}
		if (!result) {
			RejectExecution<std::logic_error>(context, "Missing D3D12 command dependency");
		}
		return result;
	}

	template <class T>
	T PrivateValue(DeviceContext* context, ID3D12Object* owner, GUID const& key) {
		T value{};
		UINT bytes = sizeof(T);
		if (HRESULT const hr = owner->GetPrivateData(key, &bytes, &value); FAILED(hr)) {
			context->LogAndThrow(hr, "GetPrivateData");
		}
		return value;
	}

	D3D12_RECT Rectangle(DeviceContext* context, auto const& region) {
		auto const right = static_cast<INT64>(region.x) + region.width;
		auto const bottom = static_cast<INT64>(region.y) + region.height;
		if (right > LONG_MAX || bottom > LONG_MAX) {
			RejectExecution<std::out_of_range>(context, "D3D12 rectangle exceeds LONG coordinates");
		}
		return {region.x, region.y, static_cast<LONG>(right), static_cast<LONG>(bottom)};
	}

	UINT BufferBytes(DeviceContext* context, ID3D12Resource* buffer, UINT64 offset) {
		auto const desc = buffer->GetDesc();
		if (desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER || offset >= desc.Width) {
			RejectExecution<std::out_of_range>(context, "Invalid D3D12 buffer offset");
		}
		return static_cast<UINT>(std::min<UINT64>(desc.Width - offset, UINT_MAX));
	}

	/** @brief A texture subresource selects one mip and one array layer, including all depth slices. */
	D3D12_TEXTURE_COPY_LOCATION TextureLocation(
	    DeviceContext* context,
	    ID3D12Resource* resource,
	    fyuu_rhi::TextureRegion const& region,
	    UINT layer
	) {
		auto const desc = resource->GetDesc();
		auto const volume = desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D;
		UINT const layers = volume ? 1u : desc.DepthOrArraySize;
		auto const mip = region.mip_level;
		if (desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER || mip >= desc.MipLevels ||
		    region.base_array_layer >= layers ||
		    region.array_layer_count > layers - region.base_array_layer ||
		    UINT64{region.offset_x} + region.width > std::max<UINT64>(1, desc.Width >> mip) ||
		    UINT64{region.offset_y} + region.height > std::max<UINT>(1, desc.Height >> mip) ||
		    UINT64{region.offset_z} + region.depth >
		        (volume ? std::max<UINT>(1, desc.DepthOrArraySize >> mip) : 1u)) {
			RejectExecution<std::out_of_range>(
			    context,
			    "D3D12 texture copy exceeds the subresource"
			);
		}
		return {
		    .pResource = resource,
		    .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
		    .SubresourceIndex = mip + (region.base_array_layer + layer) * desc.MipLevels
		};
	}

	D3D12_BOX CopyBox(fyuu_rhi::TextureRegion const& region) {
		return {
		    region.offset_x,
		    region.offset_y,
		    region.offset_z,
		    region.offset_x + region.width,
		    region.offset_y + region.height,
		    region.offset_z + region.depth
		};
	}

	/** @brief Only the recording of this batch mutates its command list and binding state. */
	struct RecordCommand {
		fyuu_rhi::d3d12::ID3D12DeviceContext* context;
		ID3D12GraphicsCommandList* commands;
		fyuu_rhi::d3d12::CommandExecutionBindings const& bindings;
		fyuu_rhi::execution::details::ExecutionNode const& node;
		std::vector<fyuu_rhi::d3d12::ResourceGroup::Table>& dynamic_tables;
		fyuu_rhi::d3d12::Pipeline const* pipeline = nullptr;
		fyuu_rhi::execution::BeginRendering const* rendering = nullptr;
		ComPtr<ID3D12RootSignature> root;

		ID3D12Resource* Resource(std::size_t index) const {
			return bindings.resources.at(index).allocation->GetResource();
		}

		template <class T> ComPtr<T> CommandInterface() const {
			ComPtr<T> result;
			if (HRESULT const hr = commands->QueryInterface(IID_PPV_ARGS(&result)); FAILED(hr)) {
				context->LogAndThrow(hr, "QueryInterface");
			}
			return result;
		}

		D3D12_CPU_DESCRIPTOR_HANDLE Attachment(
		    std::size_t resource,
		    std::size_t view,
		    fyuu_rhi::d3d12::DescriptorType type
		) const {
			auto const& target = bindings.views.at(view);
			auto* descriptor = target.descriptors->Find(type);
			if (!descriptor || target.allocation->GetResource() != Resource(resource)) {
				RejectExecution<std::invalid_argument>(
				    context,
				    "D3D12 attachment view does not match its resource"
				);
			}
			return descriptor->GetHostHandle();
		}

		/** @brief Discard only a writable attachment range identified by the node.
		 * @note Keep contents when the view cannot be isolated from other subresources.
		 */
		void DiscardAttachment(
		    std::size_t resource,
		    ResourceUsage usage,
		    UINT plane,
		    D3D12_RECT const& rect
		) const {
			using fyuu_rhi::execution::ResourceAccess;
			using fyuu_rhi::execution::TextureRange;
			auto* texture = Resource(resource);
			auto const desc = texture->GetDesc();
			if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D) {
				return;
			}
			if (plane == 1 && desc.Format != DXGI_FORMAT_D24_UNORM_S8_UINT &&
			    desc.Format != DXGI_FORMAT_R24G8_TYPELESS &&
			    desc.Format != DXGI_FORMAT_D32_FLOAT_S8X24_UINT &&
			    desc.Format != DXGI_FORMAT_R32G8X24_TYPELESS) {
				return;
			}
			ResourceAccess const* selected = nullptr;
			for (auto const& access : node.accesses) {
				if (access.resource != resource || !HasUsage(access.usage, usage)) {
					continue;
				}
				if (selected || access.mode == AccessMode::Read) {
					return;
				}
				selected = &access;
			}
			if (!selected) {
				return;
			}
			auto const range = std::visit(
			    [&]<class T>(T const& value) -> TextureRange {
				    if constexpr (std::is_same_v<T, TextureRange>) {
					    return value;
				    } else {
					    if constexpr (std::is_same_v<T, std::monostate>) {
						    if (desc.MipLevels == 1 && desc.DepthOrArraySize == 1) {
							    return {0, 1, 0, 1};
						    }
					    }
					    return {};
				    }
			    },
			    selected->range
			);
			if (range.mip_level_count != 1 || !range.array_layer_count) {
				return;
			}
			auto const mip = range.base_mip_level;
			if (mip >= desc.MipLevels || range.base_array_layer >= desc.DepthOrArraySize ||
			    range.array_layer_count > desc.DepthOrArraySize - range.base_array_layer ||
			    static_cast<UINT64>(rect.right) > std::max<UINT64>(1, desc.Width >> mip) ||
			    static_cast<UINT>(rect.bottom) > std::max<UINT>(1, desc.Height >> mip)) {
				RejectExecution<std::out_of_range>(
				    context,
				    "D3D12 discard region exceeds the attachment"
				);
			}
			for (UINT layer = 0; layer < range.array_layer_count; ++layer) {
				UINT const subresource = mip +
				    desc.MipLevels *
				        (range.base_array_layer + layer + plane * desc.DepthOrArraySize);
				D3D12_DISCARD_REGION const region{1, &rect, subresource, 1};
				commands->DiscardResource(texture, &region);
			}
		}

		void operator()(fyuu_rhi::execution::BeginRendering const& cmd) {
			using fyuu_rhi::d3d12::DescriptorType;
			using fyuu_rhi::execution::LoadOperation;
			if (rendering || cmd.colors.size() > D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT) {
				RejectExecution<std::invalid_argument>(context, "Invalid D3D12 rendering scope");
			}
			rendering = &cmd;
			D3D12_CPU_DESCRIPTOR_HANDLE targets[D3D12_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
			UINT count = 0;
			auto const rect = Rectangle(context, cmd.area);
			for (auto const& color : cmd.colors) {
				auto handle = Attachment(color.resource, color.view, DescriptorType::RTV);
				targets[count++] = handle;
				if (color.load == LoadOperation::Discard) {
					DiscardAttachment(color.resource, ResourceUsage::ColorAttachment, 0, rect);
				} else if (
				    color.load == LoadOperation::Clear || color.load == LoadOperation::ClearDefault
				) {
					auto const clear = color.load == LoadOperation::Clear ?
					    color.clear :
					    PrivateValue<fyuu_rhi::ColorClearValue>(
					        context,
					        Resource(color.resource),
					        fyuu_rhi::d3d12::s_color_clear_data_key
					    );
					float const values[]{clear.red, clear.green, clear.blue, clear.alpha};
					commands->ClearRenderTargetView(handle, values, 1, &rect);
				}
			}
			D3D12_CPU_DESCRIPTOR_HANDLE depth{};
			if (cmd.depth_stencil) {
				auto const& ds = *cmd.depth_stencil;
				depth = Attachment(ds.resource, ds.view, DescriptorType::DSV);
				if (ds.depth_load == LoadOperation::Discard) {
					DiscardAttachment(ds.resource, ResourceUsage::DepthStencilAttachment, 0, rect);
				}
				if (ds.stencil_load == LoadOperation::Discard) {
					DiscardAttachment(ds.resource, ResourceUsage::DepthStencilAttachment, 1, rect);
				}
				fyuu_rhi::DepthStencilClearValue defaults{};
				if (ds.depth_load == LoadOperation::ClearDefault ||
				    ds.stencil_load == LoadOperation::ClearDefault) {
					defaults = PrivateValue<fyuu_rhi::DepthStencilClearValue>(
					    context,
					    Resource(ds.resource),
					    fyuu_rhi::d3d12::s_depth_stencil_clear_data_key
					);
				}
				D3D12_CLEAR_FLAGS flags{};
				if (ds.depth_load == LoadOperation::Clear ||
				    ds.depth_load == LoadOperation::ClearDefault) {
					flags |= D3D12_CLEAR_FLAG_DEPTH;
				}
				if (ds.stencil_load == LoadOperation::Clear ||
				    ds.stencil_load == LoadOperation::ClearDefault) {
					flags |= D3D12_CLEAR_FLAG_STENCIL;
				}
				if (flags) {
					commands->ClearDepthStencilView(
					    depth,
					    flags,
					    ds.depth_load == LoadOperation::ClearDefault ? defaults.depth :
					                                                   ds.clear_depth,
					    static_cast<UINT8>(
					        ds.stencil_load == LoadOperation::ClearDefault ? defaults.stencil :
					                                                         ds.clear_stencil
					    ),
					    1,
					    &rect
					);
				}
			}
			commands->OMSetRenderTargets(
			    count,
			    targets,
			    FALSE,
			    cmd.depth_stencil ? &depth : nullptr
			);
		}

		fyuu_rhi::execution::TextureRange ResolveRange(
		    std::size_t resource,
		    ResourceUsage usage
		) const {
			using fyuu_rhi::execution::TextureRange;
			auto const desc = Resource(resource)->GetDesc();
			std::optional<TextureRange> result;
			for (auto const& access : node.accesses) {
				if (access.resource != resource || !HasUsage(access.usage, usage)) {
					continue;
				}
				if (result) {
					RejectExecution<std::invalid_argument>(
					    context,
					    "Ambiguous D3D12 resolve subresource"
					);
				}
				result = std::visit(
				    [&]<class T>(T const& range) -> TextureRange {
					    if constexpr (std::is_same_v<T, TextureRange>) {
						    return range;
					    } else {
						    if constexpr (std::is_same_v<T, std::monostate>) {
							    if (desc.MipLevels == 1 && desc.DepthOrArraySize == 1) {
								    return {0, 1, 0, 1};
							    }
						    }
						    RejectExecution<std::invalid_argument>(
						        context,
						        "D3D12 resolve needs an explicit texture range"
						    );
					    }
				    },
				    access.range
				);
			}
			if (!result || result->mip_level_count != 1 ||
			    result->base_mip_level >= desc.MipLevels ||
			    result->base_array_layer >= desc.DepthOrArraySize ||
			    result->array_layer_count > desc.DepthOrArraySize - result->base_array_layer) {
				RejectExecution<std::invalid_argument>(context, "Invalid D3D12 resolve range");
			}
			return *result;
		}

		void operator()(fyuu_rhi::execution::EndRendering const&) {
			if (!rendering) {
				RejectExecution<std::logic_error>(context, "D3D12 rendering has not started");
			}
			commands->OMSetRenderTargets(0, nullptr, FALSE, nullptr);
			for (auto const& color : rendering->colors) {
				if (!color.resolve_resource) {
					continue;
				}
				auto* source = Resource(color.resource);
				auto* target = Resource(*color.resolve_resource);
				Attachment(
				    *color.resolve_resource,
				    *color.resolve_view,
				    fyuu_rhi::d3d12::DescriptorType::RTV
				);
				auto const src = ResolveRange(color.resource, ResourceUsage::ResolveSource);
				auto const dst =
				    ResolveRange(*color.resolve_resource, ResourceUsage::ResolveDestination);
				auto const desc = target->GetDesc();
				if (src.array_layer_count != dst.array_layer_count ||
				    source->GetDesc().SampleDesc.Count <= 1 || desc.SampleDesc.Count != 1 ||
				    source->GetDesc().Format != desc.Format) {
					RejectExecution<std::invalid_argument>(
					    context,
					    "Incompatible D3D12 resolve attachments"
					);
				}
				auto rect = Rectangle(context, rendering->area);
				auto extended = CommandInterface<ID3D12GraphicsCommandList1>();
				for (UINT i = 0; i < src.array_layer_count; ++i) {
					UINT const from = src.base_array_layer + i;
					UINT const to =
					    dst.base_mip_level + (dst.base_array_layer + i) * desc.MipLevels;
					D3D12_RESOURCE_BARRIER barrier{};
					barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
					barrier.Transition = {
					    source,
					    from,
					    D3D12_RESOURCE_STATE_RENDER_TARGET,
					    D3D12_RESOURCE_STATE_RESOLVE_SOURCE
					};
					commands->ResourceBarrier(1, &barrier);
					extended->ResolveSubresourceRegion(
					    target,
					    to,
					    rect.left,
					    rect.top,
					    source,
					    from,
					    &rect,
					    desc.Format,
					    D3D12_RESOLVE_MODE_AVERAGE
					);
					std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
					commands->ResourceBarrier(1, &barrier);
				}
			}
			rendering = nullptr;
		}

		void operator()(fyuu_rhi::execution::BindPipeline const& cmd) {
			using Pipeline = fyuu_rhi::d3d12::Pipeline;
			pipeline = &bindings.pipelines.at(cmd.pipeline);
			std::visit(
			    [&]<class T>(T const& state) {
				    if constexpr (std::is_same_v<T, Pipeline::GraphicsState>) {
					    if (node.queue != QueueType::Graphics) {
						    RejectExecution<std::invalid_argument>(
						        context,
						        "Graphics pipeline requires a graphics node"
						    );
					    }
					    root = PrivateObject<ID3D12RootSignature>(
					        context,
					        state.pipeline.Get(),
					        __uuidof(ID3D12RootSignature)
					    );
					    commands->SetPipelineState(state.pipeline.Get());
					    commands->SetGraphicsRootSignature(root.Get());
					    if (state.primitive_topology != D3D_PRIMITIVE_TOPOLOGY_UNDEFINED) {
						    commands->IASetPrimitiveTopology(state.primitive_topology);
					    }
				    } else {
					    if (node.queue != QueueType::Compute) {
						    RejectExecution<std::invalid_argument>(
						        context,
						        "Compute or ray tracing pipeline requires a compute node"
						    );
					    }
					    root = PrivateObject<ID3D12RootSignature>(
					        context,
					        state.Get(),
					        __uuidof(ID3D12RootSignature)
					    );
					    commands->SetComputeRootSignature(root.Get());
					    if constexpr (std::is_same_v<T, Pipeline::ComputeState>) {
						    commands->SetPipelineState(state.Get());
					    } else {
						    CommandInterface<ID3D12GraphicsCommandList4>()->SetPipelineState1(
						        state.Get()
						    );
					    }
				    }
			    },
			    pipeline->state
			);
		}

		void operator()(fyuu_rhi::execution::BindResourceGroup const& cmd) {
			auto const& group = bindings.resource_groups.at(cmd.group);
			if (!pipeline || group.root_signature.Get() != root.Get()) {
				RejectExecution<std::invalid_argument>(
				    context,
				    "D3D12 group does not match the current pipeline"
				);
			}
			std::span<fyuu_rhi::d3d12::ResourceGroup::Table const> tables{group.tables};
			if (!cmd.additional_buffer_offsets.empty()) {
				auto adjusted =
				    fyuu_rhi::d3d12::OffsetTables(*pipeline, group, cmd.additional_buffer_offsets);
				auto const start = dynamic_tables.size();
				for (auto& table : adjusted) {
					dynamic_tables.emplace_back(std::move(table));
				}
				tables = std::span{dynamic_tables}.subspan(start);
			}
			for (auto const& table : tables) {
				auto handle = table.descriptors->GetDeviceHandle();
				if (node.queue == QueueType::Graphics) {
					commands->SetGraphicsRootDescriptorTable(table.root_parameter, handle);
				} else {
					commands->SetComputeRootDescriptorTable(table.root_parameter, handle);
				}
			}
		}

		void operator()(fyuu_rhi::execution::SetPipelineConstants const& cmd) {
			if (!pipeline || cmd.data.size() > D3D12_MAX_ROOT_COST * sizeof(UINT)) {
				RejectExecution<std::invalid_argument>(context, "Invalid D3D12 pipeline constants");
			}
			UINT const offset = cmd.offset / sizeof(UINT);
			UINT const count = static_cast<UINT>(cmd.data.size() / sizeof(UINT));
			auto const parameter = fyuu_rhi::d3d12::ConstantParameter(
			    pipeline->modules,
			    context,
			    cmd.slot,
			    offset,
			    count
			);
			if (node.queue == QueueType::Graphics) {
				commands->SetGraphicsRoot32BitConstants(parameter, count, cmd.data.data(), offset);
			} else {
				commands->SetComputeRoot32BitConstants(parameter, count, cmd.data.data(), offset);
			}
		}

		void operator()(fyuu_rhi::execution::BindVertexBuffer const& cmd) {
			auto* buffer = Resource(cmd.resource);
			auto const size = BufferBytes(context, buffer, cmd.offset);
			D3D12_VERTEX_BUFFER_VIEW const view{
			    buffer->GetGPUVirtualAddress() + cmd.offset,
			    size,
			    cmd.stride
			};
			commands->IASetVertexBuffers(cmd.slot, 1, &view);
		}

		void operator()(fyuu_rhi::execution::BindIndexBuffer const& cmd) {
			auto* buffer = Resource(cmd.resource);
			auto const size = BufferBytes(context, buffer, cmd.offset);
			auto const use_uint16 = cmd.type == fyuu_rhi::execution::IndexType::Uint16;
			if (cmd.offset % (use_uint16 ? 2u : 4u)) {
				RejectExecution<std::invalid_argument>(context, "Misaligned D3D12 index buffer");
			}
			D3D12_INDEX_BUFFER_VIEW const view{
			    buffer->GetGPUVirtualAddress() + cmd.offset,
			    size,
			    use_uint16 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT
			};
			commands->IASetIndexBuffer(&view);
		}

		void operator()(fyuu_rhi::execution::Viewport const& cmd) {
			if (cmd.clip_space == fyuu_rhi::execution::ClipSpace::YDown) {
				RejectExecution<std::invalid_argument>(
				    context,
				    "D3D12 does not support YDown viewports"
				);
			}
			D3D12_VIEWPORT const
			    viewport{cmd.x, cmd.y, cmd.width, cmd.height, cmd.minimum_depth, cmd.maximum_depth};
			commands->RSSetViewports(1, &viewport);
		}

		void operator()(fyuu_rhi::execution::Scissor const& cmd) {
			auto const rect = Rectangle(context, cmd);
			commands->RSSetScissorRects(1, &rect);
		}

		void operator()(fyuu_rhi::execution::Draw const& cmd) {
			commands->DrawInstanced(
			    cmd.vertex_count,
			    cmd.instance_count,
			    cmd.first_vertex,
			    cmd.first_instance
			);
		}

		void operator()(fyuu_rhi::execution::DrawIndexed const& cmd) {
			commands->DrawIndexedInstanced(
			    cmd.index_count,
			    cmd.instance_count,
			    cmd.first_index,
			    cmd.vertex_offset,
			    cmd.first_instance
			);
		}

		void operator()(fyuu_rhi::execution::DrawMeshTasks const& cmd) {
			CommandInterface<ID3D12GraphicsCommandList6>()->DispatchMesh(
			    cmd.group_count_x,
			    cmd.group_count_y,
			    cmd.group_count_z
			);
		}

		void operator()(fyuu_rhi::execution::Dispatch const& cmd) {
			commands->Dispatch(cmd.group_count_x, cmd.group_count_y, cmd.group_count_z);
		}

		void operator()(fyuu_rhi::execution::TraceRays const& cmd) {
			if (!pipeline) {
				RejectExecution<std::invalid_argument>(
				    context,
				    "TraceRays requires a bound pipeline"
				);
			}
			std::visit(
			    [&]<class T>(T const& state) {
				    if constexpr (std::is_same_v<T, fyuu_rhi::d3d12::Pipeline::RayTracingState>) {
					    auto desc = fyuu_rhi::d3d12::RayDispatch(
					        state.Get(),
					        cmd.width,
					        cmd.height,
					        cmd.depth
					    );
					    CommandInterface<ID3D12GraphicsCommandList4>()->DispatchRays(&desc);
				    } else {
					    RejectExecution<std::invalid_argument>(
					        context,
					        "TraceRays requires a ray tracing pipeline"
					    );
				    }
			    },
			    pipeline->state
			);
		}

		void operator()(fyuu_rhi::execution::BuildAccelerationStructure const& cmd) {
			auto* target = Resource(cmd.destination);
			auto scratch = PrivateObject<D3D12MA::Allocation>(
			    context,
			    target,
			    fyuu_rhi::d3d12::s_acceleration_scratch_key
			);
			D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC desc{};
			desc.DestAccelerationStructureData = target->GetGPUVirtualAddress();
			desc.ScratchAccelerationStructureData = scratch->GetResource()->GetGPUVirtualAddress();
			auto& inputs = desc.Inputs;
			inputs.Flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
			inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
			D3D12_RAYTRACING_GEOMETRY_DESC geometry{};
			if (cmd.input) {
				auto* vertices = Resource(*cmd.input);
				auto triangles =
				    PrivateValue<UINT>(context, target, fyuu_rhi::d3d12::s_blas_triangle_count_key);
				if (vertices->GetDesc().Width < UINT64{triangles} * 9 * sizeof(float)) {
					RejectExecution<std::out_of_range>(context, "D3D12 BLAS input is too small");
				}
				geometry = fyuu_rhi::d3d12::AccelerationGeometry(
				    vertices->GetGPUVirtualAddress(),
				    triangles
				);
				inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
				inputs.NumDescs = 1;
				inputs.pGeometryDescs = &geometry;
			} else {
				auto input = PrivateObject<D3D12MA::Allocation>(
				    context,
				    target,
				    fyuu_rhi::d3d12::s_acceleration_input_key
				);
				inputs.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL;
				inputs.NumDescs = static_cast<UINT>(
				    input->GetResource()->GetDesc().Width / sizeof(D3D12_RAYTRACING_INSTANCE_DESC)
				);
				inputs.InstanceDescs = input->GetResource()->GetGPUVirtualAddress();
			}
			CommandInterface<ID3D12GraphicsCommandList4>()->BuildRaytracingAccelerationStructure(
			    &desc,
			    0,
			    nullptr
			);
		}

		void operator()(fyuu_rhi::execution::CopyBuffer const& cmd) {
			auto* src = Resource(cmd.source);
			auto* dst = Resource(cmd.destination);
			auto const Fits = [&](ID3D12Resource* buffer, UINT64 offset) {
				auto const desc = buffer->GetDesc();
				return desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER && offset <= desc.Width &&
				    cmd.size <= desc.Width - offset;
			};
			if (!Fits(src, cmd.source_offset) || !Fits(dst, cmd.destination_offset)) {
				RejectExecution<std::out_of_range>(
				    context,
				    "D3D12 buffer copy exceeds the allocation"
				);
			}
			commands->CopyBufferRegion(
			    dst,
			    cmd.destination_offset,
			    src,
			    cmd.source_offset,
			    cmd.size
			);
		}

		void operator()(fyuu_rhi::execution::CopyTexture const& cmd) {
			auto const& src = cmd.source_region;
			auto const& dst = cmd.destination_region;
			for (UINT i = 0; i < src.array_layer_count; ++i) {
				auto const from = TextureLocation(context, Resource(cmd.source), src, i);
				auto const to = TextureLocation(context, Resource(cmd.destination), dst, i);
				auto const box = CopyBox(src);
				commands->CopyTextureRegion(
				    &to,
				    dst.offset_x,
				    dst.offset_y,
				    dst.offset_z,
				    &from,
				    &box
				);
			}
		}

		void CopyFootprint(
		    ID3D12Resource* buffer,
		    ID3D12Resource* texture,
		    fyuu_rhi::TextureDataLayout const& layout,
		    fyuu_rhi::TextureRegion const& region,
		    bool upload
		) {
			auto desc = texture->GetDesc();
			auto const capacity = buffer->GetDesc();
			if (capacity.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
			    desc.SampleDesc.Count != 1) {
				RejectExecution<std::invalid_argument>(
				    context,
				    "Invalid D3D12 buffer/texture copy"
				);
			}
			desc.Width = region.width;
			desc.Height = region.height;
			desc.MipLevels = 1;
			desc.DepthOrArraySize = static_cast<UINT16>(region.depth);
			desc.Flags = D3D12_RESOURCE_FLAG_NONE;
			desc.Alignment = 0;
			D3D12_TEXTURE_COPY_LOCATION placed{};
			placed.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			placed.pResource = buffer;
			auto& footprint = placed.PlacedFootprint;
			/** @brief Native layout before applying the caller's pitches and offsets. */
			struct CopyLayout {
				D3D12_PLACED_SUBRESOURCE_FOOTPRINT placed;
				UINT64 row_bytes;
				UINT rows;
			};
			auto key = std::tuple{
			    context->GetDeviceID(),
			    desc.Dimension,
			    desc.Width,
			    desc.Height,
			    desc.DepthOrArraySize,
			    desc.Format,
			    desc.SampleDesc.Quality,
			    desc.Layout
			};
			using Key = decltype(key);
			static thread_local fyuu_rhi::cache::QueryCache<Key, CopyLayout, 256u, boost::hash<Key>>
			    s_footprints;
			auto const CreateFootprint = [&]() {
				CopyLayout result{};
				UINT64 total{};
				context->GetDevice()->GetCopyableFootprints(
				    &desc,
				    0,
				    1,
				    0,
				    &result.placed,
				    &result.rows,
				    &result.row_bytes,
				    &total
				);
				if (total == UINT64_MAX || !result.rows || !result.placed.Footprint.RowPitch) {
					RejectExecution<std::invalid_argument>(
					    context,
					    "Invalid D3D12 texture footprint"
					);
				}
				return result;
			};
			auto const layout_info = s_footprints.GetOrCreate(key, CreateFootprint);
			footprint = layout_info.placed;
			auto const rows = layout_info.rows;
			auto const row_bytes = layout_info.row_bytes;
			auto& pitch = footprint.Footprint.RowPitch;
			if (layout.bytes_per_row && layout.bytes_per_row < row_bytes) {
				RejectExecution<std::invalid_argument>(context, "Invalid D3D12 texture footprint");
			}
			if (layout.bytes_per_row) {
				pitch = layout.bytes_per_row;
			}
			UINT64 const image_rows = layout.rows_per_image ? layout.rows_per_image : rows;
			if (image_rows < rows) {
				RejectExecution<std::invalid_argument>(
				    context,
				    "D3D12 copy layout has too few rows per image"
				);
			}
			/// @brief A placed footprint has no slice pitch. Split padded volumes along Z.
			bool const split = region.depth > 1 && image_rows != rows;
			UINT const copies = split ? region.depth : region.array_layer_count;
			UINT const depth = split ? 1u : region.depth;
			UINT64 const stride = image_rows * pitch;
			UINT64 const start = layout.offset;
			if (!copies || !depth || start > capacity.Width || row_bytes > capacity.Width - start ||
			    start % D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT ||
			    pitch % D3D12_TEXTURE_DATA_PITCH_ALIGNMENT) {
				RejectExecution<std::out_of_range>(context, "Invalid D3D12 buffer copy footprint");
			}
			/// @brief The final slice needs only its occupied rows, excluding trailing padding.
			UINT64 const available = capacity.Width - start - row_bytes;
			UINT64 const last_row = UINT64{depth} * rows - 1;
			if (last_row > available / pitch ||
			    copies - 1 > (available - last_row * pitch) / stride) {
				RejectExecution<std::out_of_range>(
				    context,
				    "D3D12 texture copy exceeds the buffer"
				);
			}
			auto const height = footprint.Footprint.Height;
			footprint.Footprint.Depth = depth;
			for (UINT i = 0; i < copies; ++i) {
				auto const location = TextureLocation(context, texture, region, split ? 0u : i);
				UINT64 const offset = start + i * stride;
				/// @brief An odd number of 256-byte rows can put the slice halfway between
				/// 512-byte boundaries. Include the preceding row and skip it in the copy.
				UINT top = 0;
				footprint.Offset = offset;
				if (offset % D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT) {
					footprint.Offset -= pitch;
					top = D3D12_PROPERTY_LAYOUT_FORMAT_TABLE::GetHeightAlignment(desc.Format);
				}
				footprint.Footprint.Height = height + top;
				UINT const z = region.offset_z + (split ? i : 0u);
				if (upload) {
					D3D12_BOX const box{0, top, 0, region.width, top + region.height, depth};
					commands->CopyTextureRegion(
					    &location,
					    region.offset_x,
					    region.offset_y,
					    z,
					    &placed,
					    top ? &box : nullptr
					);
				} else {
					auto box = CopyBox(region);
					box.front = z;
					box.back = z + depth;
					commands->CopyTextureRegion(&placed, 0, top, 0, &location, &box);
				}
			}
		}

		void operator()(fyuu_rhi::execution::CopyBufferToTexture const& cmd) {
			CopyFootprint(
			    Resource(cmd.source),
			    Resource(cmd.destination),
			    cmd.source_layout,
			    cmd.destination_region,
			    true
			);
		}

		void operator()(fyuu_rhi::execution::CopyTextureToBuffer const& cmd) {
			CopyFootprint(
			    Resource(cmd.destination),
			    Resource(cmd.source),
			    cmd.destination_layout,
			    cmd.source_region,
			    false
			);
		}

		void operator()(fyuu_rhi::execution::WriteBuffer const& cmd) {
			auto* buffer = Resource(cmd.resource);
			auto const desc = buffer->GetDesc();
			D3D12_HEAP_PROPERTIES heap{};
			if (HRESULT const hr = buffer->GetHeapProperties(&heap, nullptr); FAILED(hr)) {
				context->LogAndThrow(hr, "GetHeapProperties");
			}
			if (desc.Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
			    heap.Type != D3D12_HEAP_TYPE_UPLOAD || cmd.offset > desc.Width ||
			    cmd.data.size() > desc.Width - cmd.offset) {
				RejectExecution<std::invalid_argument>(
				    context,
				    "WriteBuffer needs a valid D3D12 upload range"
				);
			}
			D3D12_RANGE const reads{};
			void* mapped = nullptr;
			if (HRESULT const hr = buffer->Map(0, &reads, &mapped); FAILED(hr)) {
				context->LogAndThrow(hr, "Map");
			}
			std::memcpy(
			    static_cast<std::byte*>(mapped) + cmd.offset,
			    cmd.data.data(),
			    cmd.data.size()
			);
			D3D12_RANGE const written{cmd.offset, cmd.offset + cmd.data.size()};
			buffer->Unmap(0, &written);
		}
	};

	/** @brief A host write or presentation separates consecutive GPU command lists. */
	struct Segment {
		DeviceContext::CommandList commands;
		fyuu_rhi::execution::details::ExecutionNode const* node{};
		fyuu_rhi::execution::WriteBuffer const* write{};
		fyuu_rhi::execution::Present const* present{};
	};

	struct Batch {
		std::vector<Segment> segments;
		std::vector<fyuu_rhi::d3d12::ResourceGroup::Table> dynamic_tables;
		std::optional<ICommandQueue::Submission> completion;
		std::vector<std::size_t> successors;
		std::atomic_size_t predecessors{};
	};

	/** @brief Lives in the parent coroutine until every dispatched batch has returned. */
	struct SubmissionGraph {
		struct QueueState {
			DeviceContext::CommandQueue lease;
			Batch const* last{};
		};

		DeviceContext* context;
		fyuu_rhi::d3d12::CommandExecutionBindings const& bindings;
		std::span<fyuu_rhi::execution::details::ExecutionBatch const> batches;
		std::span<Batch> pending;
		QueueState queues[static_cast<std::size_t>(QueueType::Present) + 1]{};
		std::vector<std::size_t> roots;
		std::coroutine_handle<> continuation;
		std::exception_ptr failure;
		/// @brief The initial count protects the parent while root tasks are being scheduled.
		std::atomic_size_t active{1};
		std::atomic_bool failed{};

		void Complete(
		    std::span<std::size_t const> successors,
		    std::exception_ptr error = {}
		) noexcept;

		[[nodiscard]] bool await_ready() const noexcept {
			return batches.empty();
		}

		void await_suspend(std::coroutine_handle<> parent) noexcept {
			continuation = parent;
			Complete(roots);
		}

		[[nodiscard]] std::exception_ptr await_resume() const noexcept {
			return failure;
		}
	};

	/** @brief Publish the batch fence after submission so only dependent queues wait for it. */
	winrt::fire_and_forget RunBatch(SubmissionGraph& graph, std::size_t index) {
		auto* context = graph.context;
		auto const& bindings = graph.bindings;
		auto const& batch = graph.batches[index];
		auto& recording = graph.pending[index];
		try {
			/// @brief Same-queue edges serialize access to the lease and its latest fence.
			auto& state = graph.queues[static_cast<std::size_t>(batch.queue)];
			if (state.last) {
				recording.completion = state.last->completion;
			}
			state.last = &recording;
			auto* queue =
			    batch.queue == QueueType::Present ? context->GetPresentQueue() : state.lease.get();
			auto const& first = recording.segments.front();
			bool const host_first = first.write && !first.commands;
			bool queued_wait = false;
			for (auto dependency : batch.dependencies) {
				auto const& point = graph.pending[dependency].completion;
				if (graph.batches[dependency].queue == batch.queue || !point) {
					continue;
				}
				if (host_first) {
					/// @brief Queue waits cannot protect a CPU write before the first submission.
					if (HRESULT const hr = co_await point->ForCPU(); FAILED(hr)) {
						context->LogAndThrow(hr, "ForCPU");
					}
					continue;
				}
				if (!queue) {
					state.lease = context->AcquireCommandQueue(ListType(context, batch.queue));
					queue = state.lease.get();
				}
				if (HRESULT const hr = point->EnqueueWait(queue); FAILED(hr)) {
					context->LogAndThrow(hr, "EnqueueWait");
				}
				queued_wait = true;
			}
			/// @brief Publish transitive GPU dependencies even for an empty batch.
			if (queued_wait && !first.commands && !first.present) {
				recording.completion = queue->Submit({});
			}
			for (auto const& segment : recording.segments) {
				if (graph.failed.load(std::memory_order_acquire)) {
					break;
				}
				if (segment.commands) {
					if (!queue) {
						state.lease = context->AcquireCommandQueue(ListType(context, batch.queue));
						queue = state.lease.get();
					}
					ID3D12CommandList* lists[]{segment.commands.get()};
					recording.completion = queue->Submit(lists);
				}
				if (auto const* cmd = segment.present) {
					recording.completion = co_await context->Present(
					    bindings.presentation_targets.at(cmd->target),
					    bindings.resources.at(cmd->source).allocation.Get(),
					    *cmd
					);
					continue;
				}
				if (!segment.write) {
					continue;
				}
				if (recording.completion) {
					if (HRESULT const hr = co_await recording.completion->ForCPU(); FAILED(hr)) {
						context->LogAndThrow(hr, "ForCPU");
					}
					recording.completion = std::nullopt;
				}
				RecordCommand
				    Encode{context, nullptr, bindings, *segment.node, recording.dynamic_tables};
				Encode(*segment.write);
			}
		} catch (...) {
			graph.Complete({}, std::current_exception());
			co_return;
		}
		graph.Complete(recording.successors);
	}

	struct SubmitBatch {
		SubmissionGraph& graph;
		std::size_t index;

		void operator()() const noexcept {
			try {
				RunBatch(graph, index);
			} catch (...) {
				/// @brief The coroutine frame could not be allocated.
				graph.Complete({}, std::current_exception());
			}
		}
	};

	void SubmissionGraph::Complete(
	    std::span<std::size_t const> successors,
	    std::exception_ptr error
	) noexcept {
		if (error && !failed.exchange(true)) {
			failure = std::move(error);
		}
		for (auto index : successors) {
			if (failed.load(std::memory_order_acquire)) {
				break;
			}
			if (pending[index].predecessors.fetch_sub(1, std::memory_order_acq_rel) != 1) {
				continue;
			}
			active.fetch_add(1, std::memory_order_relaxed);
			try {
				tbb::this_task_arena::enqueue(SubmitBatch{*this, index});
			} catch (...) {
				active.fetch_sub(1, std::memory_order_relaxed);
				if (!failed.exchange(true)) {
					failure = std::current_exception();
				}
				break;
			}
		}
		if (active.fetch_sub(1, std::memory_order_acq_rel) == 1) {
			continuation.resume();
		}
	}

	/** @brief Owns recordings and descriptor tables until every submitted fence completes. */
	winrt::fire_and_forget RunSubmissions(
	    fyuu_rhi::execution::details::IOperation* op,
	    DeviceContext* context,
	    fyuu_rhi::d3d12::CommandExecutionBindings const& bindings,
	    std::span<fyuu_rhi::execution::details::ExecutionBatch const> batches,
	    std::optional<fyuu_rhi::execution::ReadbackOutput> output
	) {
		std::vector<std::byte> bytes;
		bool stopped = false;
		try {
			stopped = op->StopRequested();
			if (!stopped) {
				ID3D12Resource* readback = nullptr;
				if (output) {
					auto const& resource = bindings.resources.at(output->slot);
					readback = resource.allocation->GetResource();
					D3D12_HEAP_PROPERTIES heap{};
					if (HRESULT const hr = readback->GetHeapProperties(&heap, nullptr);
					    FAILED(hr)) {
						context->LogAndThrow(hr, "GetHeapProperties");
					}
					if (readback->GetDesc().Dimension != D3D12_RESOURCE_DIMENSION_BUFFER ||
					    heap.Type != D3D12_HEAP_TYPE_READBACK) {
						RejectExecution<std::invalid_argument>(
						    context,
						    "ReadbackOutput requires a D3D12 readback buffer"
						);
					}
				}

				ID3D12DescriptorHeap* heaps[2]{};
				UINT heap_count = 0;
				for (auto const& group : bindings.resource_groups) {
					for (auto const& table : group.tables) {
						auto* heap = table.descriptors->GetDeviceHeap();
						if (std::find(heaps, heaps + heap_count, heap) == heaps + heap_count) {
							if (!heap || heap_count == 2) {
								RejectExecution<std::invalid_argument>(
								    context,
								    "Incompatible D3D12 descriptor heaps"
								);
							}
							heaps[heap_count++] = heap;
						}
					}
				}

				std::vector<Batch> pending(batches.size());
				tbb::parallel_for(std::size_t{0}, batches.size(), [&](std::size_t index) {
					auto const& batch = batches[index];
					auto const type = ListType(context, batch.queue);
					for (auto dependency : batch.dependencies) {
						if (dependency >= index) {
							RejectExecution<std::logic_error>(
							    context,
							    "D3D12 batch dependency must precede its consumer"
							);
						}
					}
					auto& segments = pending[index].segments;
					segments.emplace_back();
					auto const Commands = [&] {
						auto& list = segments.back().commands;
						if (!list) {
							list = context->AcquireCommandList(type);
							if (heap_count &&
							    (batch.queue == QueueType::Graphics ||
							     batch.queue == QueueType::Compute)) {
								list->SetDescriptorHeaps(heap_count, heaps);
							}
						}
						return list.get();
					};
					for (auto const& node : batch.nodes) {
						for (auto const& barrier : batch.barriers) {
							if (barrier.destination_node == node.id) {
								RecordBarrier(Commands(), bindings, batches, barrier, false);
							}
						}
						RecordCommand
						    Encode{context, nullptr, bindings, node, pending[index].dynamic_tables};
						for (auto const& record : node.commands) {
							std::visit(
							    [&]<class T>(T const& cmd) {
								    if constexpr (
								        std::is_same_v<T, fyuu_rhi::execution::WriteBuffer> ||
								        std::is_same_v<T, fyuu_rhi::execution::Present>
								    ) {
									    auto& segment = segments.back();
									    if (segment.commands) {
										    if (HRESULT const hr = segment.commands->Close();
											    FAILED(hr)) {
											    context->LogAndThrow(hr, "Close");
										    }
										    segment.commands.get_deleter().closed = true;
									    }
									    if constexpr (
									        std::is_same_v<T, fyuu_rhi::execution::WriteBuffer>
									    ) {
										    segment.node = &node;
										    segment.write = &cmd;
									    } else {
										    segment.present = &cmd;
									    }
									    segments.emplace_back();
								    } else {
									    Encode.commands = Commands();
									    Encode(cmd);
								    }
							    },
							    record
							);
						}
						if (Encode.rendering) {
							RejectExecution<std::invalid_argument>(
							    context,
							    "Unclosed D3D12 rendering scope"
							);
						}
					}
					for (auto const& barrier : batch.release_barriers) {
						RecordBarrier(Commands(), bindings, batches, barrier, true);
					}
					if (auto& list = segments.back().commands) {
						if (HRESULT const hr = list->Close(); FAILED(hr)) {
							context->LogAndThrow(hr, "Close");
						}
						list.get_deleter().closed = true;
					} else if (segments.size() > 1) {
						segments.pop_back();
					}
				});

				stopped = op->StopRequested();
				if (!stopped) {
					SubmissionGraph graph{context, bindings, batches, pending};
					Batch* previous[static_cast<std::size_t>(QueueType::Present) + 1]{};
					for (std::size_t index = 0; index < batches.size(); ++index) {
						auto const& batch = batches[index];
						auto& tail = previous[static_cast<std::size_t>(batch.queue)];
						std::size_t count = 0;
						if (tail) {
							tail->successors.push_back(index);
							++count;
						}
						tail = &pending[index];
						for (auto dependency : batch.dependencies) {
							if (batches[dependency].queue != batch.queue) {
								pending[dependency].successors.push_back(index);
								++count;
							}
						}
						if (!count) {
							graph.roots.push_back(index);
							count = 1;
						}
						pending[index].predecessors.store(count, std::memory_order_relaxed);
					}

					auto failure = co_await graph;
					/** @brief A failed batch may already have submitted part of its recording. */
					HRESULT status = S_OK;
					for (auto const& queue : graph.queues) {
						if (!queue.last || !queue.last->completion) {
							continue;
						}
						auto const hr = co_await queue.last->completion->ForCPU();
						if (FAILED(hr)) {
							status = hr;
						}
					}
					if (failure) {
						std::rethrow_exception(failure);
					}
					if (FAILED(status)) {
						context->LogAndThrow(status, "ForCPU");
					}

					if (readback) {
						auto const size = static_cast<std::size_t>(readback->GetDesc().Width);
						bytes.resize(size);
						D3D12_RANGE const reads{0, size};
						void* data = nullptr;
						if (HRESULT const hr = readback->Map(0, &reads, &data); FAILED(hr)) {
							context->LogAndThrow(hr, "Map");
						}
						std::memcpy(bytes.data(), data, size);
						D3D12_RANGE const written{};
						readback->Unmap(0, &written);
					}
				}
			}
		} catch (...) {
			std::exchange(op, nullptr)->SetError(std::current_exception());
			co_return;
		}

		auto* receiver = std::exchange(op, nullptr);
		if (stopped) {
			receiver->SetStopped();
		} else if (output) {
			receiver->SetValue(std::move(bytes));
		} else {
			receiver->SetValue();
		}
		co_return;
	}

	/** @brief Borrows the operation's plan and device until the receiver is notified. */
	struct ExecuteOperation {
		mutable fyuu_rhi::execution::details::IOperation* operation;
		DeviceContext* context;
		fyuu_rhi::d3d12::CommandExecutionBindings const& bindings;
		std::span<fyuu_rhi::execution::details::ExecutionBatch const> batches;
		std::optional<fyuu_rhi::execution::ReadbackOutput> output;

		void operator()() const noexcept {
			auto* op = std::exchange(operation, nullptr);
			try {
				RunSubmissions(op, context, bindings, batches, output);
			} catch (...) {
				/// @brief Coroutine frame allocation failed before the body could run.
				op->SetError(std::current_exception());
			}
		}
	};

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
	void EnqueueOperation<d3d12::CommandScheduler, d3d12::CommandExecutionBindings>::operator()(
	    execution::details::IOperation* op,
	    d3d12::CommandScheduler const& scheduler,
	    d3d12::CommandExecutionBindings const& bindings,
	    std::span<execution::details::ExecutionBatch const> batches,
	    std::optional<execution::ReadbackOutput> const& output
	) const {
		if (!scheduler) {
			throw std::logic_error("D3D12 submission device is not configured");
		}
		tbb::this_task_arena::enqueue(
		    ExecuteOperation{op, scheduler.Get(), bindings, batches, output}
		);
	}

	[[nodiscard]] d3d12::CommandScheduler CreateScheduler<
	    d3d12::LogicalDevice>::operator()() const {
		return logical_device;
	}

	void AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::Resource>::operator()(
	    std::size_t index,
	    d3d12::Resource const& resource
	) const {
		AppendCommandObject(bindings.resources, index, resource);
	}

	void AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::View>::operator()(
	    std::size_t index,
	    d3d12::View const& view
	) const {
		AppendCommandObject(bindings.views, index, view);
	}

	void AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::Pipeline>::operator()(
	    std::size_t index,
	    d3d12::Pipeline const& pipeline
	) const {
		AppendCommandObject(bindings.pipelines, index, pipeline);
	}

	void AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::ResourceGroup>::operator()(
	    std::size_t index,
	    d3d12::ResourceGroup const& group
	) const {
		AppendCommandObject(bindings.resource_groups, index, group);
	}
} // namespace fyuu_rhi
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
