module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <map>
#include <set>
#include <vector>

#include <algorithm>

#include <limits>

#include <cstdint>

#include <unordered_map>

#include <optional>
#include <variant>

#include <concepts>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:execution_plan;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :execution;

/** @name Resource access analysis, barriers and command validation */
/// @{
namespace {
	using fyuu_rhi::execution::AccessMode;
	using fyuu_rhi::execution::BufferRange;
	using fyuu_rhi::execution::LoadOperation;
	using fyuu_rhi::execution::PresentationMode;
	using fyuu_rhi::execution::QueueType;
	using fyuu_rhi::execution::ResourceAccess;
	using fyuu_rhi::execution::ResourceRange;
	using fyuu_rhi::execution::ResourceUsage;
	using fyuu_rhi::execution::StoreOperation;
	using fyuu_rhi::execution::TextureRange;
	using fyuu_rhi::execution::details::ExecutionBarrier;
	using fyuu_rhi::execution::details::ExecutionBoundaryAccess;
	using fyuu_rhi::execution::details::ExecutionGraph;
	using fyuu_rhi::execution::details::ExecutionNode;

	bool CanRead(AccessMode mode) noexcept {
		return mode == AccessMode::Read || mode == AccessMode::ReadWrite;
	}

	bool CanWrite(AccessMode mode) noexcept {
		return mode == AccessMode::Write || mode == AccessMode::ReadWrite;
	}

	void ValidateIndex(std::size_t index, std::size_t count, char const* message) {
		if (index >= count) {
			throw std::out_of_range(message);
		}
	}

	void ValidateTextureRegion(fyuu_rhi::TextureRegion const& region, char const* message) {
		if (region.width == 0u || region.height == 0u || region.depth == 0u ||
		    region.array_layer_count == 0u) {
			throw std::invalid_argument(message);
		}
	}

	void ValidateTextureLayout(fyuu_rhi::TextureDataLayout const& layout, char const* message) {
		if (layout.bytes_per_row == 0u || layout.rows_per_image == 0u ||
		    layout.bytes_per_row % fyuu_rhi::TextureDataLayout::RowPitchAlignment != 0u ||
		    layout.offset % fyuu_rhi::TextureDataLayout::OffsetAlignment != 0u) {
			throw std::invalid_argument(message);
		}
	}

	void ValidateRange(ResourceRange const& range) {
		std::visit(
		    []<class T>(T const& value) {
			    if constexpr (std::same_as<T, BufferRange>) {
				    if (value.size == 0u ||
					    value.offset > (std::numeric_limits<std::size_t>::max)() - value.size) {
					    throw std::invalid_argument(
					        "Command graph contains an invalid buffer range"
					    );
				    }
			    } else if constexpr (std::same_as<T, TextureRange>) {
				    constexpr auto limit = (std::numeric_limits<std::uint32_t>::max)();
				    if (value.mip_level_count == 0u || value.array_layer_count == 0u ||
					    value.base_mip_level > limit - value.mip_level_count ||
					    value.base_array_layer > limit - value.array_layer_count) {
					    throw std::invalid_argument(
					        "Command graph contains an invalid texture range"
					    );
				    }
			    }
		    },
		    range
		);
	}

	bool RangesOverlap(ResourceRange const& lhs, ResourceRange const& rhs) noexcept {
		return std::visit(
		    []<class L, class R>(L const& a, R const& b) {
			    if constexpr (!std::same_as<L, R> || std::same_as<L, std::monostate>) {
				    return true;
			    } else if constexpr (std::same_as<L, BufferRange>) {
				    return a.offset < b.offset + b.size && b.offset < a.offset + a.size;
			    } else {
				    return a.base_mip_level < b.base_mip_level + b.mip_level_count &&
				        b.base_mip_level < a.base_mip_level + a.mip_level_count &&
				        a.base_array_layer < b.base_array_layer + b.array_layer_count &&
				        b.base_array_layer < a.base_array_layer + a.array_layer_count;
			    }
		    },
		    lhs,
		    rhs
		);
	}

	bool RangeContains(ResourceRange const& outer, ResourceRange const& inner) noexcept {
		return std::visit(
		    []<class Outer, class Inner>(Outer const& a, Inner const& b) {
			    if constexpr (std::same_as<Outer, std::monostate>) {
				    return true;
			    } else if constexpr (!std::same_as<Outer, Inner>) {
				    return false;
			    } else if constexpr (std::same_as<Outer, BufferRange>) {
				    return a.offset <= b.offset && a.offset + a.size >= b.offset + b.size;
			    } else {
				    return a.base_mip_level <= b.base_mip_level &&
				        a.base_mip_level + a.mip_level_count >=
				        b.base_mip_level + b.mip_level_count &&
				        a.base_array_layer <= b.base_array_layer &&
				        a.base_array_layer + a.array_layer_count >=
				        b.base_array_layer + b.array_layer_count;
			    }
		    },
		    outer,
		    inner
		);
	}

