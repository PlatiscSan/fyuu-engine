module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

#include <deque>
#include <map>
#include <set>
#include <vector>

#include <algorithm>
#include <functional>
#if defined(__EMSCRIPTEN__)

#include <string>
#endif // defined(__EMSCRIPTEN__)

#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>
#include <unordered_map>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <optional>
#include <variant>

#include <execution>

#include <compare>
#include <concepts>

#include <span>

#include <stop_token>

#endif // !defined(__cpp_lib_modules)

#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
#include <Windows.h>
#elif defined(__ANDROID__)
#include <android/native_window.h>
#elif defined(__linux__)
#include <X11/Xlib.h>
#include <wayland-client.h>
#undef None
#elif defined(__APPLE__)
#include <QuartzCore/CAMetalLayer.hpp>
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__)

export module fyuu_rhi:execution;
import plastic;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :view;
import :sampler;
import :pipeline;

namespace fyuu_rhi::details {
	/**
	 * \~english
	 * @brief Capacity shared by completion-token storage and its queued receiver capture.
	 * \~chinese
	 * @brief 完成令牌存储与排队的接收器捕获共用的容量。
	 * \~
	 */
	inline constexpr std::size_t CompletionTokenStorageSize = 320u;
} // namespace fyuu_rhi::details

export namespace fyuu_rhi::execution {

	/**
	 * \~english
	 * @brief Selects the application's NDC Y convention; NDC depth is always [0, 1].
	 * @note Handedness is determined by the application's projection matrix.
	 * \~chinese
	 * @brief 选择应用的 NDC Y 轴方向。NDC 深度始终为 [0, 1]。
	 * @note 坐标系的手性由应用的投影矩阵决定。
	 * \~
	 */
	enum class ClipSpace : std::uint8_t {
		/**
		 * \~english
		 * @brief NDC +Y points toward the framebuffer top; Vulkan flips the viewport.
		 * \~chinese
		 * @brief NDC +Y 指向帧缓冲区顶部，Vulkan 会翻转视口。
		 * \~
		 */
		YUp,
		/**
		 * \~english
		 * @brief Uses the backend's native Y convention, retaining [0, 1] depth.
		 * \~chinese
		 * @brief 使用后端原生的 Y 轴方向，保留 [0, 1] 深度范围。
		 * \~
		 */
		ApiNative,
		/**
		 * \~english
		 * @brief NDC +Y points toward the framebuffer bottom, retaining [0, 1] depth.
		 * @note Currently supported by Vulkan and OpenGL; other backends reject this value.
		 * \~chinese
		 * @brief NDC +Y 指向帧缓冲区底部，保留 [0, 1] 深度范围。
		 * @note Vulkan 和 OpenGL 支持此值，其他后端会拒绝它。
		 * \~
		 */
		YDown
	};

	/**
	 * \~english
	 * Capability requested by a graph node; it does not identify a physical queue.
	 * \~chinese
	 * 图节点所需的能力，与物理队列标识无关。
	 * \~
	 */
	enum class QueueType : std::uint8_t { Graphics, Compute, Transfer, Present };

	/**
	 * \~english
	 * Whether a node reads, writes, or both reads and writes a declared range.
	 * \~chinese
	 * 指定节点对声明范围执行读取、写入或读写。
	 * \~
	 */
	enum class AccessMode : std::uint8_t { Read, Write, ReadWrite };

	/**
	 * \~english
	 * Command-time resource role used to derive states, barriers, and synchronization.
	 * \~chinese
	 * 执行命令时资源的用途，用于推导状态、屏障和同步。
	 * \~
	 */
	enum class ResourceUsage : std::uint32_t {
		None = 0u,
		Indirect = 1u << 0u,
		VertexBuffer = 1u << 1u,
		IndexBuffer = 1u << 2u,
		Uniform = 1u << 3u,
		Storage = 1u << 4u,
		Sampled = 1u << 5u,
		ColorAttachment = 1u << 6u,
		DepthStencilAttachment = 1u << 7u,
		CopySource = 1u << 8u,
		CopyDestination = 1u << 9u,
		ResolveSource = 1u << 10u,
		ResolveDestination = 1u << 11u,
		PresentationSource = 1u << 12u,
		AccelerationStructure = 1u << 13u,
		AccelerationStructureInput = 1u << 14u,
		AccelerationStructureScratch = 1u << 15u
	};

	constexpr ResourceUsage operator|(ResourceUsage lhs, ResourceUsage rhs) noexcept {
		return static_cast<ResourceUsage>(
		    static_cast<std::underlying_type_t<ResourceUsage>>(lhs) |
		    static_cast<std::underlying_type_t<ResourceUsage>>(rhs)
		);
	}

	constexpr ResourceUsage operator&(ResourceUsage lhs, ResourceUsage rhs) noexcept {
		return static_cast<ResourceUsage>(
		    static_cast<std::underlying_type_t<ResourceUsage>>(lhs) &
		    static_cast<std::underlying_type_t<ResourceUsage>>(rhs)
		);
	}

	constexpr ResourceUsage& operator|=(ResourceUsage& lhs, ResourceUsage rhs) noexcept {
		return lhs = lhs | rhs;
	}

	constexpr bool HasUsage(ResourceUsage value, ResourceUsage expected) noexcept {
		return (value & expected) == expected;
	}

	/**
	 * \~english
	 * Non-owning type-erased view of any noexcept stop token.
	 * \~chinese
	 * 任意 noexcept 停止令牌的非拥有型类型擦除视图。
	 * \~
	 */
	class StopTokenView {
	private:
		void const* m_token = nullptr;
		bool (*m_stop_requested)(void const*) noexcept = nullptr;

		template <class StopToken> static bool StopRequested(void const* token) noexcept {
			return static_cast<StopToken const*>(token)->stop_requested();
		}

	public:
		StopTokenView() noexcept = default;

		template <class StopToken>
		    requires requires(StopToken const& token) {
			    { token.stop_requested() } noexcept -> std::convertible_to<bool>;
		    }
		StopTokenView(StopToken const& token) noexcept :
		    m_token(&token), m_stop_requested(&StopRequested<StopToken>) {
		}

		bool stop_requested() const noexcept {
			return m_stop_requested && m_stop_requested(m_token);
		}
	};

	struct BufferRange {
		std::size_t offset = 0u;
		std::size_t size = 0u;
	};

	struct TextureRange {
		std::uint32_t base_mip_level = 0u;
		std::uint32_t mip_level_count = 0u;
		std::uint32_t base_array_layer = 0u;
		std::uint32_t array_layer_count = 0u;
	};

	// monostate means the complete resource. A zero count in a concrete range
	// is invalid rather than another spelling of the complete resource.
	using ResourceRange = std::variant<std::monostate, BufferRange, TextureRange>;

	/**
	 * \~english
	 * @brief Declares one node's access to a registered resource range.
	 *
	 * This is a correctness contract rather than a hint. Commands in the node must
	 * agree with it; the scheduler uses it to build barriers and queue dependencies.
	 * \~chinese
	 * @brief 声明一个节点对已注册资源范围的访问。
	 * 节点中的命令须符合声明，调度器据此生成屏障和队列依赖。
	 * \~
	 */
	struct ResourceAccess {
		std::size_t resource;
		AccessMode mode = AccessMode::Read;
		ResourceUsage usage = ResourceUsage::None;
		ResourceRange range;
	};

	/**
	 * \~english
	 * @brief Clear uses explicit attachment values; ClearDefault uses the texture's creation defaults.
	 * \~chinese
	 * @brief Clear 使用显式附件值。ClearDefault 使用纹理创建时的默认值。
	 * \~
	 */
	enum class LoadOperation : std::uint8_t { Load, Clear, Discard, ClearDefault };

	enum class StoreOperation : std::uint8_t { Store, Discard };

	using fyuu_rhi::ColorClearValue;

	struct ColorAttachment {
		std::size_t resource;
		std::size_t view;
		LoadOperation load = LoadOperation::Clear;
		StoreOperation store = StoreOperation::Store;
		ColorClearValue
		    clear; /**<
		     * \~english
		     * Explicit Clear value; ClearDefault reads the bound texture's default instead.
		     * \~chinese
		     * 显式 Clear 值。ClearDefault 读取已绑定纹理的默认值。
		     * \~
		     */
		std::optional<std::size_t> resolve_resource;
		std::optional<std::size_t> resolve_view;
	};

	struct DepthStencilAttachment {
		std::size_t resource;
		std::size_t view;
		LoadOperation depth_load = LoadOperation::Clear;
		StoreOperation depth_store = StoreOperation::Store;
		LoadOperation stencil_load = LoadOperation::Discard;
		StoreOperation stencil_store = StoreOperation::Discard;
		float clear_depth =
		    1.0f; /**<
		     * \~english
		     * Explicit depth Clear value; depth_load can select the texture default instead.
		     * \~chinese
		     * 显式深度 Clear 值。depth_load 可选择纹理的默认值。
		     * \~
		     */
		std::uint32_t clear_stencil =
		    0u; /**<
		     * \~english
		     * Explicit stencil Clear value; stencil_load independently selects its default.
		     * \~chinese
		     * 显式模板 Clear 值。stencil_load 单独选择其默认值。
		     * \~
		     */
	};

	struct RenderArea {
		std::int32_t x = 0;
		std::int32_t y = 0;
		std::uint32_t width = 0u;
		std::uint32_t height = 0u;
	};

	/**
	 * \~english
	 * Begins a render scope with color and optional depth/stencil attachments.
	 * \~chinese
	 * 开始使用颜色附件和可选深度或模板附件的渲染作用域。
	 * \~
	 */
	struct BeginRendering {
		RenderArea area;
		std::vector<ColorAttachment> colors;
		std::optional<DepthStencilAttachment> depth_stencil;
	};

	/**
	 * \~english
	 * Ends the active render scope.
	 * \~chinese
	 * 结束当前渲染作用域。
	 * \~
	 */
	struct EndRendering {};

	/**
	 * \~english
	 * Binds a registered graphics, compute, or ray tracing pipeline.
	 * \~chinese
	 * 绑定已注册的图形、计算或光线追踪管线。
	 * \~
	 */
	struct BindPipeline {
		std::size_t pipeline;
	};

