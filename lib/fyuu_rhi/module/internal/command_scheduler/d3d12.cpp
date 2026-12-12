module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <deque>
#include <vector>

#include <algorithm>
#include <functional>

#include <cstring>

#include <limits>

#include <cstdint>

#include <unordered_map>
#include <unordered_set>

#include <atomic>
#include <mutex>

#include <optional>
#include <variant>

#include <compare>
#include <ranges>
#include <span>

#include <format>
#endif
#if defined(_WIN32)
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#endif

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_command_scheduler;
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
#if defined(__cpp_lib_modules)
import std;
#endif
import :native_operations;
import :command_scheduler_dispatch;
import :memory_pressure;
import :completion_token_dispatch;
import :completion_token_factory;
import :d3d12_data;
import :d3d12_utility;
import :execution;
import :pipeline_factory;
import :pipeline_resource_group_factory;
import :resource_factory;
import :sampler_factory;
import :view_factory;

namespace fyuu_rhi::d3d12 {
	struct PresentationWork {
		HWND target = nullptr;
		std::size_t source = 0u;
		Microsoft::WRL::ComPtr<IDXGISwapChain3> swapchain;
		Microsoft::WRL::ComPtr<ID3D12Resource> back_buffer;
		std::uint32_t frame_index = 0u;
		bool vertical_sync = true;
		bool tearing_supported = false;
	};
	struct PreparedBatch {
		enum class SubmissionState : std::uint8_t { Pending, Signaled, Failed };

		/// Non-owning pointer into the caller-owned plan, valid for this execution call.
		execution::ExecutionBatch const* plan = nullptr;
		/// Acquired in phase 1, recorded in phase 2, and submitted in phase 3.
		QueueContext::ManagedCommandList commands;
		/// Phase-2 failure. Its partially recorded list is destroyed immediately.
		std::exception_ptr recording_error;
		/// Phase-3 failure, inspected later in deterministic batch order.
		std::exception_ptr submission_error;
		/// Publishes whether dependency fences were signaled before another queue waits.
		std::atomic<SubmissionState> submission_state = SubmissionState::Pending;
		/// Fence after ExecuteCommandLists, used by cross-queue dependencies.
		std::uint64_t reserved_fence = 0u;
		/// Fence after Present, used for back-buffer and token retirement.
		std::uint64_t presentation_fence = 0u;
		/// True if ExecuteCommandLists ran before Signal reported a failure.
		bool execution_started = false;
		/// Back-buffer reservations stored in Present command order.
		std::vector<PresentationWork> presentations;
	};
} // namespace fyuu_rhi::d3d12

namespace {
	using namespace fyuu_rhi::d3d12;
	using namespace fyuu_rhi::execution;

	using fyuu_rhi::TextureDataLayout;
	using fyuu_rhi::TextureRegion;

	/// Maps abstract queue roles to the command-list type required by D3D12.
	/// Graphics and Present intentionally alias a direct queue.
	D3D12_COMMAND_LIST_TYPE NativeQueueType(QueueType type) {
		switch (type) {
			case QueueType::Graphics:
			case QueueType::Present:
				return D3D12_COMMAND_LIST_TYPE_DIRECT;
			case QueueType::Compute:
				return D3D12_COMMAND_LIST_TYPE_COMPUTE;
			case QueueType::Transfer:
				return D3D12_COMMAND_LIST_TYPE_COPY;
		}
		throw std::invalid_argument("Unknown D3D12 queue type");
	}

	/**
	 * @brief Converts an execution usage/mode pair into the state valid on the given queue.
	 * @note Attachment, copy and resolve accesses keep their dedicated state. Every read access
	 * contributes its own bits, so a combined access such as vertex plus index stays usable, and
	 * a compute list never receives the pixel-shader bit it cannot record.
	 */
	D3D12_RESOURCE_STATES NativeState(ResourceUsage usage, AccessMode mode, QueueType queue) {
		if (HasUsage(usage, ResourceUsage::AccelerationStructure)) {
			return D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
		}
		if (HasUsage(usage, ResourceUsage::AccelerationStructureInput)) {
			return D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
		}
		if (HasUsage(usage, ResourceUsage::AccelerationStructureScratch)) {
			return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
		}
		if (HasUsage(usage, ResourceUsage::PresentationSource)) {
			return D3D12_RESOURCE_STATE_COPY_SOURCE;
		}
		if (HasUsage(usage, ResourceUsage::ColorAttachment)) {
			return D3D12_RESOURCE_STATE_RENDER_TARGET;
		}
		if (HasUsage(usage, ResourceUsage::DepthStencilAttachment)) {
			return mode == AccessMode::Read ? D3D12_RESOURCE_STATE_DEPTH_READ :
			                                  D3D12_RESOURCE_STATE_DEPTH_WRITE;
		}
		if (HasUsage(usage, ResourceUsage::CopyDestination)) {
			return D3D12_RESOURCE_STATE_COPY_DEST;
		}
		if (HasUsage(usage, ResourceUsage::ResolveDestination)) {
			return D3D12_RESOURCE_STATE_RESOLVE_DEST;
		}
		if (HasUsage(usage, ResourceUsage::ResolveSource)) {
			return D3D12_RESOURCE_STATE_RESOLVE_SOURCE;
		}
		if (HasUsage(usage, ResourceUsage::Storage) && mode != AccessMode::Read) {
			return D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
		}

		D3D12_RESOURCE_STATES result = D3D12_RESOURCE_STATE_COMMON;
		if (HasUsage(usage, ResourceUsage::Sampled) || HasUsage(usage, ResourceUsage::Storage)) {
			result |= D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
			if (queue == QueueType::Graphics || queue == QueueType::Present) {
				result |= D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
			}
		}
		if (HasUsage(usage, ResourceUsage::VertexBuffer) ||
		    HasUsage(usage, ResourceUsage::Uniform)) {
			result |= D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
		}
		if (HasUsage(usage, ResourceUsage::IndexBuffer)) {
			result |= D3D12_RESOURCE_STATE_INDEX_BUFFER;
		}
		if (HasUsage(usage, ResourceUsage::CopySource)) {
			result |= D3D12_RESOURCE_STATE_COPY_SOURCE;
		}
		if (HasUsage(usage, ResourceUsage::Indirect)) {
			result |= D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
		}
		return result;
	}

	D3D12_RESOURCE_STATES StableState(fyuu_rhi::ResourceFlags const& flags) noexcept {
		using Bits = fyuu_rhi::ResourceFlagBits;
		if (flags.Contains(Bits::AccelerationStructure)) {
			return D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
		}
		if (flags.Contains(Bits::HostVisible)) {
			return D3D12_RESOURCE_STATE_GENERIC_READ;
		}
		if (flags.Contains(Bits::DeviceReadback)) {
			return D3D12_RESOURCE_STATE_COPY_DEST;
		}
		return D3D12_RESOURCE_STATE_COMMON;
	}

	/// Unwraps D3D12MA only at the native API boundary.
	ID3D12Resource* NativeResource(
	    std::span<std::reference_wrapper<fyuu_rhi::d3d12::Resource> const> resources,
	    std::size_t index
	) {
		return resources[index].get().allocation->GetResource();
	}

	/**
	 * @brief Emits the minimum barrier for either an engine resource or a swapchain ComPtr.
	 * @note Read-only composites and D3D12 implicit copy promotion are preserved. COMMON is zero,
	 * so containment alone would treat it as covered by every state in one direction and as
	 * covering no state in the other. Skipping either direction would leave the resource where
	 * promotion or the access put it while the recorder assumes it rests in COMMON, and the next
	 * barrier would then claim a state the resource no longer has.
	 */
	template <typename Resource>
	void Transition(
	    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> const& commands,
	    Resource const& resource,
	    D3D12_RESOURCE_STATES before,
	    D3D12_RESOURCE_STATES after
	) {
		/// Acceleration structure buffers stay in their creation state across queue handoffs.
		if (before == D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE ||
		    after == D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE) {
			return;
		}
		ID3D12Resource* native_resource = nullptr;
		if constexpr (std::same_as<Resource, fyuu_rhi::d3d12::Resource>) {
			native_resource = resource.allocation->GetResource();
		} else {
			native_resource = resource.Get();
		}
		constexpr auto WriteStates = D3D12_RESOURCE_STATE_RENDER_TARGET |
		    D3D12_RESOURCE_STATE_UNORDERED_ACCESS | D3D12_RESOURCE_STATE_DEPTH_WRITE |
		    D3D12_RESOURCE_STATE_STREAM_OUT | D3D12_RESOURCE_STATE_COPY_DEST |
		    D3D12_RESOURCE_STATE_RESOLVE_DEST;
		auto const read_only = (before & WriteStates) == 0u && (after & WriteStates) == 0u;
		if (before == D3D12_RESOURCE_STATE_COMMON &&
		    (after == D3D12_RESOURCE_STATE_COPY_SOURCE ||
		     after == D3D12_RESOURCE_STATE_COPY_DEST)) {
			// COMMON is implicitly promotable for copy access. In particular this
			// is the required entry state for resources crossing onto a copy queue.
			return;
		}
		/// Skips a transition only where the state left behind is still the state the recorder
		/// claims next.
		if (read_only && after != D3D12_RESOURCE_STATE_COMMON && (before & after) == after) {
			/// The current read state already covers the requested access, and a skipped barrier
			/// does not change the state. Upload resources therefore keep GENERIC_READ instead of
			/// taking an access state they cannot leave.
			return;
		}
		if (read_only && before != D3D12_RESOURCE_STATE_COMMON &&
		    after == D3D12_RESOURCE_STATE_GENERIC_READ) {
			/// Only an upload resource rests in GENERIC_READ, and the access above was covered by
			/// that same state, so returning to it needs no barrier either.
			return;
		}
		if (before == after) {
			if (after == D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
				D3D12_RESOURCE_BARRIER barrier{};
				barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
				barrier.UAV.pResource = native_resource;
				commands->ResourceBarrier(1u, &barrier);
			}
			return;
		}
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = native_resource;
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = before;
		barrier.Transition.StateAfter = after;
		commands->ResourceBarrier(1u, &barrier);
	}