	ResourceRange IntersectRanges(ResourceRange const& lhs, ResourceRange const& rhs) noexcept {
		return std::visit(
		    []<class L, class R>(L const& a, R const& b) -> ResourceRange {
			    if constexpr (std::same_as<L, std::monostate>) {
				    return b;
			    } else if constexpr (std::same_as<R, std::monostate>) {
				    return a;
			    } else if constexpr (!std::same_as<L, R>) {
				    return std::monostate{};
			    } else if constexpr (std::same_as<L, BufferRange>) {
				    auto const begin = (std::max)(a.offset, b.offset);
				    auto const end = (std::min)(a.offset + a.size, b.offset + b.size);
				    return BufferRange{begin, end - begin};
			    } else {
				    auto const mip = (std::max)(a.base_mip_level, b.base_mip_level);
				    auto const layer = (std::max)(a.base_array_layer, b.base_array_layer);
				    auto const mip_end = (std::min)(a.base_mip_level + a.mip_level_count,
					                                b.base_mip_level + b.mip_level_count);
				    auto const layer_end = (std::min)(a.base_array_layer + a.array_layer_count,
					                                  b.base_array_layer + b.array_layer_count);
				    return TextureRange{mip, mip_end - mip, layer, layer_end - layer};
			    }
		    },
		    lhs,
		    rhs
		);
	}

	bool MergeRanges(ResourceRange& destination, ResourceRange const& source) noexcept {
		if (std::holds_alternative<std::monostate>(source)) {
			destination = std::monostate{};
			return true;
		}
		auto MergeInterval = [](auto& begin, auto& count, auto other_begin, auto other_count) {
			auto const end = begin + count;
			auto const other_end = other_begin + other_count;
			if (end < other_begin || other_end < begin) {
				return false;
			}
			begin = (std::min)(begin, other_begin);
			count = (std::max)(end, other_end) - begin;
			return true;
		};
		return std::visit(
		    [&]<class D, class S>(D& target, S const& value) {
			    if constexpr (std::same_as<D, std::monostate>) {
				    return true;
			    } else if constexpr (!std::same_as<D, S>) {
				    return false;
			    } else if constexpr (std::same_as<D, BufferRange>) {
				    return MergeInterval(target.offset, target.size, value.offset, value.size);
			    } else {
				    if (target.base_array_layer == value.base_array_layer &&
					    target.array_layer_count == value.array_layer_count) {
					    return MergeInterval(
					        target.base_mip_level,
					        target.mip_level_count,
					        value.base_mip_level,
					        value.mip_level_count
					    );
				    }
				    if (target.base_mip_level == value.base_mip_level &&
					    target.mip_level_count == value.mip_level_count) {
					    return MergeInterval(
					        target.base_array_layer,
					        target.array_layer_count,
					        value.base_array_layer,
					        value.array_layer_count
					    );
				    }
				    return false;
			    }
		    },
		    destination,
		    source
		);
	}

	void AddDependency(std::vector<std::size_t>& dependencies, std::size_t dependency) {
		if (std::ranges::find(dependencies, dependency) == dependencies.end()) {
			dependencies.emplace_back(dependency);
		}
	}

	void AddBoundaryAccess(
	    std::vector<ExecutionBoundaryAccess>& accesses,
	    ExecutionBoundaryAccess const& access
	) {
		for (auto const& existing : accesses) {
			if (RangeContains(existing.range, access.range)) {
				return;
			}
		}
		accesses.emplace_back(access);
	}

	/**
	 * \~english
	 * Identity of a barrier transition. Two barriers can merge their ranges only
	 * when every one of these fields matches. The ranges themselves are excluded
	 * because merging is precisely what reconciles them.
	 * \~chinese
	 * 屏障转换的标识。只有所有这些字段相同时，两道屏障才能合并范围。范围不计入标识，因为它由合并处理。
	 * \~
	 */
	struct BarrierTransition {
		std::size_t resource;
		std::size_t source_node;
		std::size_t destination_node;
		std::size_t source_batch;
		std::size_t destination_batch;
		AccessMode source_mode;
		AccessMode destination_mode;
		ResourceUsage source_usage;
		ResourceUsage destination_usage;