	/**
	 * \~english
	 * @brief Binds an immutable resource group and optional per-draw buffer offsets.
	 * \~chinese
	 * @brief 绑定不可变资源组及可选的逐次绘制缓冲区偏移。
	 * \~
	 */
	struct BindResourceGroup {
		std::size_t group;
		/**
		 * \~english
		 * Logical descriptor space/set occupied by the resource group.
		 * \~chinese
		 * 资源组所占用的逻辑描述符空间或集合。
		 * \~
		 */
		std::uint32_t space = 0u;
		/**
		 * \~english
		 * Additional byte offsets for buffer bindings, ordered by slot and then
		 * array element. Texture and sampler bindings do not consume an entry.
		 * An empty array keeps every buffer at its resource-group base offset.
		 * \~chinese
		 * 缓冲区绑定的额外字节偏移，依次按槽位和数组元素排序。纹理和采样器绑定不占偏移项。传入空数组时，每个缓冲区沿用资源组的基础偏移。
		 * \~
		 */
		std::vector<std::size_t> additional_buffer_offsets;
	};

	/**
	 * \~english
	 * Updates one reflected pipeline-constant range of the currently bound
	 * graphics or compute pipeline. Offset is relative to the beginning of the
	 * range identified by slot and space. Data and offset are four-byte aligned
	 * so every backend observes the same write granularity.
	 * \~chinese
	 * 更新当前绑定的图形或计算管线中一个反射的管线常量范围。偏移相对于 slot 和 space 指定的范围起点。数据和偏移按四字节对齐，以保证每个后端的写入粒度相同。
	 * \~
	 */
	struct SetPipelineConstants {
		std::uint32_t slot = 0u;
		std::uint32_t space = 0u;
		std::uint32_t offset = 0u;
		std::vector<std::byte> data;
	};

	/**
	 * \~english
	 * Binds a registered buffer as one vertex-input slot.
	 * \~chinese
	 * 将已注册缓冲区绑定为一个顶点输入槽位。
	 * \~
	 */
	struct BindVertexBuffer {
		std::size_t resource;
		std::uint32_t slot = 0u;
		std::uint32_t stride = 0u;
		std::size_t offset = 0u;
	};

	enum class IndexType : std::uint8_t { Uint16, Uint32 };

	/**
	 * \~english
	 * Binds a registered buffer as the index source for subsequent indexed draws.
	 * \~chinese
	 * 将已注册缓冲区绑定为后续索引绘制的索引源。
	 * \~
	 */
	struct BindIndexBuffer {
		std::size_t resource;
		IndexType type = IndexType::Uint16;
		std::size_t offset = 0u;
	};

	/**
	 * \~english
	 * Sets viewport bounds, depth range, and application clip-space orientation.
	 * \~chinese
	 * 设置视口范围、深度范围和应用的裁剪空间方向。
	 * \~
	 */
	struct Viewport {
		float x = 0.0f;
		float y = 0.0f;
		float width = 0.0f;
		float height = 0.0f;
		float minimum_depth = 0.0f;
		float maximum_depth = 1.0f;
		/**
		 * \~english
		 * @brief Selects NDC Y orientation without changing the [0, 1] clip-depth range.
		 * @note OpenGL selects its framebuffer origin to implement the direction.
		 * \~chinese
		 * @brief 选择 NDC Y 轴方向并保留 [0, 1] 裁剪深度范围。
		 * @note OpenGL 通过选择帧缓冲区原点来实现此方向。
		 * \~
		 */
		ClipSpace clip_space = ClipSpace::YUp;
	};

	/**
	 * \~english
	 * Restricts rasterization to a framebuffer rectangle.
	 * \~chinese
	 * 将光栅化限制在帧缓冲区矩形内。
	 * \~
	 */
	struct Scissor {
		std::int32_t x = 0;
		std::int32_t y = 0;
		std::uint32_t width = 0u;
		std::uint32_t height = 0u;
	};

	/**
	 * \~english
	 * Issues a non-indexed instanced draw.
	 * \~chinese
	 * 发出无索引实例绘制。
	 * \~
	 */
	struct Draw {
		std::uint32_t vertex_count = 0u;
		std::uint32_t instance_count = 1u;
		std::uint32_t first_vertex = 0u;
		std::uint32_t first_instance = 0u;
	};

	/**
	 * \~english
	 * Issues an indexed instanced draw using the current index buffer.
	 * \~chinese
	 * 使用当前索引缓冲区发出索引实例绘制。
	 * \~
	 */
	struct DrawIndexed {
		std::uint32_t index_count = 0u;
		std::uint32_t instance_count = 1u;
		std::uint32_t first_index = 0u;
		std::int32_t vertex_offset = 0;
		std::uint32_t first_instance = 0u;
	};

	/**
	 * \~english
	 * Dispatches mesh or task workgroups inside a graphics rendering scope.
	 * \~chinese
	 * 在图形渲染作用域内分派网格或任务工作组。
	 * \~
	 */
	struct DrawMeshTasks {
		std::uint32_t group_count_x = 1u;
		std::uint32_t group_count_y = 1u;
		std::uint32_t group_count_z = 1u;
	};

	/**
	 * \~english
	 * Dispatches a three-dimensional compute workgroup grid.
	 * \~chinese
	 * 分派三维计算工作组网格。
	 * \~
	 */
	struct Dispatch {
		std::uint32_t group_count_x = 1u;
		std::uint32_t group_count_y = 1u;
		std::uint32_t group_count_z = 1u;
	};

	/**
	 * \~english
	 * Copies a byte range between two registered buffers.
	 * \~chinese
	 * 在两个已注册缓冲区之间复制字节范围。
	 * \~
	 */
	struct CopyBuffer {
		std::size_t source;
		std::size_t destination;
		std::size_t source_offset = 0u;
		std::size_t destination_offset = 0u;
		std::size_t size = 0u;
	};

	/**
	 * \~english
	 * Copies formatted buffer data into a texture region.
	 * \~chinese
	 * 将格式化的缓冲区数据复制到纹理区域。
	 * \~
	 */
	struct CopyBufferToTexture {
		std::size_t source;
		std::size_t destination;
		TextureDataLayout source_layout;
		TextureRegion destination_region;
	};

	/**
	 * \~english
	 * Copies a texture region into a formatted buffer layout.
	 * \~chinese
	 * 将纹理区域复制到按指定格式布局的缓冲区。
	 * \~
	 */
	struct CopyTextureToBuffer {
		std::size_t source;
		std::size_t destination;
		TextureRegion source_region;
		TextureDataLayout destination_layout;
	};

	/**
	 * \~english
	 * Copies matching regions between two textures.
	 * \~chinese
	 * 在两个纹理之间复制大小匹配的区域。
	 * \~
	 */
	struct CopyTexture {
		std::size_t source;
		std::size_t destination;
		TextureRegion source_region;
		TextureRegion destination_region;
	};

	/**
	 * \~english
	 * Writes host data into a bound buffer. Backends implement this as a CPU
	 * mapping (D3D12 Map / Vulkan vmaMapMemory / OpenGL glNamedBufferSubData /
	 * WebGPU MapAsync) during replay, so the target must be host-visible. Used as
	 * the write half of a CPU->GPU upload paired with a CopyBuffer/CopyBufferToTexture.
	 * \~chinese
	 * 将主机数据写入已绑定缓冲区。回放时由后端执行 CPU 映射或写入，包括 D3D12 Map、Vulkan vmaMapMemory、OpenGL glNamedBufferSubData 或
	 * WebGPU MapAsync，目标须为主机可见。与 CopyBuffer 或 CopyBufferToTexture 配合，将数据从 CPU 上传到 GPU。
	 * \~
	 */
	struct WriteBuffer {
		std::size_t resource;
		std::size_t offset = 0u;
		std::vector<std::byte> data;
	};

	/**
	 * \~english
	 * @brief Presentation mode for a native target.
	 * \~chinese
	 * @brief 原生目标的呈现模式。
	 * \~
	 */
	enum class PresentationMode : std::uint8_t {
		Windowed,
		FullScreenWindowed,
		FullScreen
	};

	/** @brief Physical display resolution in pixels. */
	struct FullScreenResolution {
		std::uint32_t width;
		std::uint32_t height;

		bool operator==(FullScreenResolution const&) const = default;
	};

	/**
	 * \~english
	 * Presents a registered texture to a registered native target.
	 * @note The host configures the window for FullScreenWindowed. Retire earlier
	 * presents to the same target before changing its mode.
	 * FullScreen requires backend support for exclusive presentation.
	 * \~chinese
	 * 将已注册的纹理呈现到已注册的原生目标。
	 * @note FullScreenWindowed 由宿主配置窗口。切换模式前须等同一目标的在途呈现完成。
	 * FullScreen 要求后端支持独占呈现。
	 * \~
	 */
	struct Present {
		std::size_t source;
		std::size_t target = 0u;
		std::uint32_t buffer_count = 3u;
		bool vertical_sync = true;
		PresentationMode mode = PresentationMode::Windowed;
		/** @brief Exact display size for FullScreen. An empty value uses the current display mode. */
		std::optional<FullScreenResolution> fullscreen_resolution;
	};

	/**
	 * \~english
	 * Launches the bound ray generation shader over a three-dimensional grid.
	 * \~chinese
	 * 在三维网格上启动已绑定的光线生成着色器。
	 * \~
	 */
	struct TraceRays {
		std::uint32_t width = 1u;
		std::uint32_t height = 1u;
		std::uint32_t depth = 1u;
	};

	/**
	 * \~english
	 * Builds the destination structure from the registered input and scratch buffers.
	 * \~chinese
	 * 使用已注册的输入和暂存缓冲区构建目标加速结构。
	 * \~
	 */
	struct BuildAccelerationStructure {
		std::size_t destination;
		std::size_t input;
		std::size_t scratch;
	};

	using CommandRecord = std::variant<
	    BeginRendering,
	    EndRendering,
	    BindPipeline,
	    BindResourceGroup,
	    SetPipelineConstants,
	    BindVertexBuffer,
	    BindIndexBuffer,
	    Viewport,
	    Scissor,
	    Draw,
	    DrawIndexed,
	    DrawMeshTasks,
	    Dispatch,
	    TraceRays,
	    BuildAccelerationStructure,
	    CopyBuffer,
	    CopyBufferToTexture,
	    CopyTextureToBuffer,
	    CopyTexture,
	    WriteBuffer,
	    Present>;

	/**
	 * \~english
	 * User-authored graph node before validation, batching, and barrier planning.
	 * \~chinese
	 * 校验、分批和规划屏障之前，由调用方定义的命令图节点。
	 * \~
	 */
	struct ExecutionNode {
		std::size_t id;
		QueueType queue = QueueType::Graphics;
		std::vector<std::size_t> dependencies;
		std::vector<ResourceAccess> accesses;
		std::vector<CommandRecord> commands;
	};