	/// Acquires an open list. Reused lists recover their allocator from private data;
	/// recycling already waited for the previous fence before placing the list in the pool.
	QueueContext::ManagedCommandList AcquireCommands(std::shared_ptr<QueueContext> const& queue) {
		Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commands;
		{
			std::unique_lock<std::mutex> lock(queue->command_lists_mutex);
			if (!queue->command_lists.empty()) {
				commands = std::move(queue->command_lists.front());
				queue->command_lists.pop_front();
			}
		}

		Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
		if (commands) {
			UINT size = sizeof(ID3D12CommandAllocator*);
			ID3D12CommandAllocator* raw_allocator = nullptr;
			ThrowIfFailed(
			    commands->GetPrivateData(__uuidof(ID3D12CommandAllocator), &size, &raw_allocator)
			);
			allocator.Attach(raw_allocator);
			ThrowIfFailed(allocator->Reset());
			ThrowIfFailed(commands->Reset(allocator.Get(), nullptr));
		} else {
			auto device = GetLogicalDevice(queue->impl);
			auto type = queue->impl->GetDesc().Type;
			ThrowIfFailed(device->CreateCommandAllocator(type, IID_PPV_ARGS(&allocator)));
			ThrowIfFailed(device->CreateCommandList(
			    0u,
			    type,
			    allocator.Get(),
			    nullptr,
			    IID_PPV_ARGS(&commands)
			));
			ThrowIfFailed(
			    commands->SetPrivateDataInterface(__uuidof(ID3D12CommandAllocator), allocator.Get())
			);
		}
		return QueueContext::ManagedCommandList(queue, std::move(commands), 0u, true);
	}

	/// Phase-1 back-buffer reservation consumed by the Present recorder in phase 2.

	PresentationWork AcquirePresentation(
	    std::shared_ptr<QueueContext> const& queue,
	    HWND target,
	    fyuu_rhi::d3d12::Resource const& source,
	    Present const& command
	);

	D3D12_RECT NativeRect(RenderArea const& area) noexcept {
		return {
		    .left = area.x,
		    .top = area.y,
		    .right = area.x + static_cast<LONG>(area.width),
		    .bottom = area.y + static_cast<LONG>(area.height)
		};
	}

	UINT NativeSubresource(
	    D3D12_RESOURCE_DESC const& resource,
	    std::uint32_t mip_level,
	    std::uint32_t array_layer
	) noexcept {
		return mip_level + array_layer * resource.MipLevels;
	}

	D3D12_CPU_DESCRIPTOR_HANDLE NativeDescriptor(
	    fyuu_rhi::d3d12::View const& view,
	    fyuu_rhi::d3d12::View::Type type
	) {
		return view.descriptors[static_cast<std::size_t>(type)].CPU();
	}

	bool CoversWholeMip(
	    RenderArea const& area,
	    fyuu_rhi::d3d12::Resource const& resource,
	    fyuu_rhi::d3d12::View const& view
	) noexcept {
		auto resource_desc = resource.allocation->GetResource()->GetDesc();
		auto width = resource_desc.Width >> view.base_mip_level;
		if (width == 0u) {
			width = 1u;
		}
		auto height = resource_desc.Height >> view.base_mip_level;
		if (height == 0u) {
			height = 1u;
		}
		return area.x == 0 && area.y == 0 && area.width == width && area.height == height;
	}

	void DiscardView(
	    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> const& commands,
	    fyuu_rhi::d3d12::Resource const& resource,
	    fyuu_rhi::d3d12::View const& view,
	    RenderArea const& area
	) {
		auto resource_desc = resource.allocation->GetResource()->GetDesc();
		auto rect = NativeRect(area);
		for (std::uint32_t layer = 0u; layer < view.array_layer_count; ++layer) {
			for (std::uint32_t mip = 0u; mip < view.mip_level_count; ++mip) {
				auto level = view.base_mip_level + mip;
				auto width = (std::max)(resource_desc.Width >> level, UINT64{1u});
				auto height = (std::max)(resource_desc.Height >> level, UINT{1u});
				bool whole_mip =
				    area.x == 0 && area.y == 0 && area.width == width && area.height == height;
				/// @brief Full-subresource discard initializes attachment metadata; a
				/// rectangle, even one covering the mip, is not the same native operation.
				D3D12_DISCARD_REGION region{
				    .NumRects = whole_mip ? 0u : 1u,
				    .pRects = whole_mip ? nullptr : &rect,
				    .FirstSubresource = NativeSubresource(
				        resource_desc,
				        view.base_mip_level + mip,
				        view.base_array_layer + layer
				    ),
				    .NumSubresources = 1u
				};
				commands->DiscardResource(resource.allocation->GetResource(), &region);
			}
		}
	}

	void ResolveView(
	    Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> const& commands,
	    fyuu_rhi::d3d12::Resource const& source,
	    fyuu_rhi::d3d12::View const& source_view,
	    fyuu_rhi::d3d12::Resource const& destination,
	    fyuu_rhi::d3d12::View const& destination_view
	) {
		if (source_view.mip_level_count != destination_view.mip_level_count ||
		    source_view.array_layer_count != destination_view.array_layer_count) {
			throw std::invalid_argument("D3D12 resolve views have different subresource ranges");
		}
		auto source_desc = source.allocation->GetResource()->GetDesc();
		auto destination_desc = destination.allocation->GetResource()->GetDesc();
		for (std::uint32_t layer = 0u; layer < source_view.array_layer_count; ++layer) {
			for (std::uint32_t mip = 0u; mip < source_view.mip_level_count; ++mip) {
				commands->ResolveSubresource(
				    destination.allocation->GetResource(),
				    NativeSubresource(
				        destination_desc,
				        destination_view.base_mip_level + mip,
				        destination_view.base_array_layer + layer
				    ),
				    source.allocation->GetResource(),
				    NativeSubresource(
				        source_desc,
				        source_view.base_mip_level + mip,
				        source_view.base_array_layer + layer
				    ),
				    destination_view.format
				);
			}
		}
	}

	/// Command visitor. Its mutable state mirrors D3D12 binding/rendering state, while
	/// Present commands consume reservations prepared serially before recording starts.
	struct Recorder {

		std::span<std::reference_wrapper<fyuu_rhi::d3d12::Resource> const> resources;
		std::span<std::reference_wrapper<fyuu_rhi::d3d12::View> const> views;
		std::span<std::reference_wrapper<fyuu_rhi::d3d12::Pipeline> const> pipelines;
		std::span<std::reference_wrapper<fyuu_rhi::d3d12::PipelineResourceGroup> const> groups;
		Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> const& commands;
		std::vector<PresentationWork>* presentations;
		std::vector<ManagedDescriptorRange>* temporary_descriptors;
		std::size_t presentation_index = 0u;
		fyuu_rhi::d3d12::Pipeline const* pipeline = nullptr;
		std::optional<BeginRendering> rendering;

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
			auto rect = NativeRect(value.area);
			D3D12_VIEWPORT viewport{
			    .TopLeftX = static_cast<float>(value.area.x),
			    .TopLeftY = static_cast<float>(value.area.y),
			    .Width = static_cast<float>(value.area.width),
			    .Height = static_cast<float>(value.area.height),
			    .MinDepth = 0.0f,
			    .MaxDepth = 1.0f
			};
			commands->RSSetViewports(1u, &viewport);
			commands->RSSetScissorRects(1u, &rect);
			std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> render_targets;
			render_targets.reserve(value.colors.size());
			for (auto const& color : value.colors) {
				auto const& view = views[color.view].get();
				render_targets.emplace_back(
				    NativeDescriptor(view, fyuu_rhi::d3d12::View::Type::RenderTarget)
				);
				if (color.load == LoadOperation::Clear) {
					float clear[] =
					    {color.clear.red, color.clear.green, color.clear.blue, color.clear.alpha};
					auto whole_mip =
					    CoversWholeMip(value.area, resources[color.resource].get(), view);
					commands->ClearRenderTargetView(
					    NativeDescriptor(view, fyuu_rhi::d3d12::View::Type::RenderTarget),
					    clear,
					    whole_mip ? 0u : 1u,
					    whole_mip ? nullptr : &rect
					);
				} else if (color.load == LoadOperation::Discard) {
					DiscardView(commands, resources[color.resource].get(), view, value.area);
				}
			}
			D3D12_CPU_DESCRIPTOR_HANDLE depth{};
			D3D12_CPU_DESCRIPTOR_HANDLE* depth_ptr = nullptr;
			if (value.depth_stencil) {
				auto const& view = views[value.depth_stencil->view].get();
				depth = NativeDescriptor(view, fyuu_rhi::d3d12::View::Type::DepthStencil);
				depth_ptr = &depth;
				UINT flags = 0u;
				if (value.depth_stencil->depth_load == LoadOperation::Clear) {
					flags |= D3D12_CLEAR_FLAG_DEPTH;
				}
				if (value.depth_stencil->stencil_load == LoadOperation::Clear) {
					flags |= D3D12_CLEAR_FLAG_STENCIL;
				}
				/// @brief Implement discarded aspects by clearing them, not by discarding
				/// the combined attachment. This initializes first-use metadata without
				/// invalidating an aspect whose load operation requires preservation.
				if (value.depth_stencil->depth_load == LoadOperation::Discard) {
					flags |= D3D12_CLEAR_FLAG_DEPTH;
				}
				bool has_stencil = view.format == DXGI_FORMAT_D24_UNORM_S8_UINT ||
				    view.format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
				if (has_stencil && value.depth_stencil->stencil_load == LoadOperation::Discard) {
					flags |= D3D12_CLEAR_FLAG_STENCIL;
				}
				if (flags != 0u) {
					auto whole_mip = CoversWholeMip(
					    value.area,
					    resources[value.depth_stencil->resource].get(),
					    view
					);
					commands->ClearDepthStencilView(
					    depth,
					    static_cast<D3D12_CLEAR_FLAGS>(flags),
					    value.depth_stencil->clear_depth,
					    static_cast<UINT8>(value.depth_stencil->clear_stencil),
					    whole_mip ? 0u : 1u,
					    whole_mip ? nullptr : &rect
					);
				}
			}
			commands->OMSetRenderTargets(
			    static_cast<UINT>(render_targets.size()),
			    render_targets.data(),
			    FALSE,
			    depth_ptr
			);
			rendering = value;
		}