		bool operator==(BarrierTransition const&) const noexcept = default;
	};

	struct BarrierTransitionHash {
		std::size_t operator()(BarrierTransition const& value) const noexcept {
			std::size_t seed = value.resource;
			auto Mix = [&seed](std::size_t hash) noexcept {
				seed ^= hash + 0x9e3779b9u + (seed << 6u) + (seed >> 2u);
			};
			Mix(value.source_node);
			Mix(value.destination_node);
			Mix(value.source_batch);
			Mix(value.destination_batch);
			Mix(static_cast<std::size_t>(value.source_mode));
			Mix(static_cast<std::size_t>(value.destination_mode));
			Mix(static_cast<std::size_t>(value.source_usage));
			Mix(static_cast<std::size_t>(value.destination_usage));
			return seed;
		}
	};

	BarrierTransition TransitionOf(ExecutionBarrier const& barrier) noexcept {
		return BarrierTransition{
		    .resource = barrier.resource,
		    .source_node = barrier.source_node,
		    .destination_node = barrier.destination_node,
		    .source_batch = barrier.source_batch,
		    .destination_batch = barrier.destination_batch,
		    .source_mode = barrier.source_mode,
		    .destination_mode = barrier.destination_mode,
		    .source_usage = barrier.source_usage,
		    .destination_usage = barrier.destination_usage
		};
	}

	/**
	 * \~english
	 * @brief Insertion-ordered barriers indexed by their transition.
	 *
	 * Replaces a scan of every accumulated barrier with a lookup of the entries that
	 * share the new barrier's transition. Candidates are still tried in insertion
	 * order, so range merging behaves exactly like the scan it replaces. Several
	 * entries can share one transition when their ranges never merge -- disjoint
	 * buffer ranges, or texture ranges sharing neither mip nor layer extent -- so a
	 * transition maps to every candidate rather than to a single one.
	 * \~chinese
	 * @brief 按插入顺序排列并按转换索引的屏障。
	 * 查找转换相同的屏障以缩小候选范围，再按插入顺序尝试合并。多个范围永不相交的屏障可使用同一转换。例如，互不重叠的缓冲区范围，或 mip 范围和层范围均不同的纹理范围。因此，一个转换可对应多个候选项。
	 * \~
	 */
	class BarrierSet {
	private:
		std::vector<ExecutionBarrier> m_barriers;
		std::unordered_map<BarrierTransition, std::vector<std::size_t>, BarrierTransitionHash>
		    m_candidates;

	public:
		void Add(ExecutionBarrier const& barrier) {
			auto& candidates = m_candidates[TransitionOf(barrier)];
			for (auto candidate : candidates) {
				auto& existing = m_barriers[candidate];
				if (MergeRanges(existing.range, barrier.range)) {
					return;
				}
			}
			candidates.emplace_back(m_barriers.size());
			m_barriers.emplace_back(barrier);
		}

		std::vector<ExecutionBarrier> const& Items() const noexcept {
			return m_barriers;
		}

		/**
		 * \~english
		 * Hands the barriers over in insertion order. The set is empty afterwards.
		 * \~chinese
		 * 按插入顺序交出屏障，集合随即清空。
		 * \~
		 */
		std::vector<ExecutionBarrier> Release() noexcept {
			return std::move(m_barriers);
		}
	};

	bool RequiresBarrier(
	    ResourceAccess const& source,
	    QueueType source_queue,
	    ResourceAccess const& destination,
	    QueueType destination_queue
	) noexcept {
		return CanWrite(source.mode) || CanWrite(destination.mode) ||
		    source.usage != destination.usage || source_queue != destination_queue;
	}

	void ValidateAccess(
	    ExecutionNode const& node,
	    std::size_t resource,
	    bool read,
	    bool write,
	    ResourceUsage usage,
	    char const* message
	) {
		for (auto const& access : node.accesses) {
			if (access.resource == resource && (!read || CanRead(access.mode)) &&
			    (!write || CanWrite(access.mode)) &&
			    fyuu_rhi::execution::HasUsage(access.usage, usage)) {
				return;
			}
		}
		throw std::invalid_argument(message);
	}

	struct CommandValidator {
		std::size_t resource_count;
		std::size_t view_count;
		std::size_t pipeline_count;
		std::size_t resource_group_count;
		std::size_t presentation_target_count;
		ExecutionNode const& node;

		void RequireQueue(QueueType queue, char const* message) const {
			if (node.queue != queue) {
				throw std::invalid_argument(message);
			}
		}