	struct BindingLayout {
		std::uint32_t resource_count = 0u;
		std::uint32_t view_count = 0u;
		std::uint32_t sampler_count = 0u;
		std::uint32_t pipeline_count = 0u;
		std::uint32_t resource_group_count = 0u;
	};

	struct ExecutionGraph {
		BindingLayout bindings;
		std::vector<ExecutionNode> nodes;
	};

	struct ExecutionBarrier {
		std::size_t resource;
		std::size_t source_node;
		std::size_t destination_node;
		std::size_t source_batch;
		std::size_t destination_batch;
		QueueType source_queue;
		QueueType destination_queue;
		AccessMode source_mode;
		AccessMode destination_mode;
		ResourceUsage source_usage;
		ResourceUsage destination_usage;
		ResourceRange source_range;
		ResourceRange destination_range;

		bool CrossQueue() const noexcept {
			return source_queue != destination_queue;
		}
	};

	struct ExecutionBoundaryAccess {
		std::size_t resource;
		std::size_t node;
		std::size_t batch;
		QueueType queue;
		AccessMode mode;
		ResourceUsage usage;
		ResourceRange range;
	};

	struct ExecutionBatch {
		std::size_t id;
		QueueType queue;
		std::vector<ExecutionNode> nodes;
		std::vector<std::size_t> dependencies;
		std::vector<ExecutionBarrier> release_barriers;
		std::vector<ExecutionBarrier> barriers;
	};

	/**
	 * \~english
	 * Validated, topologically sorted and batched graph consumed by a backend.
	 * \~chinese
	 * 经校验、拓扑排序和分批的命令图，由后端执行。
	 * \~
	 */
	struct ExecutionPlan {
		BindingLayout bindings;
		std::vector<std::size_t> topological_order;
		std::vector<std::size_t> node_batches;
		std::vector<ExecutionBatch> batches;
		std::vector<std::vector<ExecutionBoundaryAccess>> first_accesses;
		std::vector<std::vector<ExecutionBoundaryAccess>> last_accesses;
	};

	namespace details {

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

		void ValidateTextureRegion(TextureRegion const& region, char const* message) {
			if (region.width == 0u || region.height == 0u || region.depth == 0u ||
			    region.array_layer_count == 0u) {
				throw std::invalid_argument(message);
			}
		}

		void ValidateTextureLayout(TextureDataLayout const& layout, char const* message) {
			if (layout.bytes_per_row == 0u || layout.rows_per_image == 0u ||
			    layout.bytes_per_row % TextureDataLayout::RowPitchAlignment != 0u ||
			    layout.offset % TextureDataLayout::OffsetAlignment != 0u) {
				throw std::invalid_argument(message);
			}
		}

		void ValidateRange(ResourceRange const& range) {
			if (auto buffer = std::get_if<BufferRange>(&range)) {
				if (buffer->size == 0u ||
				    buffer->offset > (std::numeric_limits<std::size_t>::max)() - buffer->size) {
					throw std::invalid_argument("Command graph contains an invalid buffer range");
				}
			} else if (auto texture = std::get_if<TextureRange>(&range)) {
				if (texture->mip_level_count == 0u || texture->array_layer_count == 0u ||
				    texture->base_mip_level >
				        (std::numeric_limits<std::uint32_t>::max)() - texture->mip_level_count ||
				    texture->base_array_layer >
				        (std::numeric_limits<std::uint32_t>::max)() - texture->array_layer_count) {
					throw std::invalid_argument("Command graph contains an invalid texture range");
				}
			}
		}

		bool RangesOverlap(ResourceRange const& lhs, ResourceRange const& rhs) noexcept {
			if (std::holds_alternative<std::monostate>(lhs) ||
			    std::holds_alternative<std::monostate>(rhs)) {
				return true;
			}
			if (auto lhs_buffer = std::get_if<BufferRange>(&lhs)) {
				auto rhs_buffer = std::get_if<BufferRange>(&rhs);
				if (!rhs_buffer) {
					return true;
				}
				return lhs_buffer->offset < rhs_buffer->offset + rhs_buffer->size &&
				    rhs_buffer->offset < lhs_buffer->offset + lhs_buffer->size;
			}
			auto const& lhs_texture = std::get<TextureRange>(lhs);
			auto rhs_texture = std::get_if<TextureRange>(&rhs);
			if (!rhs_texture) {
				return true;
			}
			bool mip_overlap = lhs_texture.base_mip_level <
			        rhs_texture->base_mip_level + rhs_texture->mip_level_count &&
			    rhs_texture->base_mip_level <
			        lhs_texture.base_mip_level + lhs_texture.mip_level_count;
			bool layer_overlap = lhs_texture.base_array_layer <
			        rhs_texture->base_array_layer + rhs_texture->array_layer_count &&
			    rhs_texture->base_array_layer <
			        lhs_texture.base_array_layer + lhs_texture.array_layer_count;
			return mip_overlap && layer_overlap;
		}

		bool RangeContains(ResourceRange const& outer, ResourceRange const& inner) noexcept {
			if (std::holds_alternative<std::monostate>(outer)) {
				return true;
			}
			if (std::holds_alternative<std::monostate>(inner)) {
				return false;
			}
			if (auto outer_buffer = std::get_if<BufferRange>(&outer)) {
				auto inner_buffer = std::get_if<BufferRange>(&inner);
				return inner_buffer && outer_buffer->offset <= inner_buffer->offset &&
				    outer_buffer->offset + outer_buffer->size >=
				    inner_buffer->offset + inner_buffer->size;
			}
			auto const& outer_texture = std::get<TextureRange>(outer);
			auto inner_texture = std::get_if<TextureRange>(&inner);
			return inner_texture && outer_texture.base_mip_level <= inner_texture->base_mip_level &&
			    outer_texture.base_mip_level + outer_texture.mip_level_count >=
			    inner_texture->base_mip_level + inner_texture->mip_level_count &&
			    outer_texture.base_array_layer <= inner_texture->base_array_layer &&
			    outer_texture.base_array_layer + outer_texture.array_layer_count >=
			    inner_texture->base_array_layer + inner_texture->array_layer_count;
		}

		ResourceRange IntersectRanges(ResourceRange const& lhs, ResourceRange const& rhs) noexcept {
			if (std::holds_alternative<std::monostate>(lhs)) {
				return rhs;
			}
			if (std::holds_alternative<std::monostate>(rhs)) {
				return lhs;
			}
			if (auto lhs_buffer = std::get_if<BufferRange>(&lhs)) {
				auto rhs_buffer = std::get_if<BufferRange>(&rhs);
				if (!rhs_buffer) {
					return std::monostate{};
				}
				auto begin = (std::max)(lhs_buffer->offset, rhs_buffer->offset);
				auto end = (std::min)(lhs_buffer->offset + lhs_buffer->size,
				                      rhs_buffer->offset + rhs_buffer->size);
				return BufferRange{begin, end - begin};
			}
			auto const& lhs_texture = std::get<TextureRange>(lhs);
			auto rhs_texture = std::get_if<TextureRange>(&rhs);
			if (!rhs_texture) {
				return std::monostate{};
			}
			auto mip = (std::max)(lhs_texture.base_mip_level, rhs_texture->base_mip_level);
			auto mip_end = (std::min)(lhs_texture.base_mip_level + lhs_texture.mip_level_count,
			                          rhs_texture->base_mip_level + rhs_texture->mip_level_count);
			auto layer = (std::max)(lhs_texture.base_array_layer, rhs_texture->base_array_layer);
			auto layer_end =
			    (std::min)(lhs_texture.base_array_layer + lhs_texture.array_layer_count,
				           rhs_texture->base_array_layer + rhs_texture->array_layer_count);
			return TextureRange{
			    .base_mip_level = mip,
			    .mip_level_count = mip_end - mip,
			    .base_array_layer = layer,
			    .array_layer_count = layer_end - layer
			};
		}

		bool MergeRanges(ResourceRange& destination, ResourceRange const& source) noexcept {
			if (std::holds_alternative<std::monostate>(destination)) {
				return true;
			}
			if (std::holds_alternative<std::monostate>(source)) {
				destination = std::monostate{};
				return true;
			}
			if (auto destination_buffer = std::get_if<BufferRange>(&destination)) {
				auto source_buffer = std::get_if<BufferRange>(&source);
				if (!source_buffer) {
					return false;
				}
				auto destination_end = destination_buffer->offset + destination_buffer->size;
				auto source_end = source_buffer->offset + source_buffer->size;
				if (destination_end < source_buffer->offset ||
				    source_end < destination_buffer->offset) {
					return false;
				}
				auto begin = (std::min)(destination_buffer->offset, source_buffer->offset);
				auto end = (std::max)(destination_end, source_end);
				*destination_buffer = BufferRange{begin, end - begin};
				return true;
			}
			auto destination_texture = std::get_if<TextureRange>(&destination);
			auto source_texture = std::get_if<TextureRange>(&source);
			if (!source_texture) {
				return false;
			}
			bool same_layers =
			    destination_texture->base_array_layer == source_texture->base_array_layer &&
			    destination_texture->array_layer_count == source_texture->array_layer_count;
			bool same_mips =
			    destination_texture->base_mip_level == source_texture->base_mip_level &&
			    destination_texture->mip_level_count == source_texture->mip_level_count;
			if (same_layers) {
				auto destination_end =
				    destination_texture->base_mip_level + destination_texture->mip_level_count;
				auto source_end = source_texture->base_mip_level + source_texture->mip_level_count;
				if (destination_end < source_texture->base_mip_level ||
				    source_end < destination_texture->base_mip_level) {
					return false;
				}
				auto begin =
				    (std::min)(destination_texture->base_mip_level, source_texture->base_mip_level);
				auto end = (std::max)(destination_end, source_end);
				destination_texture->base_mip_level = begin;
				destination_texture->mip_level_count = end - begin;
				return true;
			}
			if (same_mips) {
				auto destination_end =
				    destination_texture->base_array_layer + destination_texture->array_layer_count;
				auto source_end =
				    source_texture->base_array_layer + source_texture->array_layer_count;
				if (destination_end < source_texture->base_array_layer ||
				    source_end < destination_texture->base_array_layer) {
					return false;
				}
				auto begin = (std::min)(destination_texture->base_array_layer,
				                        source_texture->base_array_layer);
				auto end = (std::max)(destination_end, source_end);
				destination_texture->base_array_layer = begin;
				destination_texture->array_layer_count = end - begin;
				return true;
			}
			return false;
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
		 * when every one of these fields matches; the ranges themselves are excluded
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
			QueueType source_queue;
			QueueType destination_queue;
			AccessMode source_mode;
			AccessMode destination_mode;
			ResourceUsage source_usage;
			ResourceUsage destination_usage;

			bool operator==(BarrierTransition const&) const noexcept = default;
		};

