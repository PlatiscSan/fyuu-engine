module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#include <vector>

#if defined(__EMSCRIPTEN__)
#include <string>
#endif // defined(__EMSCRIPTEN__)

#include <cstdint>
#include <type_traits>

#include <atomic>

#include <optional>
#include <variant>

#include <execution>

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
import :pipeline;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :storage_layout;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::details {
	struct CommandScheduler;
	struct CommandExecutionBindings;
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
		AccelerationStructureInput = 1u << 14u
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
		ColorClearValue clear; /**<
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
		float clear_depth = 1.0f;         /**<
		     * \~english
		     * Explicit depth Clear value; depth_load can select the texture default instead.
		     * \~chinese
		     * 显式深度 Clear 值。depth_load 可选择纹理的默认值。
		     * \~
		     */
		std::uint32_t clear_stencil = 0u; /**<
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
	 * range identified by slot. Data and offset are four-byte aligned
	 * so every backend observes the same write granularity.
	 * \~chinese
	 * 更新当前绑定的图形或计算管线中一个反射的管线常量范围。偏移相对于 slot 指定的范围起点。数据和偏移按四字节对齐，以保证每个后端的写入粒度相同。
	 * \~
	 */
	struct SetPipelineConstants {
		std::uint32_t slot = 0u;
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
	 * Writes host data into a bound host-visible buffer. Vulkan stages the data
	 * and records a GPU copy. Other backends use D3D12 Map, OpenGL
	 * glNamedBufferSubData or WebGPU MapAsync during replay. Used as
	 * the write half of a CPU->GPU upload paired with a CopyBuffer/CopyBufferToTexture.
	 * \~chinese
	 * 将主机数据写入已绑定的主机可见缓冲区。Vulkan 暂存数据并录制 GPU 复制命令。其他后端在回放时使用
	 * D3D12 Map、OpenGL glNamedBufferSubData 或 WebGPU MapAsync。与 CopyBuffer 或 CopyBufferToTexture 配合，将数据从 CPU 上传到 GPU。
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
	enum class PresentationMode : std::uint8_t { Windowed, FullScreenWindowed, FullScreen };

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
	 * Supply the vertex buffer slot for a BLAS. A TLAS uses its own packed instances.
	 * \~chinese
	 * 构建 BLAS 时指定顶点缓冲区槽位。TLAS 使用自身持有的已打包实例。
	 * \~
	 */
	struct BuildAccelerationStructure {
		std::size_t destination;
		std::optional<std::size_t> input;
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
} // namespace fyuu_rhi::execution

export namespace fyuu_rhi::execution {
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

	/** @brief An active CRTC on a primary DRM device opened by the host. */
	struct DrmPlatformHandle {
		/** @brief DRM master descriptor borrowed through submission. The host retains master permissions while presenting. */
		int master_fd = -1;
		std::uint32_t crtc_id = 0;

		bool operator==(DrmPlatformHandle const&) const = default;
	};

	using PlatformHandle =
	    std::variant<X11PlatformHandle, WaylandPlatformHandle, DrmPlatformHandle>;
#elif defined(__APPLE__)
	using PlatformHandle = CA::MetalLayer*;
#endif // defined(_WIN32)

	class CommandScheduler;
	class CommandGraphBuilder;
	template <class Receiver> class CommandGraphOperation;

} // namespace fyuu_rhi::execution

namespace fyuu_rhi::execution::details {
#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/**
	 * \brief Owns the native handles bound to one command graph.
	 * \note Every registration appends a real object; missing slots do not exist.
	 */
	class CommandExecutionBindings {
		plastic::FastPimpl<
		    fyuu_rhi::details::CommandExecutionBindings,
		    fyuu_rhi::details::s_command_execution_bindings_storage_size,
		    fyuu_rhi::details::s_command_execution_bindings_storage_alignment>
		    m_impl;

	public:
		CommandExecutionBindings() noexcept;
		explicit CommandExecutionBindings(CommandScheduler const& scheduler) noexcept;
		CommandExecutionBindings(CommandExecutionBindings const& other);
		CommandExecutionBindings& operator=(CommandExecutionBindings const&) = delete;
		CommandExecutionBindings(CommandExecutionBindings&&) noexcept;
		CommandExecutionBindings& operator=(CommandExecutionBindings&&) noexcept;
		~CommandExecutionBindings() noexcept;

		void Bind(std::size_t index, Resource const& resource);
		void Bind(std::size_t index, View const& view);
		void Bind(std::size_t index, Pipeline const& pipeline);
		void Bind(std::size_t index, ResourceGroup const& group);
		std::size_t AddPresentationTarget(PlatformHandle&& target);

		[[nodiscard]] std::size_t ResourceCount() const noexcept;
		[[nodiscard]] std::size_t ViewCount() const noexcept;
		[[nodiscard]] std::size_t PipelineCount() const noexcept;
		[[nodiscard]] std::size_t ResourceGroupCount() const noexcept;
		[[nodiscard]] std::size_t PresentationTargetCount() const noexcept;

		/** @brief Visits the active backend's native execution bindings. */
		template <class Visitor> decltype(auto) VisitNative(Visitor&& Visit) const {
			return [](auto const& impl, auto&& Invoke) -> decltype(auto) {
				return std::visit(std::forward<Visitor>(Invoke), std::as_const(impl->native));
			}(m_impl, std::forward<Visitor>(Visit));
		}
	};

#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
	/**
	 * \brief User-authored graph node before validation, batching, and barrier planning.
	 */
	struct ExecutionNode {
		std::size_t id;
		QueueType queue = QueueType::Graphics;
		std::vector<std::size_t> dependencies;
		std::vector<ResourceAccess> accesses;
		std::vector<CommandRecord> commands;
	};

#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/**
	 * \brief Editable command graph with all resource objects bound during construction.
	 */
	struct ExecutionGraph {
		details::CommandExecutionBindings bindings;
		std::vector<ExecutionNode> nodes;
	};

#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
	struct ExecutionBarrier {
		std::size_t resource;
		std::size_t source_node;
		std::size_t destination_node;
		std::size_t source_batch;
		std::size_t destination_batch;
		AccessMode source_mode;
		AccessMode destination_mode;
		ResourceUsage source_usage;
		ResourceUsage destination_usage;
		ResourceRange range;
	};

	struct ExecutionBoundaryAccess {
		std::size_t node;
		std::size_t batch;
		AccessMode mode;
		ResourceUsage usage;
		ResourceRange range;
	};

	struct ExecutionBatch {
		QueueType queue;
		std::vector<ExecutionNode> nodes;
		std::vector<std::size_t> dependencies;
		std::vector<ExecutionBarrier> release_barriers;
		std::vector<ExecutionBarrier> barriers;
	};

#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/**
	 * \brief Validated, topologically sorted and batched graph consumed by a backend.
	 */
	class ExecutionPlan {
		CommandExecutionBindings m_bindings;
		std::vector<ExecutionBatch> m_batches;
		std::vector<std::vector<ExecutionBoundaryAccess>> m_first_accesses;
		std::vector<std::vector<ExecutionBoundaryAccess>> m_last_accesses;

	public:
		ExecutionPlan() noexcept;
		ExecutionPlan(
		    CommandExecutionBindings const& bindings,
		    std::vector<ExecutionBatch>&& batches,
		    std::vector<std::vector<ExecutionBoundaryAccess>>&& first_accesses,
		    std::vector<std::vector<ExecutionBoundaryAccess>>&& last_accesses
		);
		ExecutionPlan(ExecutionPlan&&) noexcept;
		ExecutionPlan& operator=(ExecutionPlan&&) noexcept;
		~ExecutionPlan() noexcept;

		template <class Visitor> decltype(auto) VisitNative(Visitor&& Visit) const {
			return m_bindings.VisitNative([&](auto const& bindings) -> decltype(auto) {
				return std::forward<Visitor>(Visit)(
				    bindings,
				    std::span<ExecutionBatch const>{m_batches}
				);
			});
		}
	};

	/**
	 * \brief Validates and batches a graph without consuming its nodes or bindings.
	 */
	ExecutionPlan CompileExecutionPlan(ExecutionGraph const& graph);
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
} // namespace fyuu_rhi::execution::details

#if !defined(FYUU_RHI_MEASURE_STORAGE)
export namespace fyuu_rhi::execution {
	/// @brief Selects the resource slot whose buffer contents are returned on success.
	struct ReadbackOutput {
		std::size_t slot;
	};

	/// @brief Owns the bytes collected from a completed readback buffer.
	struct ReadbackResult {
		std::vector<std::byte> bytes;
	};

	/// @brief Queries the output requested by the receiver environment.
	struct GetCompletionOutput {
		template <class Env>
		    requires(
		        !requires(Env const& env, GetCompletionOutput const& query) { env.query(query); } ||
		        requires(Env const& env, GetCompletionOutput const& query) {
			        { env.query(query) } noexcept -> std::same_as<ReadbackOutput>;
		        }
		    )
		[[nodiscard]] auto operator()(Env const& env) const noexcept {
			if constexpr (requires { env.query(*this); }) {

				return env.query(*this);
			} else {
				return std::monostate{};
			}
		}
	};
} // namespace fyuu_rhi::execution

namespace fyuu_rhi::execution::details {
	template <class Receiver> decltype(auto) ReceiverEnvironment(Receiver const& receiver) {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		return std::execution::get_env(receiver);
#else
		return receiver.get_env();
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
	}

	template <class Receiver>
	using ReceiverOutput =
	    decltype(GetCompletionOutput{}(ReceiverEnvironment(std::declval<Receiver const&>())));

	/**
	 * @brief Base interface for operations completed by a backend poller.
	 * @note The poller must detach the operation pointer before completion when a callback
	 * may destroy the operation state.
	 */
	class IOperation {
	protected:
		IOperation() noexcept = default;

	public:
		virtual ~IOperation() noexcept = default;
		IOperation(IOperation const&) = delete;
		IOperation& operator=(IOperation const&) = delete;
		IOperation(IOperation&&) = delete;
		IOperation& operator=(IOperation&&) = delete;

		/** @brief Checks cancellation immediately before backend submission. */
		[[nodiscard]] virtual bool StopRequested() = 0;
		virtual void SetValue() noexcept = 0;
		virtual void SetValue(std::vector<std::byte>&& bytes) noexcept = 0;
		virtual void SetError(std::exception_ptr error) noexcept = 0;
		virtual void SetStopped() noexcept = 0;
	};

	/** @brief Borrows the operation and its members until receiver notification. */
	void EnqueueOperation(
	    IOperation* op,
	    CommandScheduler const& scheduler,
	    ExecutionPlan const& plan,
	    std::optional<ReadbackOutput> const& output
	);

} // namespace fyuu_rhi::execution::details

export namespace fyuu_rhi::execution {
	/**
	 * \~english
	 * @brief Copyable entry point for building and submitting command graphs.
	 *
	 * Each copy refers to the same execution resources. A graph retains its own
	 * scheduler value through completion.
	 * \~chinese
	 * @brief 构建和提交命令图的可复制入口。
	 * 各副本使用相同的执行资源。命令图持有自己的调度器副本，直至执行结束。
	 * \~
	 */
	class CommandScheduler {
	private:
		plastic::FastPimpl<
		    fyuu_rhi::details::CommandScheduler,
		    fyuu_rhi::details::s_command_scheduler_storage_size,
		    fyuu_rhi::details::s_command_scheduler_storage_alignment>
		    m_impl;

	public:
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		using scheduler_concept = std::execution::scheduler_tag;

		/** @brief Reports the forward progress guarantee shared by all RHI backends. */
		[[nodiscard]] constexpr std::execution::forward_progress_guarantee query(
		    std::execution::get_forward_progress_guarantee_t
		) const noexcept {
			return std::execution::forward_progress_guarantee::weakly_parallel;
		}
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L

		class SubmitPassKey {
			friend details::CommandExecutionBindings::CommandExecutionBindings(
			    CommandScheduler const&
			) noexcept;
			friend void details::EnqueueOperation(
			    details::IOperation*,
			    CommandScheduler const&,
			    details::ExecutionPlan const&,
			    std::optional<ReadbackOutput> const&
			);
			SubmitPassKey() noexcept = default;
			SubmitPassKey(SubmitPassKey const&) = delete;
		};

		/** @brief Visits the native scheduler when binding or submitting a graph. */
		template <class Visitor>
		decltype(auto) VisitNative(SubmitPassKey const&, Visitor&& Visit) const {
			if (!m_impl) {
				throw std::logic_error("Cannot submit with an empty command scheduler");
			}
			return [](auto const& impl, auto&& Invoke) -> decltype(auto) {
				return std::visit(std::forward<Visitor>(Invoke), std::as_const(impl->native));
			}(m_impl, std::forward<Visitor>(Visit));
		}

		CommandScheduler() noexcept;
		explicit CommandScheduler(fyuu_rhi::details::CommandScheduler&& impl) noexcept;
		CommandScheduler(CommandScheduler const& other) noexcept;
		CommandScheduler& operator=(CommandScheduler const& other) noexcept;
		CommandScheduler(CommandScheduler&& other) noexcept;
		CommandScheduler& operator=(CommandScheduler&& other) noexcept;
		~CommandScheduler() noexcept;

		/** @brief Compares the execution resources associated with two schedulers. */
		[[nodiscard]] bool operator==(CommandScheduler const& other) const noexcept;

#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		/** @brief Successful graph completions run on this scheduler's execution resource. */
		[[nodiscard]] CommandScheduler query(
		    std::execution::get_completion_scheduler_t<std::execution::set_value_t>
		) const noexcept {
			return *this;
		}
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L

		/**
		 * \~english
		 * Starts a fresh graph without reserving queues or creating GPU sync objects.
		 * \~chinese
		 * 开始构建新命令图，无需预留队列或创建 GPU 同步对象。
		 * \~
		 */
		CommandGraphBuilder schedule() const noexcept;
	};

	template <class Receiver>
	concept CommandGraphReceiver =
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
	    std::execution::receiver<Receiver> &&
	    requires(Receiver&& receiver, std::exception_ptr error) {
		    {
			    std::execution::set_error(std::move(receiver), std::move(error))
		    } noexcept -> std::same_as<void>;
		    { std::execution::set_stopped(std::move(receiver)) } noexcept -> std::same_as<void>;
	    } &&
	    (std::same_as<details::ReceiverOutput<Receiver>, ReadbackOutput> ?
		     requires(Receiver&& receiver, ReadbackResult result) {
		         {
			         std::execution::set_value(std::move(receiver), std::move(result))
		         } noexcept -> std::same_as<void>;
	         } :
		     requires(Receiver&& receiver) {
		         { std::execution::set_value(std::move(receiver)) } noexcept -> std::same_as<void>;
	         });
#else
	    std::move_constructible<Receiver> && std::is_nothrow_move_constructible_v<Receiver> &&
	    requires(
	        Receiver const& receiver,
	        Receiver&& completed_receiver,
	        std::exception_ptr error
	    ) {
		    receiver.get_env();
		    {
			    std::move(completed_receiver).set_error(std::move(error))
		    } noexcept -> std::same_as<void>;
		    { std::move(completed_receiver).set_stopped() } noexcept -> std::same_as<void>;
	    } &&
	    (std::same_as<details::ReceiverOutput<Receiver>, ReadbackOutput> ?
		     requires(Receiver&& receiver, ReadbackResult result) {
		         {
			         std::move(receiver).set_value(std::move(result))
		         } noexcept -> std::same_as<void>;
	         } :
		     requires(Receiver&& receiver) {
		         { std::move(receiver).set_value() } noexcept -> std::same_as<void>;
	         });
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L

	/**
	 * \~english
	 * @brief Builds a reusable, dependency-ordered command graph with its resource objects.
	 *
	 * Register resources, views, pipelines, and resource groups by reference while recording.
	 * Registration retains their native handles and returns the slot used by commands and accesses.
	 * Each connect() creates an independent operation state from the current graph.
	 * \~chinese
	 * @brief 构建可复用、按依赖排序并直接绑定资源对象的命令图。
	 * 录制期间通过常量引用注册资源、视图、管线和资源组。注册会保留其原生句柄并返回供命令和访问使用的槽位。
	 * 每次调用 connect() 都根据当前命令图创建独立的操作状态。
	 * \~
	 */
	class CommandGraphBuilder {
	public:
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		using sender_concept = std::execution::sender_tag;

		/** @brief Derives the success signature from the receiver environment. */
		template <class Self, class Env>
		    requires requires(Env const& env) { GetCompletionOutput{}(env); }
		static consteval auto get_completion_signatures() noexcept {
			using Output = decltype(GetCompletionOutput{}(std::declval<Env const&>()));
			using Value = std::conditional_t<
			    std::same_as<Output, ReadbackOutput>,
			    std::execution::set_value_t(ReadbackResult),
			    std::execution::set_value_t()>;
			return std::execution::completion_signatures<
			    Value,
			    std::execution::set_error_t(std::exception_ptr),
			    std::execution::set_stopped_t()>{};
		}

		/** @brief Exposes the originating scheduler as the graph's query environment. */
		[[nodiscard]] CommandScheduler get_env() const noexcept {
			return m_scheduler;
		}
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
	private:
		/** @brief Only schedule() can create a builder attached to a scheduler. */
		class SchedulePassKey {
			friend CommandGraphBuilder CommandScheduler::schedule() const noexcept;

			SchedulePassKey() noexcept = default;
			SchedulePassKey(SchedulePassKey const&) = delete;
		};

		CommandScheduler m_scheduler;
		details::ExecutionGraph m_graph;

		details::ExecutionNode& GetNode(std::size_t id);

	public:
		CommandGraphBuilder(SchedulePassKey const&, CommandScheduler const& scheduler) noexcept :
		    m_scheduler(scheduler), m_graph{details::CommandExecutionBindings{scheduler}, {}} {
		}

		class Node;

		[[nodiscard]] Node CreateNode(
		    QueueType queue = QueueType::Graphics,
		    std::optional<Node> const& dependency = std::nullopt
		);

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
			Node& DependsOn(Node const& dependency);

			/**
			 * \~english
			 * Declares a resource range accessed by this node.
			 * \~chinese
			 * 声明节点访问的资源范围。
			 * \~
			 */
			Node& Access(ResourceAccess const& access);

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

		/** @brief Binds a real resource and returns its resource slot. */
		[[nodiscard]] std::size_t RegisterResource(Resource const& resource);
		/** @brief Binds a real view and returns its view slot. */
		[[nodiscard]] std::size_t RegisterView(View const& view);
		/** @brief Binds a real pipeline and returns its pipeline slot. */
		[[nodiscard]] std::size_t RegisterPipeline(Pipeline const& pipeline);
		/** @brief Binds a real resource group and returns its resource-group slot. */
		[[nodiscard]] std::size_t RegisterResourceGroup(ResourceGroup const& resource_group);

		template <class... PlatformHandleArgs>
		CommandGraphBuilder& SetPresentationTarget(PlatformHandleArgs&&... args) {
			m_graph.bindings.AddPresentationTarget(
			    PlatformHandle(std::forward<PlatformHandleArgs>(args)...)
			);
			return *this;
		}

		template <class Receiver>
		    requires CommandGraphReceiver<std::remove_cvref_t<Receiver>> &&
		    std::constructible_from<std::remove_cvref_t<Receiver>, Receiver>
		CommandGraphOperation<std::remove_cvref_t<Receiver>> connect(Receiver&& receiver) const;
	};

#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
	static_assert(std::execution::scheduler<CommandScheduler>);
	static_assert(requires(CommandGraphBuilder const& graph) {
		{
			std::execution::get_completion_scheduler<std::execution::set_value_t>(
			    std::execution::get_env(graph)
			)
		} noexcept -> std::same_as<CommandScheduler>;
	});
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L

	/**
	 * \~english
	 * @brief Non-copyable, immovable operation state for executing a planned command graph.
	 *
	 * The resources were registered while building the graph, so start() is the only
	 * required call. Each registration retained the native handle, allowing the caller
	 * to reuse or destroy the input object immediately afterward.
	 * @note Once started, keep this object alive until the receiver enters set_value(),
	 * set_error(), or set_stopped(). The receiver may destroy it during that call.
	 * \~chinese
	 * @brief 执行已规划命令图的异步操作状态，不可复制或移动。
	 * 资源已在构建命令图时注册，因此只需调用 start()。注册会保留原生句柄，
	 * 调用方随后即可复用或销毁传入的对象。
	 * @note 启动后，操作状态必须存活到接收器开始执行 set_value()、set_error() 或
	 * set_stopped()。接收器可以在该调用中销毁操作状态。
	 * \~
	 */
	template <class Receiver> class CommandGraphOperation : public details::IOperation {
	public:
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		using operation_state_concept = std::execution::operation_state_tag;
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L

	private:
		struct EmptyReceiver {};

#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		static constexpr bool s_inlined =
		    std::execution::inlinable_receiver<Receiver, CommandGraphOperation>;
#else
		static constexpr bool s_inlined = false;
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		using ReceiverStorage = std::conditional_t<s_inlined, EmptyReceiver, Receiver>;

#if defined(_MSC_VER)
		[[msvc::no_unique_address]]
#else
		[[no_unique_address]]
#endif
		ReceiverStorage m_receiver;
		std::atomic_bool m_started = false;
		CommandScheduler m_scheduler;
		details::ExecutionPlan m_plan;

		template <class ReceiverArg>
		static ReceiverStorage MakeReceiverStorage(ReceiverArg&& receiver) {
			if constexpr (s_inlined) {
				static_cast<void>(Receiver(std::forward<ReceiverArg>(receiver)));
				return {};
			} else {
				return Receiver(std::forward<ReceiverArg>(receiver));
			}
		}

		template <class NativeReceiver>
		static auto GetReceiverStopToken(NativeReceiver const& receiver) {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
			return std::get_stop_token(std::execution::get_env(receiver));
#else
			auto&& env = receiver.get_env();
			if constexpr (requires { env.get_stop_token(); }) {
				return env.get_stop_token();
			} else {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
				return std::never_stop_token{};
#else
				return std::stop_token{};
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202406L
			}
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		}

		[[nodiscard]] bool StopRequested() override {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
			if constexpr (s_inlined) {
				return GetReceiverStopToken(Receiver::make_receiver_for(this)).stop_requested();
			} else {
				return GetReceiverStopToken(m_receiver).stop_requested();
			}
#else
			return GetReceiverStopToken(m_receiver).stop_requested();
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		}

	public:
		template <class ReceiverArg>
		    requires std::constructible_from<Receiver, ReceiverArg>
		CommandGraphOperation(
		    CommandScheduler const& scheduler,
		    details::ExecutionPlan&& plan,
		    ReceiverArg&& receiver
		) :
		    m_receiver(MakeReceiverStorage(std::forward<ReceiverArg>(receiver))),
		    m_scheduler(scheduler), m_plan(std::move(plan)) {
		}

		CommandGraphOperation(CommandGraphOperation const&) = delete;
		CommandGraphOperation& operator=(CommandGraphOperation const&) = delete;
		CommandGraphOperation(CommandGraphOperation&&) = delete;
		CommandGraphOperation& operator=(CommandGraphOperation&&) = delete;
		~CommandGraphOperation() noexcept = default;

		void SetValue() noexcept override {
			if constexpr (std::same_as<details::ReceiverOutput<Receiver>, ReadbackOutput>) {
				std::terminate();
			} else {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
				if constexpr (s_inlined) {
					std::execution::set_value(Receiver::make_receiver_for(this));
				} else {
					std::execution::set_value(std::move(m_receiver));
				}
#else
				std::move(m_receiver).set_value();
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
			}
		}

		void SetValue(std::vector<std::byte>&& bytes) noexcept override {
			if constexpr (std::same_as<details::ReceiverOutput<Receiver>, ReadbackOutput>) {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
				if constexpr (s_inlined) {
					std::execution::set_value(
					    Receiver::make_receiver_for(this),
					    ReadbackResult{std::move(bytes)}
					);
				} else {
					std::execution::set_value(
					    std::move(m_receiver),
					    ReadbackResult{std::move(bytes)}
					);
				}
#else
				std::move(m_receiver).set_value(ReadbackResult{std::move(bytes)});
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
			} else {
				std::terminate();
			}
		}

		void SetError(std::exception_ptr error) noexcept override {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
			if constexpr (s_inlined) {
				std::execution::set_error(Receiver::make_receiver_for(this), std::move(error));
			} else {
				std::execution::set_error(std::move(m_receiver), std::move(error));
			}
#else
			std::move(m_receiver).set_error(std::move(error));
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		}

		void SetStopped() noexcept override {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
			if constexpr (s_inlined) {
				std::execution::set_stopped(Receiver::make_receiver_for(this));
			} else {
				std::execution::set_stopped(std::move(m_receiver));
			}
#else
			std::move(m_receiver).set_stopped();
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		}

		/**
		 * \~english
		 * @brief Starts asynchronous execution of the prepared command graph.
		 * @pre Call start() at most once for this operation.
		 * @note Completion must be reported asynchronously through the receiver.
		 * \~chinese
		 * @brief 启动已准备命令图的异步执行。
		 * @pre 同一操作最多调用一次 start()。
		 * @note 完成结果必须通过接收器异步回报。
		 * \~
		 */
		void start() & noexcept {
			if (m_started.exchange(true, std::memory_order_relaxed)) {
				return;
			}

			try {
				std::optional<ReadbackOutput> output;
				if constexpr (std::same_as<details::ReceiverOutput<Receiver>, ReadbackOutput>) {
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
					if constexpr (s_inlined) {
						output = GetCompletionOutput{}(
						    details::ReceiverEnvironment(Receiver::make_receiver_for(this))
						);
					} else
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
					{
						output = GetCompletionOutput{}(details::ReceiverEnvironment(m_receiver));
					}
				}
				details::EnqueueOperation(this, m_scheduler, m_plan, output);
			} catch (...) {
				SetError(std::current_exception());
			}
		}
	};

	template <class Receiver>
	    requires CommandGraphReceiver<std::remove_cvref_t<Receiver>> &&
	    std::constructible_from<std::remove_cvref_t<Receiver>, Receiver>
	CommandGraphOperation<std::remove_cvref_t<Receiver>> CommandGraphBuilder::connect(
	    Receiver&& receiver
	) const {
		using Operation = CommandGraphOperation<std::remove_cvref_t<Receiver>>;
#if defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		static_assert(std::execution::operation_state<Operation>);
#endif // defined(__cpp_lib_senders) && __cpp_lib_senders >= 202506L
		return Operation{
		    m_scheduler,
		    details::CompileExecutionPlan(m_graph),
		    std::forward<Receiver>(receiver)
		};
	}
} // namespace fyuu_rhi::execution
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