		void ValidateCopy(std::size_t source, std::size_t destination) const {
			/**
			 * \~english
			 * @note Graphics queues also support copies, including depth readback that may require graphics capability.
			 * \~chinese
			 * @note 图形队列也支持复制，包括可能需要图形能力的深度回读。
			 * \~
			 */
			if (node.queue != QueueType::Transfer && node.queue != QueueType::Graphics) {
				throw std::invalid_argument("Copy command requires a transfer or graphics node");
			}
			ValidateIndex(
			    source,
			    resource_count,
			    "Copy command contains an invalid source resource"
			);
			ValidateIndex(
			    destination,
			    resource_count,
			    "Copy command contains an invalid destination resource"
			);
			ValidateAccess(
			    node,
			    source,
			    true,
			    false,
			    ResourceUsage::CopySource,
			    "Copy source is missing its read copy-source access"
			);
			ValidateAccess(
			    node,
			    destination,
			    false,
			    true,
			    ResourceUsage::CopyDestination,
			    "Copy destination is missing its write copy-destination access"
			);
		}

		void operator()(fyuu_rhi::execution::BeginRendering const& command) const {
			RequireQueue(QueueType::Graphics, "BeginRendering requires a graphics node");
			if (command.area.x < 0 || command.area.y < 0 || command.area.width == 0u ||
			    command.area.height == 0u) {
				throw std::invalid_argument("BeginRendering contains an invalid rendering area");
			}
			for (auto const& color : command.colors) {
				ValidateIndex(
				    color.resource,
				    resource_count,
				    "Color attachment contains an invalid resource"
				);
				ValidateIndex(color.view, view_count, "Color attachment contains an invalid view");
				ValidateAccess(
				    node,
				    color.resource,
				    color.load == LoadOperation::Load,
				    true,
				    ResourceUsage::ColorAttachment,
				    "Color attachment is missing its declared attachment access"
				);
				if (static_cast<bool>(color.resolve_resource) !=
				    static_cast<bool>(color.resolve_view)) {
					throw std::invalid_argument(
					    "Resolve attachment requires both a resource and a view"
					);
				}
				if (color.resolve_resource) {
					ValidateIndex(
					    *color.resolve_resource,
					    resource_count,
					    "Resolve attachment contains an invalid resource"
					);
					ValidateIndex(
					    *color.resolve_view,
					    view_count,
					    "Resolve attachment contains an invalid view"
					);
					ValidateAccess(
					    node,
					    color.resource,
					    true,
					    false,
					    ResourceUsage::ResolveSource,
					    "Resolve source is missing its read resolve-source access"
					);
					ValidateAccess(
					    node,
					    *color.resolve_resource,
					    false,
					    true,
					    ResourceUsage::ResolveDestination,
					    "Resolve destination is missing its write resolve-destination access"
					);
				}
			}
			if (command.depth_stencil) {
				ValidateIndex(
				    command.depth_stencil->resource,
				    resource_count,
				    "Depth/stencil attachment contains an invalid resource"
				);
				ValidateIndex(
				    command.depth_stencil->view,
				    view_count,
				    "Depth/stencil attachment contains an invalid view"
				);
				bool read = command.depth_stencil->depth_load == LoadOperation::Load ||
				    command.depth_stencil->stencil_load == LoadOperation::Load;
				bool write = command.depth_stencil->depth_load == LoadOperation::Clear ||
				    command.depth_stencil->stencil_load == LoadOperation::Clear ||
				    command.depth_stencil->depth_load == LoadOperation::ClearDefault ||
				    command.depth_stencil->stencil_load == LoadOperation::ClearDefault ||
				    command.depth_stencil->depth_store == StoreOperation::Store ||
				    command.depth_stencil->stencil_store == StoreOperation::Store;
				ValidateAccess(
				    node,
				    command.depth_stencil->resource,
				    read,
				    write,
				    ResourceUsage::DepthStencilAttachment,
				    "Depth/stencil attachment is missing its declared attachment access"
				);
			}
		}

		void operator()(fyuu_rhi::execution::EndRendering const&) const {
			RequireQueue(QueueType::Graphics, "EndRendering requires a graphics node");
		}

		void operator()(fyuu_rhi::execution::BindPipeline const& command) const {
			if (node.queue != QueueType::Graphics && node.queue != QueueType::Compute) {
				throw std::invalid_argument("BindPipeline requires a graphics or compute node");
			}
			ValidateIndex(
			    command.pipeline,
			    pipeline_count,
			    "BindPipeline contains an invalid pipeline"
			);
		}