		struct BarrierTransitionHash {
			std::size_t operator()(BarrierTransition const& value) const noexcept {
				std::size_t seed = value.resource;
				auto mix = [&seed](std::size_t hash) noexcept {
					seed ^= hash + 0x9e3779b9u + (seed << 6u) + (seed >> 2u);
				};
				mix(value.source_node);
				mix(value.destination_node);
				mix(value.source_batch);
				mix(value.destination_batch);
				mix(static_cast<std::size_t>(value.source_queue));
				mix(static_cast<std::size_t>(value.destination_queue));
				mix(static_cast<std::size_t>(value.source_mode));
				mix(static_cast<std::size_t>(value.destination_mode));
				mix(static_cast<std::size_t>(value.source_usage));
				mix(static_cast<std::size_t>(value.destination_usage));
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
			    .source_queue = barrier.source_queue,
			    .destination_queue = barrier.destination_queue,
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
					if (MergeRanges(existing.source_range, barrier.source_range)) {
						existing.destination_range = existing.source_range;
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
			 * Hands the barriers over in insertion order; the set is empty afterwards.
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
				    (!write || CanWrite(access.mode)) && HasUsage(access.usage, usage)) {
					return;
				}
			}
			throw std::invalid_argument(message);
		}

		struct CommandValidator {
			ExecutionGraph const& graph;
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
					throw std::invalid_argument(
					    "Copy command requires a transfer or graphics node"
					);
				}
				ValidateIndex(
				    source,
				    graph.bindings.resource_count,
				    "Copy command contains an invalid source resource"
				);
				ValidateIndex(
				    destination,
				    graph.bindings.resource_count,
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

			void operator()(BeginRendering const& command) const {
				RequireQueue(QueueType::Graphics, "BeginRendering requires a graphics node");
				if (command.area.x < 0 || command.area.y < 0 || command.area.width == 0u ||
				    command.area.height == 0u) {
					throw std::invalid_argument(
					    "BeginRendering contains an invalid rendering area"
					);
				}
				for (auto const& color : command.colors) {
					ValidateIndex(
					    color.resource,
					    graph.bindings.resource_count,
					    "Color attachment contains an invalid resource"
					);
					ValidateIndex(
					    color.view,
					    graph.bindings.view_count,
					    "Color attachment contains an invalid view"
					);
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
						    graph.bindings.resource_count,
						    "Resolve attachment contains an invalid resource"
						);
						ValidateIndex(
						    *color.resolve_view,
						    graph.bindings.view_count,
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
					    graph.bindings.resource_count,
					    "Depth/stencil attachment contains an invalid resource"
					);
					ValidateIndex(
					    command.depth_stencil->view,
					    graph.bindings.view_count,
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

			void operator()(EndRendering const&) const {
				RequireQueue(QueueType::Graphics, "EndRendering requires a graphics node");
			}

			void operator()(BindPipeline const& command) const {
				if (node.queue != QueueType::Graphics && node.queue != QueueType::Compute) {
					throw std::invalid_argument("BindPipeline requires a graphics or compute node");
				}
				ValidateIndex(
				    command.pipeline,
				    graph.bindings.pipeline_count,
				    "BindPipeline contains an invalid pipeline"
				);
			}

			void operator()(BindResourceGroup const& command) const {
				if (node.queue != QueueType::Graphics && node.queue != QueueType::Compute) {
					throw std::invalid_argument(
					    "BindResourceGroup requires a graphics or compute node"
					);
				}
				ValidateIndex(
				    command.group,
				    graph.bindings.resource_group_count,
				    "BindResourceGroup contains an invalid resource group"
				);
			}

			void operator()(SetPipelineConstants const& command) const {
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

			void operator()(BindVertexBuffer const& command) const {
				RequireQueue(QueueType::Graphics, "BindVertexBuffer requires a graphics node");
				ValidateIndex(
				    command.resource,
				    graph.bindings.resource_count,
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

			void operator()(BindIndexBuffer const& command) const {
				RequireQueue(QueueType::Graphics, "BindIndexBuffer requires a graphics node");
				ValidateIndex(
				    command.resource,
				    graph.bindings.resource_count,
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

			void operator()(Viewport const& command) const {
				RequireQueue(QueueType::Graphics, "Viewport requires a graphics node");
				if (command.width < 0.0f || command.height < 0.0f || command.minimum_depth < 0.0f ||
				    command.maximum_depth > 1.0f || command.minimum_depth > command.maximum_depth) {
					throw std::invalid_argument("Viewport contains invalid bounds");
				}
			}

			void operator()(Scissor const& command) const {
				RequireQueue(QueueType::Graphics, "Scissor requires a graphics node");
				if (command.x < 0 || command.y < 0) {
					throw std::invalid_argument("Scissor contains a negative offset");
				}
			}

			void operator()(Draw const&) const {
				RequireQueue(QueueType::Graphics, "Draw requires a graphics node");
			}

			void operator()(DrawMeshTasks const&) const {
				RequireQueue(QueueType::Graphics, "DrawMeshTasks requires a graphics node");
			}

			void operator()(DrawIndexed const&) const {
				RequireQueue(QueueType::Graphics, "DrawIndexed requires a graphics node");
			}

			void operator()(Dispatch const& command) const {
				RequireQueue(QueueType::Compute, "Dispatch requires a compute node");
				if (command.group_count_x == 0u || command.group_count_y == 0u ||
				    command.group_count_z == 0u) {
					throw std::invalid_argument("Dispatch group counts must be non-zero");
				}
			}

			void operator()(TraceRays const& command) const {
				RequireQueue(QueueType::Compute, "TraceRays requires a compute node");
				if (command.width == 0u || command.height == 0u || command.depth == 0u) {
					throw std::invalid_argument("TraceRays dimensions must be non-zero");
				}
			}

			void operator()(BuildAccelerationStructure const& command) const {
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
				ValidateAccess(
				    node,
				    command.input,
				    true,
				    false,
				    ResourceUsage::AccelerationStructureInput,
				    "Acceleration structure input requires read access"
				);
				ValidateAccess(
				    node,
				    command.scratch,
				    false,
				    true,
				    ResourceUsage::AccelerationStructureScratch,
				    "Acceleration structure scratch requires write access"
				);
			}

			void operator()(CopyBuffer const& command) const {
				ValidateCopy(command.source, command.destination);
				if (command.size == 0u) {
					throw std::invalid_argument("CopyBuffer size must be non-zero");
				}
			}

			void operator()(CopyBufferToTexture const& command) const {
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

			void operator()(CopyTextureToBuffer const& command) const {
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

			void operator()(CopyTexture const& command) const {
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
					throw std::invalid_argument(
					    "CopyTexture source and destination extents differ"
					);
				}
			}

			void operator()(WriteBuffer const& command) const {
				RequireQueue(QueueType::Transfer, "WriteBuffer requires a transfer node");
				ValidateIndex(
				    command.resource,
				    graph.bindings.resource_count,
				    "WriteBuffer contains an invalid resource"
				);
				if (command.data.empty()) {
					throw std::invalid_argument("WriteBuffer data must not be empty");
				}
				if (command.offset >
				    (std::numeric_limits<std::size_t>::max)() - command.data.size()) {
					throw std::invalid_argument("WriteBuffer range overflows");
				}
				// WriteBuffer is a host-side write (D3D12 Map / vmaMapMemory / MapAsync):
				// it does not change the GPU-side resource state, so it declares no
				// access of its own. The target only needs a read/copy-source access if
				// it is subsequently consumed by a CopyBuffer/CopyBufferToTexture.
			}

			void operator()(Present const& command) const {
				RequireQueue(QueueType::Present, "Present requires a presentation node");
				ValidateIndex(
				    command.source,
				    graph.bindings.resource_count,
				    "Present contains an invalid source resource"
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

		ExecutionPlan CompileExecutionPlan(ExecutionGraph&& graph) {
			// The builder hands its graph over for the last time here, so the recorded
			// commands move into the plan's batches instead of being deep-copied.
			auto nodes = std::move(graph.nodes);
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
					    graph.bindings.resource_count,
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
							throw std::invalid_argument(
							    "EndRendering has no matching BeginRendering"
							);
						}
						rendering = false;
					} else if (
					    (std::holds_alternative<Draw>(command) ||
						 std::holds_alternative<DrawIndexed>(command) ||
						 std::holds_alternative<DrawMeshTasks>(command)) &&
					    !rendering
					) {
						throw std::invalid_argument(
						    "Draw commands require an active rendering scope"
						);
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
					std::visit(CommandValidator{graph, node}, command);
				}
				if (rendering) {
					throw std::invalid_argument(
					    "Rendering scope must end in the node where it begins"
					);
				}
			}

			// Ready nodes are indexed by id as well as by queue, so the selection rule --
			// prefer the previous node's queue, otherwise the lowest id -- stays exact
			// without scanning the whole ready set on every step.
			std::set<std::size_t> ready_by_id;
			std::map<QueueType, std::set<std::size_t>> ready_by_queue;
			auto mark_ready = [&](std::size_t id) {
				ready_by_id.insert(id);
				ready_by_queue[nodes[id].queue].insert(id);
			};
			for (std::size_t index = 0u; index < indegrees.size(); ++index) {
				if (indegrees[index] == 0u) {
					mark_ready(index);
				}
			}
			ExecutionPlan plan;
			plan.bindings = graph.bindings;
			plan.topological_order.reserve(nodes.size());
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
				plan.topological_order.emplace_back(node);
				preferred_queue = nodes[node].queue;
				for (auto dependent : dependents[node]) {
					if (--indegrees[dependent] == 0u) {
						mark_ready(dependent);
					}
				}
			}
			if (plan.topological_order.size() != nodes.size()) {
				throw std::invalid_argument("Command graph contains a dependency cycle");
			}

			struct PreviousAccess {
				std::size_t node;
				ResourceAccess access;
			};
			std::vector<std::vector<PreviousAccess>> previous_accesses(
			    graph.bindings.resource_count
			);
			BarrierSet barriers;
			for (auto node_id : plan.topological_order) {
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
						        .source_queue = nodes[source.node].queue,
						        .destination_queue = nodes[node_id].queue,
						        .source_mode = source.access.mode,
						        .destination_mode = access.mode,
						        .source_usage = source.access.usage,
						        .destination_usage = access.usage,
						        .source_range = range,
						        .destination_range = range
						    }
						);
					}
					for (
					    auto previous_access = previous.begin(); previous_access != previous.end();
					) {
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

			plan.node_batches.resize(nodes.size());
			for (auto node_id : plan.topological_order) {
				auto const& node = nodes[node_id];
				if (plan.batches.empty() || plan.batches.back().queue != node.queue) {
					auto batch_id = plan.batches.size();
					plan.batches.push_back({.id = batch_id, .queue = node.queue});
				}
				plan.node_batches[node_id] = plan.batches.back().id;
			}

			for (auto const& node : nodes) {
				auto destination_batch = plan.node_batches[node.id];
				auto& dependencies = plan.batches[destination_batch].dependencies;
				for (auto dependency : node.dependencies) {
					auto source_batch = plan.node_batches[dependency];
					if (source_batch != destination_batch) {
						AddDependency(dependencies, source_batch);
					}
				}
			}
			// Batch assignment changes the transition identity these barriers are indexed
			// by, so it is applied to a copy instead of to the accumulated set.
			std::vector<ExecutionBarrier> assigned_barriers;
			assigned_barriers.reserve(barriers.Items().size());
			for (auto const& barrier : barriers.Items()) {
				auto value = barrier;
				value.source_batch = plan.node_batches[value.source_node];
				value.destination_batch = plan.node_batches[value.destination_node];
				assigned_barriers.emplace_back(value);
			}
			std::vector<BarrierSet> batch_barriers(plan.batches.size());
			std::vector<BarrierSet> batch_release_barriers(plan.batches.size());
			for (auto const& barrier : assigned_barriers) {
				batch_barriers[barrier.destination_batch].Add(barrier);
				if (barrier.CrossQueue()) {
					batch_release_barriers[barrier.source_batch].Add(barrier);
				}
			}
			for (std::size_t index = 0u; index < plan.batches.size(); ++index) {
				plan.batches[index].barriers = batch_barriers[index].Release();
				plan.batches[index].release_barriers = batch_release_barriers[index].Release();
			}
			plan.first_accesses.resize(graph.bindings.resource_count);
			plan.last_accesses.resize(graph.bindings.resource_count);
			for (auto node_id : plan.topological_order) {
				for (auto const& access : nodes[node_id].accesses) {
					AddBoundaryAccess(
					    plan.first_accesses[access.resource],
					    ExecutionBoundaryAccess{
					        .resource = access.resource,
					        .node = node_id,
					        .batch = plan.node_batches[node_id],
					        .queue = nodes[node_id].queue,
					        .mode = access.mode,
					        .usage = access.usage,
					        .range = access.range
					    }
					);
				}
			}
			for (
			    auto node = plan.topological_order.rbegin(); node != plan.topological_order.rend();
			    ++node
			) {
				for (auto const& access : nodes[*node].accesses) {
					AddBoundaryAccess(
					    plan.last_accesses[access.resource],
					    ExecutionBoundaryAccess{
					        .resource = access.resource,
					        .node = *node,
					        .batch = plan.node_batches[*node],
					        .queue = nodes[*node].queue,
					        .mode = access.mode,
					        .usage = access.usage,
					        .range = access.range
					    }
					);
				}
			}
			for (auto node_id : plan.topological_order) {
				auto batch = plan.node_batches[node_id];
				plan.batches[batch].nodes.emplace_back(std::move(nodes[node_id]));
			}
			return plan;
		}

		/**
		 * \~english
		 * @brief Move-only receiver the completion driver invokes with its stop token.
		 *
		 * Hand-written rather than std::function or std::move_only_function: a callable that fits
		 * in the buffer below is stored inline, so the receivers built here queue without touching
		 * the heap, and a larger one costs a single allocation instead of an allocation plus a
		 * second wrapper. One dispatch table per callable type keeps the call to a single indirect
		 * call, with no virtual dispatch and no copying: a queued task is moved into the queue.
		 * \~chinese
		 * @brief 完成驱动程序使用停止令牌调用的仅可移动接收器。
		 * 能放下的可调用对象直接内联存储，超出容量的对象只分配一次。每种可调用类型有一张派发表，调用通过一次间接调用完成，无需虚函数派发。任务以移动方式入队。
		 * \~
		 */
		class CompletionTask {
		private:
			/**
			 * \~english
			 * How one stored callable is reached, destroyed and relocated.
			 * \~chinese
			 * 调用、销毁和搬移已保存可调用对象的方式。
			 * \~
			 */
			struct Dispatch {
				void (*invoke)(void* storage, std::stop_token stop);
#if defined(__EMSCRIPTEN__)
				bool (*TryInvoke)(void* storage);
#endif // defined(__EMSCRIPTEN__)
				void (*destroy)(void* storage) noexcept;
				void (*move)(void* from, void* to) noexcept;
			};

			/**
			 * \~english
			 * @brief Holds an inline completion token plus its engagement flag and operation pointer.
			 * \~chinese
			 * @brief 持有内联完成令牌、表示令牌有效的标志及操作指针。
			 * \~
			 */
			static constexpr std::size_t kInlineSize =
			    fyuu_rhi::details::CompletionTokenStorageSize + 2u * sizeof(void*);
			static constexpr std::size_t kInlineAlignment = alignof(void*);

			/**
			 * \~english
			 * Dispatch for the callable type @p Function, choosing where it is stored.
			 * \~chinese
			 * 为 @p Function 提供派发并选择其存储位置。
			 * \~
			 */
			template <class Function> struct Table {
			public:
				/**
				 * \~english
				 * Inline storage demands a non-throwing move, because moving a CompletionTask is
				 * noexcept; a callable that cannot promise that is stored on the heap, where
				 * moving only transfers the pointer.
				 * \~chinese
				 * CompletionTask 移动为 noexcept。不能保证无异常移动的可调用对象保存在堆上，移动时仅转移指针。
				 * \~
				 */
				static constexpr bool inline_stored = sizeof(Function) <= kInlineSize &&
				    alignof(Function) <= kInlineAlignment &&
				    std::is_nothrow_move_constructible_v<Function>;

			private:
				static std::byte* Bytes(void* storage) noexcept {
					return static_cast<std::byte*>(storage);
				}

				/**
				 * \~english
				 * The callable held in @p storage; only meaningful while a table is installed.
				 * \~chinese
				 * @p storage 中的可调用对象，仅在已安装派发表时有效。
				 * \~
				 */
				static Function* Target(void* storage) noexcept {
					if constexpr (inline_stored) {
						return std::launder(reinterpret_cast<Function*>(Bytes(storage)));
					} else {
						return *reinterpret_cast<Function**>(Bytes(storage));
					}
				}

				static void Invoke(void* storage, std::stop_token stop) {
					(*Target(storage))(stop);
				}

#if defined(__EMSCRIPTEN__)
				/**
				 * \~english
				 * @brief Deliver only a terminal GPU result, without suspending a browser callback.
				 * \~chinese
				 * @brief 只交付终结的 GPU 结果，浏览器回调无需挂起。
				 * \~
				 */
				static bool TryInvoke(void* storage) {
					if constexpr (requires(Function& FunctionObject) {
						              FunctionObject(std::stop_token{}, true);
					              }) {
						return (*Target(storage))(std::stop_token{}, true);
					} else {
						(*Target(storage))(std::stop_token{});
						return true;
					}
				}
#endif // defined(__EMSCRIPTEN__)

				static void Destroy(void* storage) noexcept {
					if constexpr (inline_stored) {
						std::destroy_at(Target(storage));
					} else {
						delete Target(storage);
					}
				}

				/**
				 * \~english
				 * Moves the callable into the unset buffer @p to and empties @p from; the owner
				 * hands over ownership by moving its table pointer across in the same step.
				 * \~chinese
				 * 将可调用对象移入空缓冲区 @p to 并清空 @p from。所有者同时转移派发表指针，完成所有权转移。
				 * \~
				 */
				static void Move(void* from, void* to) noexcept {
					if constexpr (inline_stored) {
						std::construct_at(
						    reinterpret_cast<Function*>(Bytes(to)),
						    std::move(*Target(from))
						);
						std::destroy_at(Target(from));
					} else {
						*reinterpret_cast<Function**>(Bytes(to)) =
						    std::exchange(*reinterpret_cast<Function**>(Bytes(from)), nullptr);
					}
				}

			public:
				static constexpr Dispatch value{
				    &Invoke,
#if defined(__EMSCRIPTEN__)
				    &TryInvoke,
#endif // defined(__EMSCRIPTEN__)
				    &Destroy,
				    &Move
				};
			};

			/**
			 * \~english
			 * Null for an empty task, which is the only state whose call is undefined.
			 * \~chinese
			 * 空任务的表指针为空，此时调用的行为未定义。
			 * \~
			 */
			const Dispatch* m_table = nullptr;
			alignas(kInlineAlignment) std::byte m_storage[kInlineSize];

			void Reset() noexcept {
				if (m_table) {
					m_table->destroy(m_storage);
					m_table = nullptr;
				}
			}

			template <class Function> void Emplace(Function&& function) {
				using Target = std::remove_cvref_t<Function>;
				if constexpr (Table<Target>::inline_stored) {
					std::construct_at(
					    reinterpret_cast<Target*>(m_storage),
					    std::forward<Function>(function)
					);
				} else {
					// One allocation for the whole callable; the buffer holds only its address.
					std::construct_at(
					    reinterpret_cast<Target**>(m_storage),
					    new Target(std::forward<Function>(function))
					);
				}
				m_table = &Table<Target>::value;
			}

		public:
			CompletionTask() noexcept = default;

			template <class Function>
			    requires(!std::same_as<std::remove_cvref_t<Function>, CompletionTask>)
			explicit CompletionTask(Function&& function) {
				Emplace(std::forward<Function>(function));
			}

			CompletionTask(CompletionTask&& other) noexcept :
			    m_table(std::exchange(other.m_table, nullptr)) {
				if (m_table) {
					m_table->move(other.m_storage, m_storage);
				}
			}

			CompletionTask& operator=(CompletionTask&& other) noexcept {
				if (this != &other) {
					Reset();
					m_table = std::exchange(other.m_table, nullptr);
					if (m_table) {
						m_table->move(other.m_storage, m_storage);
					}
				}
				return *this;
			}

			CompletionTask(CompletionTask const&) = delete;
			CompletionTask& operator=(CompletionTask const&) = delete;

			~CompletionTask() noexcept {
				Reset();
			}

			/**
			 * \~english
			 * Invokes the stored callable; calling an empty task is undefined.
			 * \~chinese
			 * 调用已保存的可调用对象。调用空任务的行为未定义。
			 * \~
			 */
			void operator()(std::stop_token stop) {
				m_table->invoke(m_storage, stop);
			}

#if defined(__EMSCRIPTEN__)
			/**
			 * \~english
			 * @brief Return false while pending; true after delivering one completion.
			 * \~chinese
			 * @brief 待完成时返回 false，交付一次完成结果后返回 true。
			 * \~
			 */
			bool TryInvoke() {
				return m_table->TryInvoke(m_storage);
			}
#endif // defined(__EMSCRIPTEN__)

			/**
			 * \~english
			 * Whether @p Function is stored inline rather than in one heap allocation.
			 * \~chinese
			 * @p Function 是否直接内联存储，超出条件时使用一次堆分配。
			 * \~
			 */
			template <class Function>
			static constexpr bool FitsInline = Table<Function>::inline_stored;
		};

		/**
		 * \~english
		 * Wraps @p function into a CompletionTask, storing it inline when it fits.
		 * \~chinese
		 * 将 @p function 保存到 CompletionTask，容量允许时使用内联存储。
		 * \~
		 */
		template <class Function> CompletionTask MakeCompletionTask(Function&& function) {
			return CompletionTask(std::forward<Function>(function));
		}

		/**
		 * \~english
		 * @brief Hands a finished operation's completion task to the completion driver.
		 *
		 * Defined in an implementation unit, where the driver keeps its state on the stack of the
		 * thread that owns it rather than in a heap object exported from this module.
		 * \~chinese
		 * @brief 将已完成操作的完成任务交给完成驱动程序。
		 * 定义位于实现单元，驱动程序将状态保存在其所属线程的栈上。
		 * \~
		 */
		void EnqueueCompletionTask(CompletionTask&& task);

		/**
		 * \~english
		 * Drains and stops the completion driver; see ShutdownCompletionPool().
		 * \~chinese
		 * 等待完成驱动程序排空并停止，参见 ShutdownCompletionPool()。
		 * \~
		 */
		void ShutdownCompletionDriver();

	} // namespace details

#if defined(__EMSCRIPTEN__)
	/**
	 * \~english
	 * @brief Owned CSS selector identifying an HTML canvas, for example "#canvas".
	 * @note The host keeps the selected canvas alive while presentation uses it.
	 * The selector is owned so deferred command graphs do not borrow host text.
	 * \~chinese
	 * @brief 用于标识 HTML canvas 的自有 CSS 选择器，例如 "#canvas"。
	 * @note 呈现期间由宿主保持选中的 canvas 存活。选择器按值持有，使延迟提交的命令图无需借用宿主文本。
	 * \~
	 */
	using PlatformHandle = std::string;
#elif defined(_WIN32)
	using PlatformHandle = HWND;
#elif defined(__ANDROID__)
	using PlatformHandle = ANativeWindow*;
#elif defined(__linux__)
	struct X11PlatformHandle {
		Display* display;
		Window window;

		bool operator==(X11PlatformHandle const&) const = default;
	};

	struct WaylandPlatformHandle {
		wl_display* display;
		wl_surface* surface;

		bool operator==(WaylandPlatformHandle const&) const = default;
	};

	/** @brief An active DRM CRTC on the device selected by InstanceDescriptor::egl_drm_master_fd. */
	struct DrmPlatformHandle {
		std::uint32_t crtc_id;

		bool operator==(DrmPlatformHandle const&) const = default;
	};

	using PlatformHandle = std::variant<X11PlatformHandle, WaylandPlatformHandle, DrmPlatformHandle>;
#elif defined(__APPLE__)
	using PlatformHandle = CA::MetalLayer*;
#endif // defined(_WIN32)

	/**
	 * \~english
	 * @brief Move-only backend completion state for submitted GPU work.
	 *
	 * Poll() is non-blocking, Wait() blocks. Once complete, Error() contains a captured
	 * failure or IsStopped() reports cancellation; a successful token has neither.
	 * \~chinese
	 * @brief 表示已提交 GPU 工作的后端完成状态，仅可移动。
	 * Poll() 不阻塞，Wait() 会阻塞。完成后，Error() 包含捕获的错误，或 IsStopped() 表示取消。成功时两者均未设置。
	 * \~
	 */
	class CompletionToken {
	public:
		using ImplementationStorage = plastic::FastPimpl<
		    struct CompletionTokenImplementation,
		    fyuu_rhi::details::CompletionTokenStorageSize>;

	private:
		ImplementationStorage m_impl;

	public:
		CompletionToken() noexcept;

		explicit CompletionToken(ImplementationStorage&& impl) noexcept;

		CompletionToken(CompletionToken const&) = delete;
		CompletionToken& operator=(CompletionToken const&) = delete;
		CompletionToken(CompletionToken&& other) noexcept;
		CompletionToken& operator=(CompletionToken&& other) noexcept;
		~CompletionToken() noexcept;

		bool Poll() noexcept;

		/**
		 * \~english
		 * @brief Blocks until the work reaches a terminal state or a stop is requested.
		 *
		 * Returns true when Poll() reports a terminal state, so Error()/IsStopped() are
		 * meaningful and the bound objects are safe to use. Returns false only when
		 * @p stop_token was observed requested while the work was still incomplete; the
		 * GPU work itself is not cancellable once submitted.
		 *
		 * The wait itself is event-driven where the backend offers a primitive for it: a
		 * normal completion is observed as soon as the GPU signals it, and a stop request is
		 * honoured within the backend's own bounded blocking granularity.
		 * \~chinese
		 * @brief 阻塞至工作进入终态或收到停止请求。
		 * Poll() 报告终态时返回 true，此时可读取 Error() 和 IsStopped()，绑定对象也可安全使用。
		 * 只在工作尚未完成并观察到 @p stop_token 已请求停止时返回 false。GPU 工作一经提交便无法取消。
		 * 后端提供事件等待机制时，收到 GPU 信号即观察到完成。处理停止请求的延迟受后端阻塞粒度限制。
		 * \~
		 */
		bool Wait(std::stop_token stop_token) noexcept;

		std::exception_ptr Error() noexcept;

		bool IsStopped() noexcept;
	};

	struct CommandSchedulerContext;
	class CommandScheduler;
	template <class Receiver> class CommandGraphBindings;

	class CommandGraphBuilder;
	class CommandGraphResources;

} // namespace fyuu_rhi::execution

namespace fyuu_rhi::execution {
	/**
	 * \~english
	 * @brief Borrows one complete submission only for native validation, recording and enqueueing.
	 * \~chinese
	 * @brief 仅在原生校验、录制和入队期间借用一次完整提交。
	 * \~
	 */
	struct CommandExecutionBindings {
		std::shared_ptr<CommandSchedulerContext> const& owner;
		ExecutionPlan const& plan;
		std::span<PlatformHandle const> presentation_targets;
		std::span<Resource const> resources;
		std::span<View const> views;
		std::span<Sampler const> samplers;
		std::span<Pipeline const> pipelines;
		std::span<PipelineResourceGroup const> resource_groups;
		StopTokenView stop_token;
	};

	/**
	 * \~english
	 * @brief Owns a planned graph and all its bound objects independently of receiver type.
	 * \~chinese
	 * @brief 持有已规划的命令图和所有绑定对象，与接收器类型无关。
	 * \~
	 */
	class CommandGraphSubmission {
	private:
		std::shared_ptr<CommandSchedulerContext> m_context;
		ExecutionPlan m_plan;
		std::vector<Resource> m_resources;
		std::vector<View> m_views;
		std::vector<Sampler> m_samplers;
		std::vector<Pipeline> m_pipelines;
		std::vector<PipelineResourceGroup> m_resource_groups;
		std::vector<PlatformHandle> m_presentation_targets;

		template <class Value>
		static void BindAt(std::vector<Value>& bindings, std::size_t index, Value&& value) {
			if (index >= bindings.size()) {
				throw std::out_of_range("Command graph binding index is out of range");
			}
			if (bindings[index]) {
				throw std::logic_error("Command graph binding is already occupied");
			}
			if (!value) {
				throw std::invalid_argument("Cannot bind an empty command graph object");
			}
			bindings[index] = std::move(value);
		}

		template <class Value>
		static void ValidateBindings(std::vector<Value> const& bindings) {
			for (auto const& binding : bindings) {
				if (!binding) {
					throw std::invalid_argument("Command graph contains an unbound object");
				}
			}
		}

	public:
		CommandGraphSubmission(
		    std::shared_ptr<CommandSchedulerContext> const& context, ExecutionPlan&& plan
		) :
		    m_context(context), m_plan(std::move(plan)),
		    m_resources(m_plan.bindings.resource_count), m_views(m_plan.bindings.view_count),
		    m_samplers(m_plan.bindings.sampler_count), m_pipelines(m_plan.bindings.pipeline_count),
		    m_resource_groups(m_plan.bindings.resource_group_count) {
		}

		void BindResource(std::size_t index, Resource&& resource) {
			BindAt(m_resources, index, std::move(resource));
		}

		void BindView(std::size_t index, View&& view) {
			BindAt(m_views, index, std::move(view));
		}

		void BindSampler(std::size_t index, Sampler&& sampler) {
			BindAt(m_samplers, index, std::move(sampler));
		}

		void BindPipeline(std::size_t index, Pipeline&& pipeline) {
			BindAt(m_pipelines, index, std::move(pipeline));
		}

		void BindResourceGroup(std::size_t index, PipelineResourceGroup&& group) {
			BindAt(m_resource_groups, index, std::move(group));
		}

		template <class... PlatformHandleArgs>
		void SetPresentationTarget(PlatformHandleArgs&&... args) {
			m_presentation_targets.emplace_back(std::forward<PlatformHandleArgs>(args)...);
		}

	private:
		/**
		 * \~english
		 * @brief Rejects missing bindings and presentation targets before any native submission.
		 * \~chinese
		 * @brief 在原生提交前拒绝缺少绑定或呈现目标的命令图。
		 * \~
		 */
		void Validate() const {
			ValidateBindings(m_resources);
			ValidateBindings(m_views);
			ValidateBindings(m_samplers);
			ValidateBindings(m_pipelines);
			ValidateBindings(m_resource_groups);
			for (auto const& batch : m_plan.batches) {
				for (auto const& node : batch.nodes) {
					for (auto const& command : node.commands) {
						if (auto present = std::get_if<Present>(&command);
						    present && present->target >= m_presentation_targets.size()) {
							throw std::invalid_argument("Present contains an unbound presentation target");
						}
					}
				}
			}
		}

	public:
		/**
		 * \~english
		 * @brief Executes the owned binding set; the operation retains it through terminal delivery.
		 * \~chinese
		 * @brief 执行已接管的绑定集合。操作在交付终态前一直持有它。
		 * \~
		 */
		CompletionToken Execute(StopTokenView stop_token);

		/**
		 * \~english
		 * @brief Transfers every slot to the terminal receiver after completion or pre-submit failure.
		 * \~chinese
		 * @brief 完成或提交前失败后，将每个槽位移交给接收终态的对象。
		 * \~
		 */
		CommandGraphResources ReleaseBindings() noexcept;
	};
} // namespace fyuu_rhi::execution

export namespace fyuu_rhi::execution {
	/**
	 * \~english
	 * @brief Copyable entry point for building and submitting command graphs.
	 *
	 * Copies share native scheduling state. Independent graphs may execute
	 * concurrently; synchronization is restricted to native objects that require it.
	 * \~chinese
	 * @brief 构建和提交命令图的可复制入口。
	 * 副本共享原生调度状态。独立命令图可并发执行，仅对有同步要求的原生对象执行同步。
	 * \~
	 */
	class CommandScheduler {
	private:
		std::shared_ptr<struct CommandSchedulerContext> m_impl;

	public:
		CommandScheduler() noexcept = default;

		explicit CommandScheduler(std::shared_ptr<CommandSchedulerContext> const& impl) noexcept :
		    m_impl(impl) {
		}

		/**
		 * \~english
		 * Starts a fresh graph without reserving queues or creating GPU sync objects.
		 * \~chinese
		 * 开始构建新命令图，无需预留队列或创建 GPU 同步对象。
		 * \~
		 */
		CommandGraphBuilder schedule() const noexcept;
	};

	/**
	 * \~english
	 * @brief Owns every object returned after a command graph reaches a terminal state.
	 *
	 * Each Take function consumes its indexed slot exactly once. Indices are the
	 * values returned by the matching CommandGraphBuilder Register function.
	 * \~chinese
	 * @brief 持有命令图进入终态后归还的所有对象。
	 * 各 Take 函数只消费其对应索引的槽位一次。索引使用相应 CommandGraphBuilder 注册函数的返回值。
	 * \~
	 */
	class CommandGraphResources {
	private:
		std::vector<Resource> m_resources;
		std::vector<View> m_views;
		std::vector<Sampler> m_samplers;
		std::vector<Pipeline> m_pipelines;
		std::vector<PipelineResourceGroup> m_resource_groups;

		/**
		 * \~english
		 * @brief Allows only the graph's owning submission to transfer all terminal result slots.
		 * @note Public Take operations consume individual objects and cannot reconstruct the
		 * private slot layout, including empty slots returned after incomplete binding.
		 * \~chinese
		 * @brief 仅允许持有命令图的提交操作转移全部终态结果槽位。
		 * @note 公开 Take 操作逐个取走对象，无法重建内部槽位布局，其中包括绑定不全时归还的空槽位。
		 * \~
		 */
		friend CommandGraphResources CommandGraphSubmission::ReleaseBindings() noexcept;

		template <class Value> static Value Take(std::vector<Value>& values, std::size_t index) {
			if (index >= values.size()) {
				throw std::out_of_range("Command graph result index is out of range");
			}
			auto& value = values[index];
			if (!value) {
				throw std::logic_error("Command graph result object is unavailable");
			}
			return std::move(value);
		}

		CommandGraphResources(
		    std::vector<Resource>&& resources,
		    std::vector<View>&& views,
		    std::vector<Sampler>&& samplers,
		    std::vector<Pipeline>&& pipelines,
		    std::vector<PipelineResourceGroup>&& resource_groups
		) noexcept :
		    m_resources(std::move(resources)), m_views(std::move(views)),
		    m_samplers(std::move(samplers)), m_pipelines(std::move(pipelines)),
		    m_resource_groups(std::move(resource_groups)) {
		}

	public:
		Resource TakeResource(std::size_t index) {
			return Take(m_resources, index);
		}

		View TakeView(std::size_t index) {
			return Take(m_views, index);
		}

		Sampler TakeSampler(std::size_t index) {
			return Take(m_samplers, index);
		}

		Pipeline TakePipeline(std::size_t index) {
			return Take(m_pipelines, index);
		}

		PipelineResourceGroup TakeResourceGroup(std::size_t index) {
			return Take(m_resource_groups, index);
		}
	};

} // namespace fyuu_rhi::execution

namespace fyuu_rhi::execution {
	inline CommandGraphResources CommandGraphSubmission::ReleaseBindings() noexcept {
		return CommandGraphResources(
		    std::move(m_resources), std::move(m_views), std::move(m_samplers),
		    std::move(m_pipelines), std::move(m_resource_groups)
		);
	}
} // namespace fyuu_rhi::execution

export namespace fyuu_rhi::execution {

#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
	template <class Receiver>
	concept CommandGraphReceiver = std::move_constructible<Receiver> &&
	    requires(Receiver& receiver,
		         Receiver&& completed_receiver,
		         CommandGraphResources&& resources,
		         std::exception_ptr error) {
		    { receiver.RecoverBindings(std::move(resources)) } noexcept;
		    std::execution::get_env(receiver);
		    {
			    std::execution::set_value(std::move(completed_receiver), std::move(resources))
		    } noexcept;
		    { std::execution::set_error(std::move(completed_receiver), error) } noexcept;
		    { std::execution::set_stopped(std::move(completed_receiver)) } noexcept;
	    };
#else
	template <class Receiver>
	concept CommandGraphReceiver = std::move_constructible<Receiver> &&
	    requires(Receiver& receiver,
		         Receiver&& completed_receiver,
		         CommandGraphResources&& resources,
		         std::exception_ptr error) {
		    receiver.get_env();
		    { receiver.RecoverBindings(std::move(resources)) } noexcept;
		    { std::move(completed_receiver).set_value(std::move(resources)) } noexcept;
		    { std::move(completed_receiver).set_error(error) } noexcept;
		    { std::move(completed_receiver).set_stopped() } noexcept;
	    };
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L

	/**
	 * \~english
	 * @brief Single-use builder for a dependency-ordered command graph.
	 *
	 * Register typed binding slots, create nodes, declare accesses, record commands,
	 * then move the builder into connect(). Actual GPU objects are moved into the
	 * resulting CommandGraphBindings.
	 * \~chinese
	 * @brief 构建按依赖排序的命令图，仅可使用一次。
	 * 注册类型化绑定槽位，创建节点，声明访问并录制命令，然后将构建器移入 connect()。实际 GPU 对象移入生成的 CommandGraphBindings。
	 * \~
	 */
	class CommandGraphBuilder {
	public:
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
		using sender_concept = std::execution::sender_t;
		using completion_signatures = std::execution::completion_signatures<
		    std::execution::set_value_t(CommandGraphResources),
		    std::execution::set_error_t(std::exception_ptr),
		    std::execution::set_stopped_t()>;
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
	private:
		/**
		 * \~english
		 * @brief Allows schedule() alone to attach a fresh builder to the scheduler's context.
		 * @note No public context accessor exists; preserving that association requires
		 * constructing the builder here rather than exposing scheduler storage.
		 * \~chinese
		 * @brief 仅允许 schedule() 将新构建器关联到调度器上下文。
		 * @note 此处构造可建立上下文关联，同时限制对调度器存储的访问。
		 * \~
		 */
		friend CommandGraphBuilder CommandScheduler::schedule() const noexcept;

		std::shared_ptr<CommandSchedulerContext> m_context;
		ExecutionGraph m_graph;

		explicit CommandGraphBuilder(
		    std::shared_ptr<CommandSchedulerContext> const& context
		) noexcept : m_context(context), m_graph() {
		}

		ExecutionNode& GetNode(std::size_t id) {
			if (id >= m_graph.nodes.size() || m_graph.nodes[id].id != id) {
				throw std::out_of_range("Command graph node does not exist");
			}
			return m_graph.nodes[id];
		}

	public:
		class Node;

		[[nodiscard]] Node CreateNode(QueueType queue, std::optional<Node> const& dependency);

		/**
		 * \~english
		 * @brief Lightweight handle used to edit one node owned by its builder.
		 * \~chinese
		 * @brief 用于编辑构建器中某个节点的轻量句柄。
		 * \~
		 */
		class Node {
			/**
			 * \~english
			 * @brief Allows only node creation to mint a handle for an appended graph slot.
			 * @note A public handle constructor would permit arbitrary builder/index pairs
			 * without the graph append and dependency validation performed by CreateNode.
			 * \~chinese
			 * @brief 仅在创建节点时为已追加的图槽位生成句柄。
			 * @note CreateNode 追加节点并校验依赖。限制构造权限以确保所有句柄对应通过此校验的构建器和索引。
			 * \~
			 */
			friend Node CommandGraphBuilder::CreateNode(QueueType, std::optional<Node> const&);

			CommandGraphBuilder* m_builder;
			std::size_t m_index;

			Node(CommandGraphBuilder* builder, std::size_t index) noexcept :
			    m_builder(builder), m_index(index) {
			}

		public:
			/**
			 * \~english
			 * Adds a directed dependency; both nodes must belong to this builder.
			 * \~chinese
			 * 添加一条有向依赖，两个节点须属于同一个构建器。
			 * \~
			 */
			Node& DependsOn(Node const& dependency) {
				if (m_builder != dependency.m_builder) {
					throw std::invalid_argument(
					    "Command graph dependency belongs to another builder"
					);
				}
				m_builder->GetNode(m_index).dependencies.emplace_back(dependency.m_index);
				return *this;
			}

			/**
			 * \~english
			 * Declares a resource range accessed by this node.
			 * \~chinese
			 * 声明节点访问的资源范围。
			 * \~
			 */
			Node& Access(ResourceAccess const& access) {
				m_builder->GetNode(m_index).accesses.emplace_back(access);
				return *this;
			}

			template <class Command>
			    requires std::constructible_from<CommandRecord, Command>
			/**
			 * \~english
			 * Appends one command in node-local recording order.
			 * \~chinese
			 * 按当前节点的录制顺序追加一条命令。
			 * \~
			 */
			Node& Record(Command&& command) {
				m_builder->GetNode(m_index).commands.emplace_back(std::forward<Command>(command));
				return *this;
			}
		};

		[[nodiscard]] std::size_t RegisterResource() noexcept {
			return m_graph.bindings.resource_count++;
		}

		[[nodiscard]] std::size_t RegisterView() noexcept {
			return m_graph.bindings.view_count++;
		}

		[[nodiscard]] std::size_t RegisterSampler() noexcept {
			return m_graph.bindings.sampler_count++;
		}

		[[nodiscard]] std::size_t RegisterPipeline() noexcept {
			return m_graph.bindings.pipeline_count++;
		}

		[[nodiscard]] std::size_t RegisterResourceGroup() noexcept {
			return m_graph.bindings.resource_group_count++;
		}

		template <class Receiver>
		    requires CommandGraphReceiver<std::remove_cvref_t<Receiver>>
		CommandGraphBindings<std::remove_cvref_t<Receiver>> connect(Receiver&& receiver) &&;
	};

	inline CommandGraphBuilder CommandScheduler::schedule() const noexcept {
		return CommandGraphBuilder{m_impl};
	}

	inline CommandGraphBuilder::Node CommandGraphBuilder::CreateNode(
	    QueueType queue = QueueType::Graphics,
	    std::optional<Node> const& dependency = std::nullopt
	) {
		auto id = m_graph.nodes.size();
		m_graph.nodes.push_back({.id = id, .queue = queue});
		Node node{this, id};
		if (dependency) {
			node.DependsOn(*dependency);
		}
		return node;

	}

	/**
	 * \~english
	 * @brief Move-only operation state containing a planned graph and its GPU objects.
	 *
	 * Bind every registered slot exactly once, set presentation targets, then call
	 * start(). On success objects are delivered to set_value(); before an error or
	 * cancellation they are first returned through RecoverBindings(). Completion
	 * may run on an internal worker thread.
	 * \~chinese
	 * @brief 持有已规划的命令图及其 GPU 对象的仅可移动操作状态。
	 * 每个已注册槽位恰好绑定一次，设置呈现目标，再调用 start()。成功时通过 set_value() 交还对象。出错或取消时先经 RecoverBindings() 归还对象。完成回调可能在内部工作线程上运行。
	 * \~
	 */
	template <class Receiver> class CommandGraphBindings {
	public:
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
		using operation_state_concept = std::execution::operation_state_t;
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L

	private:
		struct OperationStateContext {
			CommandGraphSubmission submission;
			Receiver receiver;
		};

		std::unique_ptr<OperationStateContext> m_context;

		static void SetValue(std::unique_ptr<OperationStateContext>&& context) noexcept {
			auto resources = context->submission.ReleaseBindings();
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
			std::execution::set_value(std::move(context->receiver), std::move(resources));
#else
			std::move(context->receiver).set_value(std::move(resources));
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
		}

		static void SetError(
		    std::unique_ptr<OperationStateContext>&& context,
		    std::exception_ptr&& error
		) noexcept {
			context->receiver.RecoverBindings(context->submission.ReleaseBindings());
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
			std::execution::set_error(std::move(context->receiver), std::move(error));
#else
			std::move(context->receiver).set_error(std::move(error));
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
		}

		static void SetStopped(std::unique_ptr<OperationStateContext>&& context) noexcept {
			context->receiver.RecoverBindings(context->submission.ReleaseBindings());
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
			std::execution::set_stopped(std::move(context->receiver));
#else
			std::move(context->receiver).set_stopped();
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
		}

	public:
		CommandGraphBindings(
		    std::shared_ptr<CommandSchedulerContext> const& scheduler_context,
		    ExecutionPlan&& plan,
		    Receiver&& receiver
		) :
		    m_context(
		        std::make_unique<OperationStateContext>(
		            CommandGraphSubmission{scheduler_context, std::move(plan)},
		            std::move(receiver)
		        )
		    ) {
		}

		CommandGraphBindings(CommandGraphBindings const&) = delete;
		CommandGraphBindings& operator=(CommandGraphBindings const&) = delete;
		CommandGraphBindings(CommandGraphBindings&&) noexcept = default;
		CommandGraphBindings& operator=(CommandGraphBindings&&) noexcept = default;
		~CommandGraphBindings() noexcept = default;

		void BindResource(std::size_t index, Resource&& resource) {
			if (!m_context) {
				throw std::logic_error("Cannot change bindings after the graph operation starts");
			}
			m_context->submission.BindResource(index, std::move(resource));
		}

		void BindView(std::size_t index, View&& view) {
			if (!m_context) {
				throw std::logic_error("Cannot change bindings after the graph operation starts");
			}
			m_context->submission.BindView(index, std::move(view));
		}

		void BindSampler(std::size_t index, Sampler&& sampler) {
			if (!m_context) {
				throw std::logic_error("Cannot change bindings after the graph operation starts");
			}
			m_context->submission.BindSampler(index, std::move(sampler));
		}

		void BindPipeline(std::size_t index, Pipeline&& pipeline) {
			if (!m_context) {
				throw std::logic_error("Cannot change bindings after the graph operation starts");
			}
			m_context->submission.BindPipeline(index, std::move(pipeline));
		}

		void BindResourceGroup(std::size_t index, PipelineResourceGroup&& resource_group) {
			if (!m_context) {
				throw std::logic_error("Cannot change bindings after the graph operation starts");
			}
			m_context->submission.BindResourceGroup(index, std::move(resource_group));
		}

		template <class... PlatformHandleArgs>
		CommandGraphBindings& SetPresentationTarget(PlatformHandleArgs&&... args) {
			if (!m_context) {
				throw std::logic_error("Cannot change presentation targets after the graph operation starts");
			}
			m_context->submission.SetPresentationTarget(std::forward<PlatformHandleArgs>(args)...);
			return *this;
		}

		/**
		 * \~english
		 * @brief Submits GPU work and queues terminal receiver delivery without blocking the caller.
		 * \~chinese
		 * @brief 提交 GPU 工作并排队交付终态结果，调用方无需等待。
		 * \~
		 */
		void start() & noexcept {
			if (!m_context) {
				return;
			}
			try {
				auto Execute = [this](StopTokenView stop_token) {
					if (stop_token.stop_requested()) {
						SetStopped(std::move(m_context));
						return;
					}
					auto token = m_context->submission.Execute(stop_token);
					if (token.IsStopped()) {
						SetStopped(std::move(m_context));
						return;
					}
					/**
					 * \~english
					 * @brief Captures the inline token without another completion-task allocation.
					 * \~chinese
					 * @brief 捕获内联令牌，无需再次分配完成任务。
					 * \~
					 */
					auto Complete = [operation = std::move(m_context), token = std::move(token)](
					                    std::stop_token pool_stop,
					                    bool poll_only = false
					                ) mutable noexcept -> bool {
						/**
						 * \~english
						 * @brief Browser delivery checks readiness before entering the native wait.
						 * \~chinese
						 * @brief 浏览器在进入原生等待前检查完成状态。
						 * \~
						 */
						if (poll_only && !token.Poll()) {
							return false;
						}
						// false means the wait observed a stop request. Anything else
						// is a terminal state whose result is safe to deliver, so a
						// bounded wait must never report false on its own.
						if (!token.Wait(pool_stop)) {
							SetStopped(std::move(operation));
							return true;
						}
						if (auto error = token.Error()) {
							SetError(std::move(operation), std::move(error));
						} else if (token.IsStopped()) {
							SetStopped(std::move(operation));
						} else {
							SetValue(std::move(operation));
						}
						return true;
					};
					static_assert(details::CompletionTask::FitsInline<decltype(Complete)>);
					details::EnqueueCompletionTask(
					    details::MakeCompletionTask(std::move(Complete))
					);
				};
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
				auto env = std::execution::get_env(m_context->receiver);
				if constexpr (requires { std::execution::get_stop_token(env); }) {
					auto stop_token = std::execution::get_stop_token(env);
					Execute(stop_token);
				} else {
					Execute({});
				}
#else
				auto env = m_context->receiver.get_env();
				if constexpr (requires { env.get_stop_token(); }) {
					auto stop_token = env.get_stop_token();
					Execute(stop_token);
				} else {
					Execute({});
				}
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
			} catch (...) {
				SetError(std::move(m_context), std::current_exception());
			}
		}
	};

	/**
	 * \~english
	 * @brief Waits for every in-flight operation to report, and stops the internal driver thread.
	 *
	 * Every receiver with work still in flight observes exactly one terminal signal, and the
	 * objects it recovers through RecoverBindings are returned. The work was already submitted,
	 * so these are real results rather than cancellations: this returns once they have been
	 * delivered. Call it while the devices, resources, and log sinks that receivers touch are
	 * still alive; draining from a later static destructor is not supported because those objects
	 * may already be gone.
	 *
	 * Call it when no other thread is submitting graphs, so it does not race with a concurrent
	 * start(). After it returns, further graph operations deliver their completion synchronously
	 * on the submitting thread. A process that never calls it abandons whatever is still queued
	 * at exit, reporting set_stopped, rather than running receiver code during static destruction.
	 * \~chinese
	 * @brief 等待全部在途操作报告结果，并停止内部驱动线程。
	 * 每个仍有工作在途的接收器恰好收到一次终态通知，并取得通过 RecoverBindings 归还的对象。工作已提交，返回前交付实际执行结果。须在接收器使用的设备、资源和日志接收器仍存活时调用，
	 * 禁止在这些对象可能已被销毁的静态析构阶段调用。
	 * 调用时其他线程不得提交命令图，以免与 start() 竞争。此函数返回后，后续命令图在提交线程同步交付完成结果。进程未调用此函数时，会在退出时丢弃仍在排队的任务并报告 set_stopped，
	 * 以避免在静态析构阶段执行接收器代码。
	 * \~
	 */
	inline void ShutdownCompletionPool() {
		details::ShutdownCompletionDriver();
	}

	template <class Receiver>
	    requires CommandGraphReceiver<std::remove_cvref_t<Receiver>>
	CommandGraphBindings<std::remove_cvref_t<Receiver>> CommandGraphBuilder::connect(
	    Receiver&& receiver
	) && {
		return CommandGraphBindings<std::remove_cvref_t<Receiver>>(
		    m_context,
		    details::CompileExecutionPlan(std::move(m_graph)),
		    std::forward<Receiver>(receiver)
		);
	}
} // namespace fyuu_rhi::execution