		void operator()(EndRendering const&) {
			if (!rendering) {
				throw std::logic_error("D3D12 EndRendering without BeginRendering");
			}
			for (auto const& color : rendering->colors) {
				if (color.resolve_resource) {
					ResolveView(
					    commands,
					    resources[color.resource].get(),
					    views[color.view].get(),
					    resources[color.resolve_resource.value()].get(),
					    views[color.resolve_view.value()].get()
					);
				}
				if (color.store == StoreOperation::Discard) {
					DiscardView(
					    commands,
					    resources[color.resource].get(),
					    views[color.view].get(),
					    rendering->area
					);
				}
			}
			/// @note Discarded depth/stencil stores need no native operation. Keeping
			/// their contents is legal and avoids invalidating the other stored aspect.
			rendering.reset();
		}

		void operator()(BindPipeline const& value) {
			pipeline = &pipelines[value.pipeline].get();
			if (pipeline->ray_tracing) {
				Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList4> ray_commands;
				fyuu_rhi::d3d12::ThrowIfFailed(commands.As(&ray_commands));
				ray_commands->SetPipelineState1(pipeline->ray_tracing->pipeline.Get());
			} else {
				commands->SetPipelineState(pipeline->impl.Get());
			}
			if (pipeline->compute) {
				commands->SetComputeRootSignature(pipeline->root_signature.Get());
			} else {
				commands->SetGraphicsRootSignature(pipeline->root_signature.Get());
				if (!pipeline->mesh) {
					commands->IASetPrimitiveTopology(pipeline->primitive_topology);
				}
			}
		}

		void operator()(BindResourceGroup const& value) {
			if (!pipeline) {
				throw std::logic_error("D3D12 resource group requires a bound pipeline");
			}
			auto const& group = groups[value.group].get();
			if (group.root_signature.Get() != pipeline->root_signature.Get()) {
				throw std::invalid_argument("D3D12 resource group root signature mismatch");
			}
			if (group.space != value.space) {
				throw std::invalid_argument("D3D12 resource group space mismatch");
			}
			if (!value.additional_buffer_offsets.empty() &&
			    value.additional_buffer_offsets.size() != group.dynamic_buffers.size()) {
				throw std::invalid_argument(
				    "D3D12 dynamic-offset count does not match the resource group"
				);
			}
			ID3D12DescriptorHeap* heaps[] = {
			    group.resource_heap.Native(),
			    group.sampler_heap.Native()
			};
			UINT count = 0u;
			ID3D12DescriptorHeap* active[2]{};
			for (auto heap : heaps) {
				if (heap) {
					active[count++] = heap;
				}
			}
			if (count) {
				commands->SetDescriptorHeaps(count, active);
			}
			std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> table_handles;
			table_handles.reserve(group.tables.size());
			std::ranges::transform(
			    group.tables,
			    std::back_inserter(table_handles),
			    [](auto const& table) {
				    return table.descriptors.GPU();
			    }
			);
			if (!value.additional_buffer_offsets.empty()) {
				Microsoft::WRL::ComPtr<ID3D12Device> device;
				ThrowIfFailed(pipeline->root_signature->GetDevice(IID_PPV_ARGS(&device)));
				auto temporary_base = temporary_descriptors->size();
				auto dynamic_table_count = std::ranges::count_if(
				    std::views::iota(std::size_t{0u}, group.tables.size()),
				    [&](std::size_t table) {
					    return std::ranges::any_of(
					        group.dynamic_buffers,
					        [table](auto const& binding) {
						        return binding.table == table;
					        }
					    );
				    }
				);
				temporary_descriptors->reserve(
				    temporary_base + static_cast<std::size_t>(dynamic_table_count)
				);
				std::vector<std::size_t> temporary_tables(
				    group.tables.size(),
				    (std::numeric_limits<std::size_t>::max)()
				);
				std::ranges::for_each(
				    std::views::iota(std::size_t{0u}, group.tables.size()),
				    [&](std::size_t table_index) {
					    if (!std::ranges::any_of(
					            group.dynamic_buffers,
					            [table_index](auto const& binding) {
						            return binding.table == table_index;
					            }
					        )) {
						    return;
					    }
					    auto const& table = group.tables[table_index];
					    auto descriptors =
					        group.resource_descriptors.Allocate(table.descriptors.Count());
					    // Every descriptor in a dynamic-buffer table is rebuilt below with
					    // its submitted offset. Do not copy from the persistent shader-visible
					    // table: D3D12 shader-visible heaps are CPU write-only and therefore
					    // cannot be CopyDescriptorsSimple sources.
					    table_handles[table_index] = descriptors.GPU();
					    temporary_tables[table_index] = temporary_descriptors->size();
					    temporary_descriptors->emplace_back(std::move(descriptors));
				    }
				);
				std::ranges::for_each(
				    std::views::iota(std::size_t{0u}, group.dynamic_buffers.size()),
				    [&](std::size_t index) {
					    auto const& binding = group.dynamic_buffers[index];
					    auto offset = value.additional_buffer_offsets[index];
					    if (offset > binding.capacity - binding.base_offset ||
						    binding.size > binding.capacity - binding.base_offset - offset) {
						    throw std::out_of_range(
						        "D3D12 dynamic buffer offset exceeds the bound buffer"
						    );
					    }
					    auto final_offset = binding.base_offset + offset;
					    auto destination =
					        (*temporary_descriptors)[temporary_tables[binding.table]].CPU(
					            binding.descriptor
					        );
					    if (binding.uniform) {
						    constexpr auto alignment =
						        D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
						    if (final_offset % alignment != 0u) {
							    throw std::invalid_argument(
							        "D3D12 dynamic constant-buffer offset must be 256-byte aligned"
							    );
						    }
						    auto aligned_size = (binding.size + alignment - 1u) & ~(alignment - 1u);
						    D3D12_CONSTANT_BUFFER_VIEW_DESC descriptor{
						        .BufferLocation =
						            binding.resource->GetGPUVirtualAddress() + final_offset,
						        .SizeInBytes = static_cast<UINT>(aligned_size)
						    };
						    device->CreateConstantBufferView(&descriptor, destination);
					    } else {
						    if (final_offset % sizeof(std::uint32_t) != 0u ||
							    binding.size % sizeof(std::uint32_t) != 0u) {
							    throw std::invalid_argument(
							        "D3D12 dynamic storage-buffer range is invalid"
							    );
						    }
						    if (binding.writable) {
							    D3D12_UNORDERED_ACCESS_VIEW_DESC descriptor;
							    descriptor.Format = DXGI_FORMAT_R32_TYPELESS;
							    descriptor.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
							    descriptor.Buffer = {
							        .FirstElement = final_offset / sizeof(std::uint32_t),
							        .NumElements =
							            static_cast<UINT>(binding.size / sizeof(std::uint32_t)),
							        .StructureByteStride = 0u,
							        .CounterOffsetInBytes = 0u,
							        .Flags = D3D12_BUFFER_UAV_FLAG_RAW
							    };
							    device->CreateUnorderedAccessView(
							        binding.resource.Get(),
							        nullptr,
							        &descriptor,
							        destination
							    );
						    } else {
							    D3D12_SHADER_RESOURCE_VIEW_DESC descriptor{};
							    descriptor.Format = DXGI_FORMAT_R32_TYPELESS;
							    descriptor.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
							    descriptor.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
							    descriptor.Buffer = {
							        .FirstElement = final_offset / sizeof(std::uint32_t),
							        .NumElements = static_cast<UINT>(binding.size / sizeof(std::uint32_t)),
							        .StructureByteStride = 0u,
							        .Flags = D3D12_BUFFER_SRV_FLAG_RAW
							    };
							    device->CreateShaderResourceView(binding.resource.Get(), &descriptor, destination);
						    }
					    }
				    }
				);
			}
			for (std::size_t index = 0u; index < group.tables.size(); ++index) {
				auto const& table = group.tables[index];
				if (pipeline->compute) {
					commands->SetComputeRootDescriptorTable(
					    table.root_parameter,
					    table_handles[index]
					);
				} else {
					commands->SetGraphicsRootDescriptorTable(
					    table.root_parameter,
					    table_handles[index]
					);
				}
			}
		}