		void operator()(fyuu_rhi::execution::BindResourceGroup const& command) const {
			if (node.queue != QueueType::Graphics && node.queue != QueueType::Compute) {
				throw std::invalid_argument(
				    "BindResourceGroup requires a graphics or compute node"
				);
			}
			ValidateIndex(
			    command.group,
			    resource_group_count,
			    "BindResourceGroup contains an invalid resource group"
			);
		}

		void operator()(fyuu_rhi::execution::SetPipelineConstants const& command) const {
			if (node.queue != QueueType::Graphics && node.queue != QueueType::Compute) {
				throw std::invalid_argument(
				    "SetPipelineConstants requires a graphics or compute node"
				);
			}
			if (command.data.empty() || command.offset % sizeof(std::uint32_t) != 0u ||
			    command.data.size() % sizeof(std::uint32_t) != 0u) {
				throw std::invalid_argument(
				    "SetPipelineConstants requires non-empty, four-byte-aligned data"
				);
			}
		}

		void operator()(fyuu_rhi::execution::BindVertexBuffer const& command) const {
			RequireQueue(QueueType::Graphics, "BindVertexBuffer requires a graphics node");
			ValidateIndex(
			    command.resource,
			    resource_count,
			    "BindVertexBuffer contains an invalid resource"
			);
			if (command.stride == 0u) {
				throw std::invalid_argument("BindVertexBuffer stride must be non-zero");
			}
			ValidateAccess(
			    node,
			    command.resource,
			    true,
			    false,
			    ResourceUsage::VertexBuffer,
			    "Vertex buffer is missing its read vertex-buffer access"
			);
		}

		void operator()(fyuu_rhi::execution::BindIndexBuffer const& command) const {
			RequireQueue(QueueType::Graphics, "BindIndexBuffer requires a graphics node");
			ValidateIndex(
			    command.resource,
			    resource_count,
			    "BindIndexBuffer contains an invalid resource"
			);
			ValidateAccess(
			    node,
			    command.resource,
			    true,
			    false,
			    ResourceUsage::IndexBuffer,
			    "Index buffer is missing its read index-buffer access"
			);
		}

		void operator()(fyuu_rhi::execution::Viewport const& command) const {
			RequireQueue(QueueType::Graphics, "Viewport requires a graphics node");
			if (command.width < 0.0f || command.height < 0.0f || command.minimum_depth < 0.0f ||
			    command.maximum_depth > 1.0f || command.minimum_depth > command.maximum_depth) {
				throw std::invalid_argument("Viewport contains invalid bounds");
			}
		}

		void operator()(fyuu_rhi::execution::Scissor const& command) const {
			RequireQueue(QueueType::Graphics, "Scissor requires a graphics node");
			if (command.x < 0 || command.y < 0) {
				throw std::invalid_argument("Scissor contains a negative offset");
			}
		}

		void operator()(fyuu_rhi::execution::Draw const&) const {
			RequireQueue(QueueType::Graphics, "Draw requires a graphics node");
		}

		void operator()(fyuu_rhi::execution::DrawMeshTasks const&) const {
			RequireQueue(QueueType::Graphics, "DrawMeshTasks requires a graphics node");
		}

		void operator()(fyuu_rhi::execution::DrawIndexed const&) const {
			RequireQueue(QueueType::Graphics, "DrawIndexed requires a graphics node");
		}

		void operator()(fyuu_rhi::execution::Dispatch const& command) const {
			RequireQueue(QueueType::Compute, "Dispatch requires a compute node");
			if (command.group_count_x == 0u || command.group_count_y == 0u ||
			    command.group_count_z == 0u) {
				throw std::invalid_argument("Dispatch group counts must be non-zero");
			}
		}

		void operator()(fyuu_rhi::execution::TraceRays const& command) const {
			RequireQueue(QueueType::Compute, "TraceRays requires a compute node");
			if (command.width == 0u || command.height == 0u || command.depth == 0u) {
				throw std::invalid_argument("TraceRays dimensions must be non-zero");
			}
		}

		void operator()(fyuu_rhi::execution::BuildAccelerationStructure const& command) const {
			RequireQueue(
			    QueueType::Compute,
			    "Acceleration structure builds require a compute node"
			);
			ValidateAccess(
			    node,
			    command.destination,
			    false,
			    true,
			    ResourceUsage::AccelerationStructure,
			    "Acceleration structure destination requires write access"
			);
			if (command.input) {
				ValidateAccess(
				    node,
				    *command.input,
				    true,
				    false,
				    ResourceUsage::AccelerationStructureInput,
				    "BLAS vertex input requires read access"
				);
			}
		}

		void operator()(fyuu_rhi::execution::CopyBuffer const& command) const {
			ValidateCopy(command.source, command.destination);
			if (command.size == 0u) {
				throw std::invalid_argument("CopyBuffer size must be non-zero");
			}
		}

		void operator()(fyuu_rhi::execution::CopyBufferToTexture const& command) const {
			ValidateCopy(command.source, command.destination);
			ValidateTextureLayout(
			    command.source_layout,
			    "CopyBufferToTexture contains an invalid source layout"
			);
			ValidateTextureRegion(
			    command.destination_region,
			    "CopyBufferToTexture contains an invalid destination region"
			);
		}

		void operator()(fyuu_rhi::execution::CopyTextureToBuffer const& command) const {
			ValidateCopy(command.source, command.destination);
			ValidateTextureRegion(
			    command.source_region,
			    "CopyTextureToBuffer contains an invalid source region"
			);
			ValidateTextureLayout(
			    command.destination_layout,
			    "CopyTextureToBuffer contains an invalid destination layout"
			);
		}

		void operator()(fyuu_rhi::execution::CopyTexture const& command) const {
			ValidateCopy(command.source, command.destination);
			ValidateTextureRegion(
			    command.source_region,
			    "CopyTexture contains an invalid source region"
			);
			ValidateTextureRegion(
			    command.destination_region,
			    "CopyTexture contains an invalid destination region"
			);
			if (command.source_region.width != command.destination_region.width ||
			    command.source_region.height != command.destination_region.height ||
			    command.source_region.depth != command.destination_region.depth ||
			    command.source_region.array_layer_count !=
			        command.destination_region.array_layer_count) {
				throw std::invalid_argument("CopyTexture source and destination extents differ");
			}
		}

		void operator()(fyuu_rhi::execution::WriteBuffer const& command) const {
			RequireQueue(QueueType::Transfer, "WriteBuffer requires a transfer node");
			ValidateIndex(
			    command.resource,
			    resource_count,
			    "WriteBuffer contains an invalid resource"
			);
			if (command.data.empty()) {
				throw std::invalid_argument("WriteBuffer data must not be empty");
			}
			if (command.offset > (std::numeric_limits<std::size_t>::max)() - command.data.size()) {
				throw std::invalid_argument("WriteBuffer range overflows");
			}
			/// @brief Host writes leave GPU state unchanged. Subsequent copies declare their reads.
		}

		void operator()(fyuu_rhi::execution::Present const& command) const {
			RequireQueue(QueueType::Present, "Present requires a presentation node");
			ValidateIndex(
			    command.source,
			    resource_count,
			    "Present contains an invalid source resource"
			);
			ValidateIndex(
			    command.target,
			    presentation_target_count,
			    "Present contains an invalid presentation target"
			);
			if (command.buffer_count == 0u) {
				throw std::invalid_argument("Present buffer count must not be zero");
			}
			if (command.mode != PresentationMode::Windowed &&
			    command.mode != PresentationMode::FullScreenWindowed &&
			    command.mode != PresentationMode::FullScreen) {
				throw std::invalid_argument("Present mode is invalid");
			}
			if (command.fullscreen_resolution &&
			    (command.mode != PresentationMode::FullScreen ||
			     command.fullscreen_resolution->width == 0u ||
			     command.fullscreen_resolution->height == 0u)) {
				throw std::invalid_argument(
				    "Present resolution requires FullScreen and nonzero pixel dimensions"
				);
			}
			ValidateAccess(
			    node,
			    command.source,
			    true,
			    false,
			    ResourceUsage::PresentationSource,
			    "Presentation source is missing its read presentation-source access"
			);
		}
	};
} // namespace
/// @}