		void operator()(SetPipelineConstants const& value) {
			if (!pipeline) {
				throw std::logic_error("D3D12 pipeline constants require a bound pipeline");
			}
			// Resolved against the pipeline bound earlier in this command list, not the one
			// bound at draw time: SetPipelineConstants must follow its BindPipeline.
			auto range =
			    std::ranges::find_if(pipeline->constant_ranges, [&value](auto const& candidate) {
				    return candidate.abi_slot == value.slot && candidate.abi_space == value.space;
			    });
			if (range == pipeline->constant_ranges.end()) {
				throw std::invalid_argument(
				    "D3D12 pipeline has no matching pipeline-constant range"
				);
			}
			if (value.offset > range->size || value.data.size() > range->size - value.offset) {
				throw std::out_of_range(
				    "D3D12 pipeline-constant write exceeds its reflected range"
				);
			}

			auto value_count = static_cast<UINT>(value.data.size() / sizeof(std::uint32_t));
			auto destination_offset = static_cast<UINT>(value.offset / sizeof(std::uint32_t));
			if (pipeline->compute) {
				commands->SetComputeRoot32BitConstants(
				    range->root_parameter,
				    value_count,
				    value.data.data(),
				    destination_offset
				);
			} else {
				commands->SetGraphicsRoot32BitConstants(
				    range->root_parameter,
				    value_count,
				    value.data.data(),
				    destination_offset
				);
			}
		}

		void operator()(BindVertexBuffer const& value) {
			auto resource = NativeResource(resources, value.resource);
			D3D12_VERTEX_BUFFER_VIEW view{
			    .BufferLocation = resource->GetGPUVirtualAddress() + value.offset,
			    .SizeInBytes = static_cast<UINT>(resource->GetDesc().Width - value.offset),
			    .StrideInBytes = value.stride
			};
			commands->IASetVertexBuffers(value.slot, 1u, &view);
		}

		void operator()(BindIndexBuffer const& value) {
			auto resource = NativeResource(resources, value.resource);
			D3D12_INDEX_BUFFER_VIEW view{
			    .BufferLocation = resource->GetGPUVirtualAddress() + value.offset,
			    .SizeInBytes = static_cast<UINT>(resource->GetDesc().Width - value.offset),
			    .Format =
			        value.type == IndexType::Uint16 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT
			};
			commands->IASetIndexBuffer(&view);
		}

		void operator()(Viewport const& value) {
			if (value.clip_space == ClipSpace::YDown) {
				throw std::invalid_argument("d3d12 does not support the YDown clip-space convention");
			}
			D3D12_VIEWPORT viewport{
			    value.x,
			    value.y,
			    value.width,
			    value.height,
			    value.minimum_depth,
			    value.maximum_depth
			};
			commands->RSSetViewports(1u, &viewport);
		}

		void operator()(Scissor const& value) {
			D3D12_RECT rect{
			    value.x,
			    value.y,
			    value.x + static_cast<LONG>(value.width),
			    value.y + static_cast<LONG>(value.height)
			};
			commands->RSSetScissorRects(1u, &rect);
		}

		void operator()(Draw const& value) {
			if (pipeline && pipeline->compute) {
				throw std::invalid_argument("Draw requires a bound D3D12 graphics pipeline");
			}
			if (pipeline && pipeline->mesh) {
				throw std::invalid_argument("A mesh pipeline requires DrawMeshTasks");
			}
			commands->DrawInstanced(
			    value.vertex_count,
			    value.instance_count,
			    value.first_vertex,
			    value.first_instance
			);
		}
		void operator()(DrawIndexed const& value) {
			if (pipeline && pipeline->compute) {
				throw std::invalid_argument("DrawIndexed requires a bound D3D12 graphics pipeline");
			}
			if (pipeline && pipeline->mesh) {
				throw std::invalid_argument("A mesh pipeline requires DrawMeshTasks");
			}
			commands->DrawIndexedInstanced(
			    value.index_count,
			    value.instance_count,
			    value.first_index,
			    value.vertex_offset,
			    value.first_instance
			);
		}
		void operator()(DrawMeshTasks const& value) {
			if (!pipeline || !pipeline->mesh) {
				throw std::invalid_argument("DrawMeshTasks requires a bound D3D12 mesh pipeline");
			}
			if (value.group_count_x >= 65536u || value.group_count_y >= 65536u ||
			    value.group_count_z >= 65536u ||
			    std::uint64_t{value.group_count_x} * value.group_count_y * value.group_count_z >
			        (1u << 22u)) {
				throw std::out_of_range("DrawMeshTasks exceeds the D3D12 workgroup limits");
			}
			Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList6> mesh_commands;
			fyuu_rhi::d3d12::ThrowIfFailed(commands.As(&mesh_commands));
			mesh_commands->DispatchMesh(
			    value.group_count_x,
			    value.group_count_y,
			    value.group_count_z
			);
		}

		void operator()(BuildAccelerationStructure const& value) {
			auto const& destination = resources[value.destination].get();
			auto const& input = resources[value.input].get();
			auto const& scratch = resources[value.scratch].get();
			auto* target = destination.allocation->GetResource();
			auto* input_buffer = input.allocation->GetResource();
			auto* scratch_buffer = scratch.allocation->GetResource();
			if (!destination.acceleration || !input.acceleration_input ||
			    !scratch.acceleration_scratch ||
			    scratch_buffer->GetDesc().Width < destination.acceleration->scratch_size) {
				throw std::invalid_argument("Invalid D3D12 acceleration structure build resources");
			}
			auto const& acceleration = *destination.acceleration;
			auto const input_address = input_buffer->GetGPUVirtualAddress();
			auto geometry = fyuu_rhi::d3d12::AccelerationGeometry(
			    input_address,
			    acceleration.count
			);
			D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC build{};
			build.DestAccelerationStructureData = target->GetGPUVirtualAddress();
			build.ScratchAccelerationStructureData = scratch_buffer->GetGPUVirtualAddress();
			build.Inputs.Type = acceleration.type;
			build.Inputs.Flags =
			    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
			build.Inputs.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY;
			if (acceleration.type ==
			    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL) {
				if (input_buffer->GetDesc().Width <
				    std::uint64_t{acceleration.count} * 36u) {
					throw std::invalid_argument("The D3D12 BLAS vertex buffer is too small");
				}
				build.Inputs.NumDescs = 1u;
				build.Inputs.pGeometryDescs = &geometry;
			} else {
				if (input_address != acceleration.instance_input) {
					throw std::invalid_argument(
					    "The D3D12 TLAS requires its packed instance buffer"
					);
				}
				build.Inputs.NumDescs = acceleration.count;
				build.Inputs.InstanceDescs = input_address;
			}
			Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList4> ray_commands;
			fyuu_rhi::d3d12::ThrowIfFailed(commands.As(&ray_commands));
			ray_commands->BuildRaytracingAccelerationStructure(&build, 0u, nullptr);
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
			barrier.UAV.pResource = target;
			commands->ResourceBarrier(1u, &barrier);
		}

		void operator()(TraceRays const& value) {
			if (!pipeline || !pipeline->ray_tracing) {
				throw std::invalid_argument(
				    "TraceRays requires a bound D3D12 ray tracing pipeline"
				);
			}
			if (value.depth == 0u ||
			    std::uint64_t{value.width} * value.height >
			        D3D12_RAYTRACING_MAX_RAY_GENERATION_SHADER_THREADS / value.depth) {
				throw std::out_of_range("TraceRays exceeds the D3D12 ray dispatch limits");
			}
			auto descriptor = pipeline->ray_tracing->tables;
			descriptor.Width = value.width;
			descriptor.Height = value.height;
			descriptor.Depth = value.depth;
			Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList4> ray_commands;
			fyuu_rhi::d3d12::ThrowIfFailed(commands.As(&ray_commands));
			ray_commands->DispatchRays(&descriptor);
		}

		void operator()(Dispatch const& value) {
			if (!pipeline || !pipeline->compute || pipeline->ray_tracing) {
				throw std::invalid_argument("Dispatch requires a bound D3D12 compute pipeline");
			}
			commands->Dispatch(value.group_count_x, value.group_count_y, value.group_count_z);
		}
		void operator()(CopyBuffer const& value) {
			commands->CopyBufferRegion(
			    NativeResource(resources, value.destination),
			    value.destination_offset,
			    NativeResource(resources, value.source),
			    value.source_offset,
			    value.size
			);
		}
		void operator()(WriteBuffer const& value) {
			auto* resource = NativeResource(resources, value.resource);
			auto desc = resource->GetDesc();
			if (value.offset > desc.Width || value.data.size() > desc.Width - value.offset) {
				throw std::out_of_range("D3D12 write exceeds the buffer size");
			}
			D3D12_RANGE range{value.offset, value.offset + value.data.size()};
			void* pointer = nullptr;
			auto hr = resource->Map(0u, &range, &pointer);
			if (FAILED(hr)) {
				throw std::runtime_error(std::format("D3D12 buffer Map failed: 0x{:08X}", hr));
			}
			std::memcpy(pointer, value.data.data(), value.data.size());
			resource->Unmap(0u, &range);
		}