namespace fyuu_rhi::execution::details {
	ExecutionPlan CompileExecutionPlan(ExecutionGraph const& graph) {
		auto const resource_count = graph.bindings.ResourceCount();
		auto const view_count = graph.bindings.ViewCount();
		auto const pipeline_count = graph.bindings.PipelineCount();
		auto const resource_group_count = graph.bindings.ResourceGroupCount();
		auto const presentation_target_count = graph.bindings.PresentationTargetCount();
		auto nodes = graph.nodes;
		std::vector<std::size_t> indegrees(nodes.size(), 0u);
		std::vector<std::vector<std::size_t>> dependents(nodes.size());
		for (std::size_t index = 0u; index < nodes.size(); ++index) {
			auto const& node = nodes[index];
			if (node.id != index) {
				throw std::invalid_argument(
				    "Command graph node IDs must match their storage indices"
				);
			}
			for (
			    std::size_t dependency_index = 0u; dependency_index < node.dependencies.size();
			    ++dependency_index
			) {
				auto dependency = node.dependencies[dependency_index];
				if (dependency >= nodes.size() || dependency == node.id) {
					throw std::invalid_argument("Command graph contains an invalid dependency");
				}
				for (std::size_t previous = 0u; previous < dependency_index; ++previous) {
					if (node.dependencies[previous] == dependency) {
						throw std::invalid_argument(
						    "Command graph contains a duplicate dependency"
						);
					}
				}
				dependents[dependency].emplace_back(node.id);
			}
			indegrees[node.id] = node.dependencies.size();
			for (auto const& access : node.accesses) {
				ValidateIndex(
				    access.resource,
				    resource_count,
				    "Command graph access contains an invalid resource"
				);
				if (access.usage == ResourceUsage::None) {
					throw std::invalid_argument("Command graph access usage must not be empty");
				}
				ValidateRange(access.range);
			}

			bool rendering = false;
			for (auto const& command : node.commands) {
				if (std::holds_alternative<BeginRendering>(command)) {
					if (rendering) {
						throw std::invalid_argument(
						    "Command graph contains nested rendering scopes"
						);
					}
					rendering = true;
				} else if (std::holds_alternative<EndRendering>(command)) {
					if (!rendering) {
						throw std::invalid_argument("EndRendering has no matching BeginRendering");
					}
					rendering = false;
				} else if (
				    (std::holds_alternative<Draw>(command) ||
					 std::holds_alternative<DrawIndexed>(command) ||
					 std::holds_alternative<DrawMeshTasks>(command)) &&
				    !rendering
				) {
					throw std::invalid_argument("Draw commands require an active rendering scope");
				} else if (
				    (std::holds_alternative<Dispatch>(command) ||
					 std::holds_alternative<TraceRays>(command) ||
					 std::holds_alternative<BuildAccelerationStructure>(command) ||
					 std::holds_alternative<CopyBuffer>(command) ||
					 std::holds_alternative<CopyBufferToTexture>(command) ||
					 std::holds_alternative<CopyTextureToBuffer>(command) ||
					 std::holds_alternative<CopyTexture>(command) ||
					 std::holds_alternative<WriteBuffer>(command) ||
					 std::holds_alternative<Present>(command)) &&
				    rendering
				) {
					throw std::invalid_argument(
					    "Dispatch, ray tracing, copy, and presentation commands cannot execute "
					    "in a "
					    "rendering scope"
					);
				}
				std::visit(
				    CommandValidator{
				        resource_count,
				        view_count,
				        pipeline_count,
				        resource_group_count,
				        presentation_target_count,
				        node
				    },
				    command
				);
			}
			if (rendering) {
				throw std::invalid_argument("Rendering scope must end in the node where it begins");
			}
		}

		/** @brief Prefer the previous queue, then the lowest ready node ID. */
		std::set<std::size_t> ready_by_id;
		std::map<QueueType, std::set<std::size_t>> ready_by_queue;
		auto MarkReady = [&](std::size_t id) {
			ready_by_id.insert(id);
			ready_by_queue[nodes[id].queue].insert(id);
		};
		for (std::size_t index = 0u; index < indegrees.size(); ++index) {
			if (indegrees[index] == 0u) {
				MarkReady(index);
			}
		}
		std::vector<std::size_t> topological_order;
		topological_order.reserve(nodes.size());
		std::optional<QueueType> preferred_queue;
		while (!ready_by_id.empty()) {
			std::size_t node = *ready_by_id.begin();
			if (preferred_queue) {
				auto const preferred = ready_by_queue.find(*preferred_queue);
				if (preferred != ready_by_queue.end() && !preferred->second.empty()) {
					node = *preferred->second.begin();
				}
			}
			auto& queue_set = ready_by_queue[nodes[node].queue];
			queue_set.erase(node);
			if (queue_set.empty()) {
				ready_by_queue.erase(nodes[node].queue);
			}
			ready_by_id.erase(node);
			topological_order.emplace_back(node);
			preferred_queue = nodes[node].queue;
			for (auto dependent : dependents[node]) {
				if (--indegrees[dependent] == 0u) {
					MarkReady(dependent);
				}
			}
		}
		if (topological_order.size() != nodes.size()) {
			throw std::invalid_argument("Command graph contains a dependency cycle");
		}

		struct PreviousAccess {
			std::size_t node;
			ResourceAccess access;
		};
		std::vector<std::vector<PreviousAccess>> previous_accesses(resource_count);
		BarrierSet barriers;
		for (auto node_id : topological_order) {
			for (auto const& access : nodes[node_id].accesses) {
				auto& previous = previous_accesses[access.resource];
				for (auto const& source : previous) {
					if (!RangesOverlap(source.access.range, access.range) ||
					    !RequiresBarrier(
					        source.access,
					        nodes[source.node].queue,
					        access,
					        nodes[node_id].queue
					    )) {
						continue;
					}
					AddDependency(nodes[node_id].dependencies, source.node);
					auto range = IntersectRanges(source.access.range, access.range);
					barriers.Add(
					    ExecutionBarrier{
					        .resource = access.resource,
					        .source_node = source.node,
					        .destination_node = node_id,
					        .source_mode = source.access.mode,
					        .destination_mode = access.mode,
					        .source_usage = source.access.usage,
					        .destination_usage = access.usage,
					        .range = range
					    }
					);
				}
				for (auto previous_access = previous.begin(); previous_access != previous.end();) {
					bool replace = RangesOverlap(previous_access->access.range, access.range) &&
					    RequiresBarrier(
					                   previous_access->access,
					                   nodes[previous_access->node].queue,
					                   access,
					                   nodes[node_id].queue
					    );
					if (replace) {
						previous_access = previous.erase(previous_access);
					} else {
						++previous_access;
					}
				}
				previous.emplace_back(PreviousAccess{node_id, access});
			}
		}

		std::vector<ExecutionBatch> batches;
		std::vector<std::vector<ExecutionBoundaryAccess>> first_accesses;
		std::vector<std::vector<ExecutionBoundaryAccess>> last_accesses;
		std::vector<std::size_t> node_batches(nodes.size());
		for (auto node_id : topological_order) {
			auto const& node = nodes[node_id];
			if (batches.empty() || batches.back().queue != node.queue) {
				batches.push_back({.queue = node.queue});
			}
			node_batches[node_id] = batches.size() - 1u;
		}

		for (auto const& node : nodes) {
			auto destination_batch = node_batches[node.id];
			auto& dependencies = batches[destination_batch].dependencies;
			for (auto dependency : node.dependencies) {
				auto source_batch = node_batches[dependency];
				if (source_batch != destination_batch) {
					AddDependency(dependencies, source_batch);
				}
			}
		}
		/** @brief Assign batches on a copy to preserve the keys in the original barrier index. */
		std::vector<ExecutionBarrier> assigned_barriers;
		assigned_barriers.reserve(barriers.Items().size());
		for (auto const& barrier : barriers.Items()) {
			auto value = barrier;
			value.source_batch = node_batches[value.source_node];
			value.destination_batch = node_batches[value.destination_node];
			assigned_barriers.emplace_back(value);
		}
		std::vector<BarrierSet> batch_barriers(batches.size());
		std::vector<BarrierSet> batch_release_barriers(batches.size());
		for (auto const& barrier : assigned_barriers) {
			batch_barriers[barrier.destination_batch].Add(barrier);
			if (batches[barrier.source_batch].queue != batches[barrier.destination_batch].queue) {
				batch_release_barriers[barrier.source_batch].Add(barrier);
			}
		}
		for (std::size_t index = 0u; index < batches.size(); ++index) {
			batches[index].barriers = batch_barriers[index].Release();
			batches[index].release_barriers = batch_release_barriers[index].Release();
		}
		first_accesses.resize(resource_count);
		last_accesses.resize(resource_count);
		for (auto node_id : topological_order) {
			for (auto const& access : nodes[node_id].accesses) {
				AddBoundaryAccess(
				    first_accesses[access.resource],
				    ExecutionBoundaryAccess{
				        .node = node_id,
				        .batch = node_batches[node_id],
				        .mode = access.mode,
				        .usage = access.usage,
				        .range = access.range
				    }
				);
			}
		}
		for (auto node = topological_order.rbegin(); node != topological_order.rend(); ++node) {
			for (auto const& access : nodes[*node].accesses) {
				AddBoundaryAccess(
				    last_accesses[access.resource],
				    ExecutionBoundaryAccess{
				        .node = *node,
				        .batch = node_batches[*node],
				        .mode = access.mode,
				        .usage = access.usage,
				        .range = access.range
				    }
				);
			}
		}
		for (auto node_id : topological_order) {
			auto batch = node_batches[node_id];
			batches[batch].nodes.emplace_back(std::move(nodes[node_id]));
		}
		return ExecutionPlan{
		    graph.bindings,
		    std::move(batches),
		    std::move(first_accesses),
		    std::move(last_accesses)
		};
	}
} // namespace fyuu_rhi::execution::details