		D3D12_TEXTURE_COPY_LOCATION BufferLocation(
		    std::size_t resource_index,
		    TextureDataLayout const& layout,
		    DXGI_FORMAT format,
		    TextureRegion const& region
		) const {
			D3D12_TEXTURE_COPY_LOCATION result{};
			result.pResource = NativeResource(resources, resource_index);
			result.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
			result.PlacedFootprint.Offset = layout.offset;
			result.PlacedFootprint.Footprint = {
			    format,
			    region.width,
			    region.height,
			    region.depth * region.array_layer_count,
			    layout.bytes_per_row
			};
			return result;
		}

		D3D12_TEXTURE_COPY_LOCATION TextureLocation(
		    std::size_t resource_index,
		    TextureRegion const& region
		) const {
			auto resource = NativeResource(resources, resource_index);
			auto desc = resource->GetDesc();
			D3D12_TEXTURE_COPY_LOCATION result{};
			result.pResource = resource;
			result.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			result.SubresourceIndex = region.mip_level + region.base_array_layer * desc.MipLevels;
			return result;
		}

		void operator()(CopyBufferToTexture const& value) {
			auto destination = NativeResource(resources, value.destination);
			auto source = BufferLocation(
			    value.source,
			    value.source_layout,
			    destination->GetDesc().Format,
			    value.destination_region
			);
			auto target = TextureLocation(value.destination, value.destination_region);
			commands->CopyTextureRegion(
			    &target,
			    value.destination_region.offset_x,
			    value.destination_region.offset_y,
			    value.destination_region.offset_z,
			    &source,
			    nullptr
			);
		}
		void operator()(CopyTextureToBuffer const& value) {
			auto source_resource = NativeResource(resources, value.source);
			auto source = TextureLocation(value.source, value.source_region);
			auto target = BufferLocation(
			    value.destination,
			    value.destination_layout,
			    source_resource->GetDesc().Format,
			    value.source_region
			);
			D3D12_BOX box{
			    value.source_region.offset_x,
			    value.source_region.offset_y,
			    value.source_region.offset_z,
			    value.source_region.offset_x + value.source_region.width,
			    value.source_region.offset_y + value.source_region.height,
			    value.source_region.offset_z + value.source_region.depth
			};
			commands->CopyTextureRegion(&target, 0u, 0u, 0u, &source, &box);
		}
		void operator()(CopyTexture const& value) {
			auto source = TextureLocation(value.source, value.source_region);
			auto target = TextureLocation(value.destination, value.destination_region);
			D3D12_BOX box{
			    value.source_region.offset_x,
			    value.source_region.offset_y,
			    value.source_region.offset_z,
			    value.source_region.offset_x + value.source_region.width,
			    value.source_region.offset_y + value.source_region.height,
			    value.source_region.offset_z + value.source_region.depth
			};
			commands->CopyTextureRegion(
			    &target,
			    value.destination_region.offset_x,
			    value.destination_region.offset_y,
			    value.destination_region.offset_z,
			    &source,
			    &box
			);
		}
		void operator()(Present const& value) {
			if (!presentations || presentation_index >= presentations->size()) {
				throw std::logic_error("D3D12 presentation work was not prepared");
			}
			auto& work = (*presentations)[presentation_index++];
			if (work.source != value.source) {
				throw std::logic_error("D3D12 presentation work does not match its command");
			}
			Transition(
			    commands,
			    work.back_buffer,
			    D3D12_RESOURCE_STATE_PRESENT,
			    D3D12_RESOURCE_STATE_COPY_DEST
			);
			commands->CopyResource(work.back_buffer.Get(), NativeResource(resources, value.source));
			Transition(
			    commands,
			    work.back_buffer,
			    D3D12_RESOURCE_STATE_COPY_DEST,
			    D3D12_RESOURCE_STATE_PRESENT
			);
		}
	};

	/// Per-batch state spanning preparation, recording, and submission.

	/**
	 * @brief Selects the flip-model storage format without changing encoded source pixels.
	 * @note CopyResource preserves bits between UNORM and sRGB formats in the same
	 * type group. The source render target retains its sRGB view and conversion.
	 */
	DXGI_FORMAT PresentationFormat(DXGI_FORMAT format) noexcept {
		switch (format) {
			case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
				return DXGI_FORMAT_R8G8B8A8_UNORM;
			case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
				return DXGI_FORMAT_B8G8R8A8_UNORM;
			default:
				return format;
		}
	}

	/// @brief Creates a flip-model swapchain with copy-compatible source storage.
	QueueContext::PresentationContext::SwapChain CreateSwapChain(
	    std::shared_ptr<QueueContext> const& queue,
	    HWND window,
	    fyuu_rhi::d3d12::Resource const& source,
	    std::uint32_t buffer_count
	) {
		constexpr std::uint32_t MinimumFlipModelBufferCount = 2u;
		constexpr DXGI_SAMPLE_DESC FlipModelSampling = {1u, 0u};
		if (!window || buffer_count < MinimumFlipModelBufferCount) {
			throw std::invalid_argument("D3D12 presentation target or buffer count is invalid");
		}
		auto resource_desc = source.allocation->GetResource()->GetDesc();
		if (resource_desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
		    resource_desc.DepthOrArraySize != 1u || resource_desc.MipLevels != 1u ||
		    resource_desc.SampleDesc.Count != FlipModelSampling.Count ||
		    resource_desc.SampleDesc.Quality != FlipModelSampling.Quality ||
		    resource_desc.Format == DXGI_FORMAT_UNKNOWN) {
			throw std::invalid_argument(
			    "D3D12 presentation source must be a single-sampled 2D texture"
			);
		}

		auto device = GetLogicalDevice(queue->impl);
		auto adapter = GetPhysicalDevice(device);
		auto factory = GetInstance(adapter);
		auto tearing_supported = IsTearingSupported(factory);

		D3D12_RESOURCE_DESC const& desc = resource_desc;
		DXGI_SWAP_CHAIN_DESC1 swapchain_desc{
		    .Width = static_cast<UINT>(desc.Width),
		    .Height = desc.Height,
		    .Format = PresentationFormat(desc.Format),
		    .Stereo = FALSE,
		    .SampleDesc = FlipModelSampling,
		    .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
		    .BufferCount = buffer_count,
		    .Scaling = DXGI_SCALING_STRETCH,
		    .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD,
		    .AlphaMode = DXGI_ALPHA_MODE_IGNORE,
		    .Flags = tearing_supported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u
		};
		Microsoft::WRL::ComPtr<IDXGISwapChain1> base;
		ThrowIfFailed(factory->CreateSwapChainForHwnd(
		    queue->impl.Get(),
		    window,
		    &swapchain_desc,
		    nullptr,
		    nullptr,
		    &base
		));
		ThrowIfFailed(factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER));

		QueueContext::PresentationContext::SwapChain result;
		result.m_tearing_supported = tearing_supported;
		ThrowIfFailed(base.As(&result.m_impl));
		result.m_back_buffers.resize(buffer_count);
		for (UINT index = 0u; index < buffer_count; ++index) {
			ThrowIfFailed(
			    result.m_impl->GetBuffer(index, IID_PPV_ARGS(&result.m_back_buffers[index].resource))
			);
			result.m_back_buffers[index].fence_value = 0u;
		}
		return result;
	}

	/** @brief Applies DXGI exclusive ownership and rebuilds buffers after a transition. */
	void ConfigureSwapChain(
	    std::shared_ptr<QueueContext> const& queue,
	    QueueContext::PresentationContext::SwapChain& swapchain,
	    fyuu_rhi::d3d12::Resource const& source,
	    Present const& command
	) {
		DXGI_SWAP_CHAIN_DESC1 swapchain_desc{};
		ThrowIfFailed(swapchain.m_impl->GetDesc1(&swapchain_desc));
		BOOL fullscreen = FALSE;
		ThrowIfFailed(swapchain.m_impl->GetFullscreenState(&fullscreen, nullptr));
		bool const exclusive = command.mode == PresentationMode::FullScreen;
		bool const fullscreen_changed = (fullscreen != FALSE) != exclusive;
		auto const swapchain_flags = command.fullscreen_resolution ?
		    swapchain_desc.Flags | DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH :
		    swapchain_desc.Flags & ~DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
		auto source_desc = source.allocation->GetResource()->GetDesc();
		std::optional<DXGI_MODE_DESC> target_mode;
		Microsoft::WRL::ComPtr<IDXGIOutput> output;
		if (command.fullscreen_resolution) {
			ThrowIfFailed(swapchain.m_impl->GetContainingOutput(&output));
			DXGI_OUTPUT_DESC target{};
			ThrowIfFailed(output->GetDesc(&target));
			auto const requested = *command.fullscreen_resolution;
			if (fullscreen_changed || ReadDisplayResolution(target.Monitor) != requested) {
				DXGI_MODE_DESC const desired{
				    .Width = requested.width,
				    .Height = requested.height,
				    .Format = swapchain_desc.Format
				};
				DXGI_MODE_DESC matched{};
				ThrowIfFailed(output->FindClosestMatchingMode(&desired, &matched, nullptr));
				if (matched.Width != requested.width || matched.Height != requested.height) {
					throw std::invalid_argument("DXGI output does not support the requested fullscreen resolution");
				}
				target_mode = matched;
			}
		}
		if (fullscreen_changed || target_mode || swapchain_flags != swapchain_desc.Flags ||
		    swapchain.m_back_buffers.empty() ||
		    swapchain_desc.Width != source_desc.Width ||
		    swapchain_desc.Height != source_desc.Height ||
		    swapchain_desc.Format != PresentationFormat(source_desc.Format) ||
		    swapchain_desc.BufferCount != command.buffer_count) {
			std::uint64_t reusable_after = 0u;
			for (auto const& back_buffer : swapchain.m_back_buffers) {
				if (back_buffer.fence_value > reusable_after) {
					reusable_after = back_buffer.fence_value;
				}
			}
			if (reusable_after != 0u) {
				WaitForFence(queue->fence, reusable_after);
			}
			swapchain.m_back_buffers.clear();
			if (target_mode && (swapchain_desc.Flags & DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH) == 0u) {
				ThrowIfFailed(swapchain.m_impl->ResizeBuffers(
				    0u,
				    swapchain_desc.Width,
				    swapchain_desc.Height,
				    DXGI_FORMAT_UNKNOWN,
				    swapchain_flags
				));
			}
			if (fullscreen_changed) {
				auto const result = swapchain.m_impl->SetFullscreenState(
				    exclusive ? TRUE : FALSE,
				    exclusive ? output.Get() : nullptr
				);
				ThrowIfFailed(result);
				ThrowIfFailed(swapchain.m_impl->GetFullscreenState(&fullscreen, nullptr));
				if ((fullscreen != FALSE) != exclusive) {
					throw std::runtime_error("DXGI did not apply the requested fullscreen state");
				}
			}
			if (target_mode) {
				ThrowIfFailed(swapchain.m_impl->ResizeTarget(&*target_mode));
				DXGI_OUTPUT_DESC target{};
				ThrowIfFailed(output->GetDesc(&target));
				if (ReadDisplayResolution(target.Monitor) != *command.fullscreen_resolution) {
					throw std::runtime_error("DXGI did not apply the requested fullscreen resolution");
				}
			}
			ThrowIfFailed(swapchain.m_impl->ResizeBuffers(
			    command.buffer_count,
			    static_cast<UINT>(source_desc.Width),
			    source_desc.Height,
			    PresentationFormat(source_desc.Format),
			    swapchain_flags
			));
			std::vector<QueueContext::PresentationContext::BackBuffer> back_buffers(command.buffer_count);
			for (UINT index = 0u; index < command.buffer_count; ++index) {
				ThrowIfFailed(swapchain.m_impl->GetBuffer(
				    index,
				    IID_PPV_ARGS(&back_buffers[index].resource)
				));
			}
			swapchain.m_back_buffers = std::move(back_buffers);
		}
	}

	/// Acquires the swapchain frame used by one presentation command.
	PresentationWork AcquirePresentation(
	    std::shared_ptr<QueueContext> const& queue,
	    HWND target,
	    fyuu_rhi::d3d12::Resource const& source,
	    Present const& command
	) {
		if (!queue->presentation_context) {
			throw std::invalid_argument("D3D12 presentation requires a graphics queue");
		}

		std::uint64_t reusable_after = 0u;
		PresentationWork result;
		std::unique_lock<std::mutex> presentation_lock(queue->presentation_context->mutex);
		if (!queue->presentation_context->cache.Contains(target)) {
			queue->presentation_context->cache.Put(
			    target,
			    CreateSwapChain(queue, target, source, command.buffer_count)
			);
		}
		auto& swapchain = queue->presentation_context->cache.Get(target);
		ConfigureSwapChain(queue, swapchain, source, command);
		auto frame_index = swapchain.m_impl->GetCurrentBackBufferIndex();
		if (frame_index >= swapchain.m_back_buffers.size()) {
			throw std::runtime_error("D3D12 swapchain returned an invalid frame index");
		}
		auto& frame = swapchain.m_back_buffers[frame_index];
		result = {
		    .target = target,
		    .source = command.source,
		    .swapchain = swapchain.m_impl,
		    .back_buffer = frame.resource,
		    .frame_index = frame_index,
		    .vertical_sync = command.vertical_sync,
		    .tearing_supported =
		        swapchain.m_tearing_supported && command.mode != PresentationMode::FullScreen
		};
		reusable_after = frame.fence_value;
		presentation_lock.unlock();
		if (reusable_after != 0u) {
			fyuu_rhi::d3d12::WaitForFence(queue->fence, reusable_after);
		}
		return result;
	}

	/// Records one batch without touching scheduler-global mutable state. All dynamic
	/// resources and presentation frames were validated/reserved during phase 1.
	void RecordBatch(
	    PreparedBatch& prepared,
	    ExecutionPlan const& plan,
	    std::span<std::reference_wrapper<fyuu_rhi::d3d12::Resource> const> resources,
	    std::span<D3D12_RESOURCE_STATES const> stable_states,
	    std::span<std::reference_wrapper<fyuu_rhi::d3d12::View> const> views,
	    std::span<std::reference_wrapper<fyuu_rhi::d3d12::Pipeline> const> pipelines,
	    std::span<std::reference_wrapper<fyuu_rhi::d3d12::PipelineResourceGroup> const> groups
	) {
		auto const& commands = prepared.commands.m_impl;
		/// Every transition in this batch is recorded on this batch's command list.
		auto const queue = prepared.plan->queue;
		Recorder recorder{
		    resources,
		    views,
		    pipelines,
		    groups,
		    commands,
		    &prepared.presentations,
		    &prepared.commands.m_descriptors
		};
		for (auto const& node : prepared.plan->nodes) {
			for (std::size_t resource = 0u; resource < plan.first_accesses.size(); ++resource) {
				for (auto const& access : plan.first_accesses[resource]) {
					if (access.node == node.id) {
						Transition(
						    commands,
						    resources[resource].get(),
						    stable_states[resource],
						    NativeState(access.usage, access.mode, queue)
						);
					}
				}
			}
			for (auto const& barrier : prepared.plan->barriers) {
				if (barrier.destination_node != node.id) {
					continue;
				}
				auto before = barrier.CrossQueue() ?
				    D3D12_RESOURCE_STATE_COMMON :
				    NativeState(barrier.source_usage, barrier.source_mode, queue);
				Transition(
				    commands,
				    resources[barrier.resource].get(),
				    before,
				    NativeState(barrier.destination_usage, barrier.destination_mode, queue)
				);
			}
			for (auto const& command : node.commands) {
				std::visit(recorder, command);
			}
			for (auto const& barrier : prepared.plan->release_barriers) {
				if (barrier.source_node == node.id) {
					Transition(
					    commands,
					    resources[barrier.resource].get(),
					    NativeState(barrier.source_usage, barrier.source_mode, queue),
					    D3D12_RESOURCE_STATE_COMMON
					);
				}
			}
			for (std::size_t resource = 0u; resource < plan.last_accesses.size(); ++resource) {
				for (auto const& access : plan.last_accesses[resource]) {
					if (access.node != node.id) {
						continue;
					}
					bool released = std::ranges::any_of(
					    prepared.plan->release_barriers,
					    [&](auto const& barrier) {
						    return barrier.resource == resource && barrier.source_node == node.id;
					    }
					);
					if (!released) {
						Transition(
						    commands,
						    resources[resource].get(),
						    NativeState(access.usage, access.mode, queue),
						    stable_states[resource]
						);
					}
				}
			}
		}
		ThrowIfFailed(commands->Close());
		prepared.commands.m_is_open = false;
	}

} // namespace

namespace fyuu_rhi::execution {
	/** @brief Records and submits batches using already validated native bindings. */
	struct D3d12CommandExecution {
		using Batch = d3d12::PreparedBatch;
		struct QueueSubmission {
			/// Native queue shared by all indexed batches in this submission stream.
			std::shared_ptr<QueueContext> queue;
			/// Topologically ordered indices into prepared.
			std::vector<std::size_t> batches;
		};

		d3d12::CommandSchedulerContext* context;

		void RecordOneBatch(
		    std::size_t index,
		    std::deque<Batch>& prepared,
		    ExecutionPlan const& plan,
		    std::span<std::reference_wrapper<d3d12::Resource> const> resources,
		    std::span<D3D12_RESOURCE_STATES const> stable_states,
		    std::span<std::reference_wrapper<d3d12::View> const> views,
		    std::span<std::reference_wrapper<d3d12::Pipeline> const> pipelines,
		    std::span<std::reference_wrapper<d3d12::PipelineResourceGroup> const> resource_groups,
		    StopTokenView stop_token,
		    std::atomic_bool& cancelled
		) const {
			if (cancelled.load(std::memory_order_acquire) || stop_token.stop_requested()) {
				cancelled.store(true, std::memory_order_release);
				return;
			}
			try {
				RecordBatch(
				    prepared[index],
				    plan,
				    resources,
				    stable_states,
				    views,
				    pipelines,
				    resource_groups
				);
			} catch (...) {
				prepared[index].recording_error = std::current_exception();
				prepared[index].commands.m_owner.reset();
				prepared[index].commands.m_impl.Reset();
			}
		}
		void RecordBatches(
		    std::deque<Batch>& prepared,
		    ExecutionPlan const& plan,
		    std::span<std::reference_wrapper<d3d12::Resource> const> resources,
		    std::span<D3D12_RESOURCE_STATES const> stable_states,
		    std::span<std::reference_wrapper<d3d12::View> const> views,
		    std::span<std::reference_wrapper<d3d12::Pipeline> const> pipelines,
		    std::span<std::reference_wrapper<d3d12::PipelineResourceGroup> const> resource_groups,
		    StopTokenView stop_token,
		    std::atomic_bool& cancelled
		) const;

		void SubmitOneQueue(
		    std::size_t queue_index,
		    std::deque<Batch>& prepared,
		    std::span<QueueSubmission> queue_submissions
		) const {
			auto& submission = queue_submissions[queue_index];
			auto const& queue = submission.queue;
			// A merged submission publishes all of its batches at once, so every batch
			// from the first one without a completed Signal onwards is marked Failed
			// together: none of their fences will ever be signaled.
			auto FailBatches = [&](std::size_t first_failed, std::exception_ptr error) {
				for (; first_failed < submission.batches.size(); ++first_failed) {
					auto& failed = prepared[submission.batches[first_failed]];
					if (!failed.submission_error) {
						failed.submission_error = error;
					}
					failed.submission_state.store(
					    PreparedBatch::SubmissionState::Failed,
					    std::memory_order_release
					);
					failed.submission_state.notify_all();
				}
			};
			// Submits batches [begin, end) of this queue as one ExecuteCommandLists,
			// then signals and presents them in batch order. Returns false when the
			// submission failed, after FailBatches published the failure.
			auto Flush = [&](std::size_t begin, std::size_t end) -> bool {
				if (begin == end) {
					return true;
				}
				// One lock hold covers fence reservation, submission, and presentation,
				// so fence values are signaled in the order they were reserved even
				// when several executions submit to this queue at the same time.
				std::unique_lock<std::mutex> submission_lock(queue->submission_mutex);
				auto next_fence = queue->next_fence_value;
				// Every batch of the merged call is signaled before any Present, so the
				// batch fences are reserved first and the presentation fences follow.
				auto next_presentation_fence = next_fence + (end - begin);
				for (std::size_t position = begin; position < end; ++position) {
					auto& batch = prepared[submission.batches[position]];
					batch.reserved_fence = next_fence++;
					if (!batch.presentations.empty()) {
						batch.presentation_fence = next_presentation_fence++;
					}
				}
				queue->next_fence_value = next_presentation_fence;
				// Only batches whose Signal completed may Present.
				std::size_t signaled = begin;
				try {
					for (std::size_t position = begin; position < end; ++position) {
						auto& batch = prepared[submission.batches[position]];
						for (auto dependency : batch.plan->dependencies) {
							auto& source = prepared[dependency];
							if (source.commands.m_owner == queue) {
								// Submission order already satisfies dependencies within one queue.
								continue;
							}
							ThrowIfFailed(queue->impl->Wait(
							    source.commands.m_owner->fence.Get(),
							    source.reserved_fence
							));
						}
					}
					std::vector<ID3D12CommandList*> lists;
					lists.reserve(end - begin);
					for (std::size_t position = begin; position < end; ++position) {
						lists.emplace_back(
						    prepared[submission.batches[position]].commands.m_impl.Get()
						);
					}
					{
						queue->impl->ExecuteCommandLists(
						    static_cast<UINT>(lists.size()),
						    lists.data()
						);
					}
					for (std::size_t position = begin; position < end; ++position) {
						auto& batch = prepared[submission.batches[position]];
						batch.execution_started = true;
						ThrowIfFailed(
						    queue->impl->Signal(queue->fence.Get(), batch.reserved_fence)
						);
						batch.commands.m_fence_value = batch.reserved_fence;
						batch.submission_state.store(
						    PreparedBatch::SubmissionState::Signaled,
						    std::memory_order_release
						);
						batch.submission_state.notify_all();
						signaled = position + 1u;
					}
				} catch (...) {
					FailBatches(signaled, std::current_exception());
				}
				// Present runs after the merged ExecuteCommandLists, per batch in
				// order. A batch whose fence was signaled still presents when a later
				// batch failed, matching the per-batch submission path.
				for (std::size_t position = begin; position < signaled; ++position) {
					auto& batch = prepared[submission.batches[position]];
					for (auto const& presentation : batch.presentations) {
						try {
							auto const present_result = presentation.swapchain->Present(
							    presentation.vertical_sync ? 1u : 0u,
							    !presentation.vertical_sync && presentation.tearing_supported ?
							        DXGI_PRESENT_ALLOW_TEARING :
							        0u
							);
							if (FAILED(present_result)) {
								// A lost device announces itself here, and the reason it reports
								// is what tells an application to rebuild rather than retry.
								ThrowIfDeviceLost(present_result, GetLogicalDevice(queue->impl));
							}
						} catch (...) {
							if (!batch.submission_error) {
								batch.submission_error = std::current_exception();
							}
						}
					}
					if (batch.presentations.empty()) {
						continue;
					}
					// Signal after every Present so both token completion and frame reuse
					// cover DXGI's references to the back buffer, not merely the preceding
					// copy list.
					try {
						ThrowIfFailed(
						    queue->impl->Signal(queue->fence.Get(), batch.presentation_fence)
						);
						batch.commands.m_fence_value = batch.presentation_fence;
					} catch (...) {
						if (!batch.submission_error) {
							batch.submission_error = std::current_exception();
						}
						// Never publish an unsignaled fence into the swapchain cache.
						continue;
					}
					for (auto const& presentation : batch.presentations) {
						std::unique_lock<std::mutex> presentation_lock(
						    queue->presentation_context->mutex
						);
						auto& cache = queue->presentation_context->cache;
						if (!cache.Contains(presentation.target)) {
							continue;
						}
						auto& cached = cache.Get(presentation.target);
						if (cached.m_impl.Get() == presentation.swapchain.Get() &&
						    presentation.frame_index < cached.m_back_buffers.size()) {
							cached.m_back_buffers[presentation.frame_index].fence_value =
							    batch.presentation_fence;
						}
					}
				}
				return signaled == end;
			};
			// Batches reach the queue in plan order, and dependency publication is
			// CPU-side bookkeeping. Waiting for it happens only once everything
			// prepared so far is on the queue, and never while owning the native queue
			// lock: the producer may itself be waiting for one of these batches, and
			// concurrent graphs may reach the same pair of queues in opposite orders.
			std::size_t run_begin = 0u;
			for (std::size_t position = 0u; position < submission.batches.size(); ++position) {
				auto& batch = prepared[submission.batches[position]];
				bool blocked = false;
				bool dependency_failed = false;
				for (auto dependency : batch.plan->dependencies) {
					auto& source = prepared[dependency];
					auto source_state = source.submission_state.load(std::memory_order_acquire);
					if (source_state == PreparedBatch::SubmissionState::Failed) {
						dependency_failed = true;
						break;
					}
					if (source.commands.m_owner == queue) {
						// Submission order inside the merged call satisfies same-queue
						// dependencies; a failed producer already stopped this loop.
						continue;
					}
					if (source_state != PreparedBatch::SubmissionState::Pending || blocked) {
						continue;
					}
					blocked = true;
					// Publishing this queue's earlier batches can unblock the source.
					if (!Flush(run_begin, position)) {
						return;
					}
					run_begin = position;
				}
				if (dependency_failed) {
					FailBatches(
					    position,
					    std::make_exception_ptr(
					        std::runtime_error("D3D12 batch dependency was not submitted")
					    )
					);
					return;
				}
				if (!blocked) {
					continue;
				}
				for (auto dependency : batch.plan->dependencies) {
					auto& source = prepared[dependency];
					if (source.commands.m_owner == queue) {
						continue;
					}
					auto source_state = source.submission_state.load(std::memory_order_acquire);
					while (source_state == PreparedBatch::SubmissionState::Pending) {
						source.submission_state.wait(source_state, std::memory_order_acquire);
						source_state = source.submission_state.load(std::memory_order_acquire);
					}
					if (source_state == PreparedBatch::SubmissionState::Failed) {
						FailBatches(
						    position,
						    std::make_exception_ptr(
						        std::runtime_error("D3D12 batch dependency was not submitted")
						    )
						);
						return;
					}
				}
			}
			Flush(run_begin, submission.batches.size());
		}
		void SubmitQueues(
		    std::deque<Batch>& prepared,
		    std::span<QueueSubmission> queue_submissions
		) const;

	};

	/** @brief Validates objects and executes their complete d3d12 command graph. */
	CompletionToken ExecuteCommands(
	    d3d12::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
	) {
		auto const& plan = bindings.plan;
		auto const presentation_targets = bindings.presentation_targets;
		auto const bound_resources = bindings.resources;
		auto const bound_views = bindings.views;
		auto const bound_samplers = bindings.samplers;
		auto const bound_pipelines = bindings.pipelines;
		auto const bound_resource_groups = bindings.resource_groups;
		auto const stop_token = bindings.stop_token;
		D3d12CommandExecution execution{context};
		using QueueSubmission = D3d12CommandExecution::QueueSubmission;
		auto const& scheduler = *context;
		std::vector<std::reference_wrapper<d3d12::Resource>> resources;
		std::vector<D3D12_RESOURCE_STATES> stable_states;
		std::vector<std::reference_wrapper<d3d12::View>> views;
		std::vector<std::reference_wrapper<d3d12::Sampler>> samplers;
		std::vector<std::reference_wrapper<d3d12::Pipeline>> pipelines;
		std::vector<std::reference_wrapper<d3d12::PipelineResourceGroup>> resource_groups;
		resources.reserve(bound_resources.size());
		stable_states.reserve(bound_resources.size());
		views.reserve(bound_views.size());
		samplers.reserve(bound_samplers.size());
		pipelines.reserve(bound_pipelines.size());
		resource_groups.reserve(bound_resource_groups.size());
		std::ranges::transform(
		    bound_resources,
		    std::back_inserter(resources),
		    [](Resource const& resource) -> d3d12::Resource& {
			    if (!resource.m_impl) {
				    throw std::invalid_argument("A D3D12 execution resource is empty");
			    }
			    auto native = std::get_if<d3d12::Resource>(&resource.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument(
				        "A D3D12 execution resource uses another backend"
				    );
			    }
			    return *native;
		    }
		);
		std::ranges::transform(
		    bound_resources,
		    std::back_inserter(stable_states),
		    [](Resource const& resource) {
			    return StableState(resource.m_impl->flags);
		    }
		);
		std::ranges::transform(
		    bound_views,
		    std::back_inserter(views),
		    [](View const& view) -> d3d12::View& {
			    if (!view.m_impl) {
				    throw std::invalid_argument("A D3D12 execution view is empty");
			    }
			    auto native = std::get_if<d3d12::View>(&view.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument("A D3D12 execution view uses another backend");
			    }
			    return *native;
		    }
		);
		std::ranges::transform(
		    bound_samplers,
		    std::back_inserter(samplers),
		    [](Sampler const& sampler) -> d3d12::Sampler& {
			    if (!sampler.m_impl) {
				    throw std::invalid_argument("A D3D12 execution sampler is empty");
			    }
			    auto native = std::get_if<d3d12::Sampler>(&sampler.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument(
				        "A D3D12 execution sampler uses another backend"
				    );
			    }
			    return *native;
		    }
		);
		std::ranges::transform(
		    bound_pipelines,
		    std::back_inserter(pipelines),
		    [](Pipeline const& pipeline) -> d3d12::Pipeline& {
			    if (!pipeline.m_impl) {
				    throw std::invalid_argument("A D3D12 execution pipeline is empty");
			    }
			    auto native = std::get_if<d3d12::Pipeline>(&pipeline.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument(
				        "A D3D12 execution pipeline uses another backend"
				    );
			    }
			    return *native;
		    }
		);
		std::ranges::transform(
		    bound_resource_groups,
		    std::back_inserter(resource_groups),
		    [](PipelineResourceGroup const& group) -> d3d12::PipelineResourceGroup& {
			    if (!group.m_impl) {
				    throw std::invalid_argument("A D3D12 execution resource group is empty");
			    }
			    auto native = std::get_if<d3d12::PipelineResourceGroup>(&group.m_impl->native);
			    if (!native) {
				    throw std::invalid_argument(
				        "A D3D12 execution resource group uses another backend"
				    );
			    }
			    return *native;
		    }
		);
		/// Phase 1a validates the complete dynamic plan before consulting stop. This keeps
		/// parameter errors deterministic: cancellation cannot hide a malformed later batch.
		if (resources.size() != plan.bindings.resource_count ||
		    views.size() != plan.bindings.view_count ||
		    samplers.size() != plan.bindings.sampler_count ||
		    pipelines.size() != plan.bindings.pipeline_count ||
		    resource_groups.size() != plan.bindings.resource_group_count) {
			throw std::invalid_argument("D3D12 execution binding count mismatch");
		}

		/// Group by QueueContext rather than QueueType because logical roles may alias.
		std::vector<QueueSubmission> queue_submissions;
		std::unordered_map<std::shared_ptr<QueueContext>, std::size_t> queue_submission_indices;
		/// A swapchain frame cannot be reserved twice before either Present advances it.
		std::unordered_set<HWND> active_presentation_targets;
		for (std::size_t index = 0u; index < plan.batches.size(); ++index) {
			auto const& batch = plan.batches[index];
			if (batch.id != index) {
				throw std::invalid_argument(
				    "D3D12 execution batch IDs must match storage indices"
				);
			}
			for (auto dependency : batch.dependencies) {
				if (dependency >= index) {
					throw std::invalid_argument(
					    "D3D12 execution batches are not topologically ordered"
					);
				}
			}
			auto queue = scheduler.queues.find(batch.queue);
			if (queue == scheduler.queues.end() || !queue->second) {
				throw std::invalid_argument(
				    "D3D12 execution plan requests an unavailable queue"
				);
			}
			if (queue->second->impl->GetDesc().Type != NativeQueueType(batch.queue)) {
				throw std::invalid_argument("D3D12 execution queue type mismatch");
			}
			for (auto const& node : batch.nodes) {
				if (node.queue != batch.queue) {
					throw std::invalid_argument(
					    "D3D12 execution node and batch queue types differ"
					);
				}
				for (auto const& command : node.commands) {
					if (std::holds_alternative<BeginRendering>(command) &&
					    batch.queue != QueueType::Graphics) {
						throw std::invalid_argument(
						    "D3D12 BeginRendering requires a graphics queue"
						);
					}
					auto present = std::get_if<Present>(&command);
					if (!present) {
						continue;
					}
					if (present->target >= presentation_targets.size() ||
					    present->source >= resources.size() ||
					    !presentation_targets[present->target] ||
					    !queue->second->presentation_context) {
						throw std::invalid_argument("D3D12 presentation binding is invalid");
					}
					auto target = presentation_targets[present->target];
					if (!active_presentation_targets.emplace(target).second) {
						throw std::invalid_argument(
						    "D3D12 execution cannot present one target more than once"
						);
					}
				}
			}
		}
		/// Phase 1b performs allocation and presentation reservation serially. Failures
		/// escape on this calling thread; stop returns every list acquired so far.
		std::deque<PreparedBatch> prepared;
		for (std::size_t index = 0u; index < plan.batches.size(); ++index) {
			if (stop_token.stop_requested()) {
				d3d12::CompletionToken stopped{{}, {}, true};
				for (auto& batch : prepared) {
					stopped.command_lists.emplace_back(std::move(batch.commands));
				}
				return MakeCompletionToken(std::move(stopped));
			}
			auto const& batch = plan.batches[index];
			auto queue = scheduler.queues.find(batch.queue);
			auto [submission, inserted] =
			    queue_submission_indices.try_emplace(queue->second, queue_submissions.size());
			if (inserted) {
				queue_submissions.emplace_back(QueueSubmission{.queue = queue->second});
			}
			queue_submissions[submission->second].batches.emplace_back(index);
			prepared.emplace_back(&batch, AcquireCommands(queue->second));

			for (auto const& node : batch.nodes) {
				for (auto const& command : node.commands) {
					auto present = std::get_if<Present>(&command);
					if (!present) {
						continue;
					}
					auto target = presentation_targets[present->target];
					auto presentation = AcquirePresentation(
					    queue->second,
					    target,
					    resources[present->source].get(),
					    *present
					);
					prepared[index].presentations.emplace_back(std::move(presentation));
				}
			}
		}
		if (stop_token.stop_requested()) {
			d3d12::CompletionToken stopped{{}, {}, true};
			for (auto& batch : prepared) {
				stopped.command_lists.emplace_back(std::move(batch.commands));
			}
			return MakeCompletionToken(std::move(stopped));
		}

		/** @brief Retain only the recent per-queue working set after GPU retirement. */
		for (auto const& submission : queue_submissions) {
			for (auto index : submission.batches) {
				prepared[index].commands.m_retention_demand = submission.batches.size();
			}
		}
		/// Phase 2 records batches independently. A failing list may still reference bound
		/// resources, so it is destroyed here while those bindings are alive and never pooled.
		std::atomic_bool cancelled = false;
		execution.RecordBatches(
		    prepared,
		    plan,
		    resources,
		    stable_states,
		    views,
		    pipelines,
		    resource_groups,
		    stop_token,
		    cancelled
		);

		d3d12::CompletionToken token{};

		for (auto const& batch : prepared) {
			if (batch.recording_error) {
				token.exception = batch.recording_error;
				for (auto& current : prepared) {
					token.command_lists.emplace_back(std::move(current.commands));
				}
				return MakeCompletionToken(std::move(token));
			}
		}
		if (cancelled.load(std::memory_order_acquire) || stop_token.stop_requested()) {
			token.is_cancelled = true;
			for (auto& batch : prepared) {
				token.command_lists.emplace_back(std::move(batch.commands));
			}
			return MakeCompletionToken(std::move(token));
		}

		/// Phase 3 uses one worker per native queue and intentionally ignores stop: once
		/// submission starts, every dependency and lifetime fence must be made observable.
		execution.SubmitQueues(prepared, queue_submissions);
		for (auto const& batch : prepared) {
			/// Parallel workers write separate batches; plan order chooses a stable error.
			if (batch.submission_error) {
				token.exception = batch.submission_error;
				break;
			}
		}
		for (auto& batch : prepared) {
			if (batch.execution_started && batch.commands.m_fence_value == 0u) {
				/// Submission may have reached ExecuteCommandLists before Signal failed.
				/// Such a list cannot safely re-enter the reset/reuse pool.
				batch.commands.m_owner.reset();
			}
		}
		for (auto& batch : prepared) {
			token.command_lists.emplace_back(std::move(batch.commands));
		}
		return MakeCompletionToken(std::move(token));

	}
} // namespace fyuu_rhi::execution
#endif
#endif // !defined(__EMSCRIPTEN__)
