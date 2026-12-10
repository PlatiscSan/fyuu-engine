/** @file renderer.cppm
 * \~english
 * @brief Renderer devices, window and offscreen outputs, and asynchronous frame completion.
 * \~chinese
 * @brief 渲染设备、窗口和离屏输出，以及异步帧完成接口。
 * \~
 */
module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <utility>

#include <functional>

#include <cstdint>

#include <atomic>

#include <optional>
#include <variant>

#include <span>

#include <coroutine>
#endif
#include <boost/intrusive_ptr.hpp>
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/unique_resource.hpp>
export module fyuu_engine:renderer;
import :render_types;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_rhi;

namespace fyuu_engine::rendering {
	struct OutputPage;
	struct Completion;
	class GeometryCache;
} // namespace fyuu_engine::rendering

export namespace fyuu_engine {
	using RendererID = std::size_t;
	class World;
	class Runtime;

	class RenderOutputDeleter;
	class RenderOperation;

	/**
	 * \~english
	 * @brief Reports whether this engine build includes the requested rendering backend.
	 * @param backend Backend to check. Unknown tests for any included backend.
	 * @return Whether the requested backend is included in the build.
	 * @note This query acquires no renderer or device resources.
	 * \~chinese
	 * @brief 查询本引擎构建是否包含指定渲染后端。
	 * @param backend 要查询的后端。Unknown 检查是否包含任一后端。
	 * @return 本构建是否包含所请求的后端。
	 * @note 查询不获取渲染器或设备资源。
	 * \~
	 */
	[[nodiscard]] bool IsRenderBackendBuiltIn(RenderBackend backend) noexcept;

	/**
	 * \~english
	 * @brief Boost.Scope owner of a numeric output ID; get() supplies RenderView::output_id.
	 * \~chinese
	 * @brief 由 Boost.Scope 管理的数值输出 ID。用 get() 提供 RenderView::output_id。
	 * \~
	 */
	using RenderOutput = boost::scope::unique_resource<std::uint64_t, RenderOutputDeleter>;

#if defined(__linux__)
	using X11PlatformHandle = fyuu_rhi::execution::X11PlatformHandle;
	using WaylandPlatformHandle = fyuu_rhi::execution::WaylandPlatformHandle;
#endif
	using PlatformHandle = fyuu_rhi::execution::PlatformHandle;

	/**
	 * \~english
	 * @brief Fixed-size output configuration; window omission selects offscreen rendering.
	 * \~chinese
	 * @brief 固定尺寸的输出配置。省略 window 时使用离屏渲染。
	 * \~
	 */
	struct RenderOutputDescriptor {
		std::uint32_t width = 1;
		std::uint32_t height = 1;
		ResourceFlagBits color_format = ResourceFlagBits::R8G8B8A8Unorm;
		std::optional<PlatformHandle> window; /**<
		 * \~english
		 * Native window borrowed through retirement of its in-flight frames.
		 * \~chinese
		 * 借用的原生窗口，须保留至其在途帧全部回收。
		 * \~
		 */
		std::uint32_t frames_in_flight = 2; /**<
		 * \~english
		 * Per-output frame capacity in the range [1, 8].
		 * \~chinese
		 * 每项输出的帧容量，范围为 [1, 8]。
		 * \~
		 */
		bool vertical_sync = true;
		ColorClearValue clear{0, 0, 0, 1};
	};
	/**
	 * \~english
	 * @brief Maps one World camera to a viewport of a Renderer-owned output.
	 * \~chinese
	 * @brief 将一个 World 相机映射到 Renderer 所持输出的一个视口。
	 * \~
	 */
	struct RenderView {
		std::uint64_t camera_id; /**<
		 * \~english
		 * ID of a camera placed in the World passed to Render().
		 * \~chinese
		 * 传给 Render() 的 World 中某个已放置相机的 ID。
		 * \~
		 */
		std::uint64_t output_id; /**<
		 * \~english
		 * ID from the RenderOutput returned by this Renderer.
		 * \~chinese
		 * 此 Renderer 返回的 RenderOutput 的 ID。
		 * \~
		 */
		Viewport viewport; /**<
		 * \~english
		 * Viewport within the target output in pixels.
		 * \~chinese
		 * 目标输出内以像素表示的视口。
		 * \~
		 */
		/**
		 * \~english
		 * @brief Optional tightly packed RGBA8 output snapshot written before render completion.
		 * @note Storage must remain valid and exclusively writable until completion. Reads the entire final output.
		 * Only R8G8B8A8Unorm and R8G8B8A8Srgb outputs are supported; size must equal width * height * 4.
		 * \~chinese
		 * @brief 渲染完成前写入的可选紧密排列 RGBA8 输出快照。
		 * @note 存储须在完成前保持有效，并供渲染器独占写入。快照覆盖整个最终输出。支持 R8G8B8A8Unorm 和 R8G8B8A8Srgb，大小须等于 width * height * 4。
		 * \~
		 */
		std::span<std::byte> readback;
	};
	/**
	 * \~english
	 * @brief Counts the active views and distinct outputs submitted by one completed Render call.
	 * \~chinese
	 * @brief 统计一次已完成 Render 调用提交的活动视图和不同输出的数量。
	 * \~
	 */
	struct RenderResult {
		std::size_t rendered_views = 0;
		std::size_t rendered_outputs = 0;
	};
	/**
	 * \~english
	 * @brief Parameterless physical-device ranking strategies.
	 * \~chinese
	 * @brief 无需参数的物理设备排序策略。
	 * \~
	 */
	enum class DeviceSelectionPolicy {
		PreferPerformance,   /**<
		 * \~english
		 * Prefer device type, then dedicated memory.
		 * \~chinese
		 * 优先设备类型，其次专用显存。
		 * \~
		 */
		PreferIntegrated,    /**<
		 * \~english
		 * Prefer integrated GPUs, then performance.
		 * \~chinese
		 * 优先集成 GPU，其次性能。
		 * \~
		 */
		MostDedicatedMemory, /**<
		 * \~english
		 * Prefer the largest reported dedicated memory, then device type.
		 * \~chinese
		 * 优先报告的最大专用显存，其次设备类型。
		 * \~
		 */
		MostFeatures         /**<
		 * \~english
		 * Prefer the most optional shader capabilities, then performance.
		 * \~chinese
		 * 优先可选着色器能力最多的设备，其次性能。
		 * \~
		 */
	};
	/**
	 * \~english
	 * @brief Prefers an adapter reporting the given vendor, then the performance ranking.
	 * @note Falls back to the performance ranking when no adapter reports the vendor.
	 * \~chinese
	 * @brief 优先选择报告指定厂商的适配器，再按性能排序。
	 * @note 没有适配器报告该厂商时，按性能排序。
	 * \~
	 */
	struct VendorPreference {
		/**
		 * \~english
		 * @brief Vendor identifier compared with PhysicalDeviceInfo::vendor_id.
		 * \~chinese
		 * @brief 与 PhysicalDeviceInfo::vendor_id 比较的厂商标识。
		 * \~
		 */
		std::uint32_t vendor_id;
	};
	/**
	 * \~english
	 * @brief Selects the fastest adapter reporting every required capability.
	 * \~chinese
	 * @brief 选择报告全部所需能力且性能最高的适配器。
	 * \~
	 */
	struct CapabilityRequirement {
		/**
		 * \~english
		 * @brief Every enabled capability must be reported.
		 * \~chinese
		 * @brief 选中的能力都须由适配器报告。
		 * \~
		 */
		PhysicalDeviceCapabilities required;
	};
	/**
	 * \~english
	 * @brief Physical-device selection: one parameterless policy or one parameterized strategy.
	 * \~chinese
	 * @brief 物理设备选择策略，可以是无需参数的策略或带参数的策略。
	 * \~
	 */
	using DeviceSelection =
	    std::variant<DeviceSelectionPolicy, VendorPreference, CapabilityRequirement>;

	/**
	 * \~english
	 * @brief Owns an independent renderer device, shared GPU geometry cache and scheduler pool.
	 * @note Finish direct calls before destruction or moving; output guards remain valid across moves.
	 * Destruction drains submitted frames before releasing the device.
	 * Serialize renderer lifecycle with process initialization and shutdown.
	 * \~chinese
	 * @brief 持有独立渲染设备、共享的 GPU 几何缓存和调度器池。
	 * @note 析构或移动前结束所有直接调用，输出守卫在移动后仍有效。析构会先等待已提交的帧，再释放设备。渲染器的生命周期操作须与进程初始化和关闭串行。
	 * \~
	 */
	class Renderer {
	private:
		RenderBackend m_backend;
		/**
		 * \~english
		 * @brief Owns device resources and queued submissions at a stable address across Renderer moves.
		 * \~chinese
		 * @brief 移动 Renderer 时，设备资源和排队提交的存储地址保持稳定。
		 * \~
		 */
		std::shared_ptr<rendering::GeometryCache> m_geometry;
		/**
		 * \~english
		 * @brief Stable scheduler slots are allocated in pages and reclaimed after all borrowers stop.
		 * \~chinese
		 * @brief 调度器槽位分配在地址稳定的页中，所有借用方停止后才能回收。
		 * \~
		 */
		struct SchedulerPage;
		static_assert(std::atomic<SchedulerPage*>::is_always_lock_free);
		std::atomic<SchedulerPage*> m_schedulers{nullptr};
		std::atomic<rendering::OutputPage*> m_outputs{nullptr};
		/**
		 * \~english
		 * @brief Closes output admission, drains active leases and releases all published output pages.
		 * \~chinese
		 * @brief 关闭输出登记，等待活动租约结束，并释放已发布的输出页。
		 * \~
		 */
		void RetireOutputs() noexcept;

		/**
		 * \~english
		 * @brief Claims a ready slot with CAS or creates a scheduler when none is available.
		 * \~chinese
		 * @brief 用比较交换占用一个就绪槽位。无可用槽位时创建调度器。
		 * \~
		 */
		fyuu_rhi::execution::CommandScheduler TakeScheduler();

		/**
		 * \~english
		 * @brief Returns a scheduler to the pool; page-allocation failures are logged and discard the local scheduler.
		 * \~chinese
		 * @brief 将调度器归还到池。分配页失败时记录日志并丢弃本地调度器。
		 * \~
		 */
		void ReturnScheduler(fyuu_rhi::execution::CommandScheduler&& scheduler) noexcept;

		/**
		 * \~english
		 * @brief Borrows an idle scheduler or creates one, then attempts to cache it on every exit.
		 * @note The pool uses lock-free slot claims in stable pages. Submitted RHI operations retain their own
		 * scheduler state; this scope does not wait for GPU completion. Do not retain the borrowed reference.
		 * Stop all borrowers before destroying this renderer.
		 * Failed page allocation discards the local scheduler without replacing the callback result or exception.
		 * \~chinese
		 * @brief 借用空闲调度器或创建一个，并在离开作用域时尝试缓存。
		 * @note 调度器池通过对稳定页中的槽位执行无锁认领来分配调度器。已提交的 RHI 操作自行保留调度器状态，此作用域无需等待 GPU 完成。借用引用仅在回调期间有效，析构前须停止所有借用。
		 * 分配页失败时丢弃本地调度器，保留回调结果或异常。
		 * \~
		 */
		template <class Callable> auto WithScheduler(Callable const& Function) {
			auto scheduler = TakeScheduler();
			boost::scope::scope_exit Return{[&]() noexcept {
				ReturnScheduler(std::move(scheduler));
			}};
			return std::invoke(Function, scheduler);
		}

	public:
		/**
		 * \~english
		 * @brief Adopts a prepared device; create renderers through Runtime::CreateRenderer.
		 * \~chinese
		 * @brief 接管已准备的设备。通过 Runtime::CreateRenderer 创建渲染器。
		 * \~
		 */
		Renderer(RenderBackend backend, std::shared_ptr<rendering::GeometryCache> const& geometry);
		Renderer(Renderer const&) = delete;
		Renderer& operator=(Renderer const&) = delete;
		/**
		 * \~english
		 * @brief Transfers device ownership and cached schedulers, leaving the source empty.
		 * \~chinese
		 * @brief 转移设备所有权和缓存的调度器，使源对象为空。
		 * \~
		 */
		Renderer(Renderer&& other) noexcept;
		/**
		 * \~english
		 * @brief Retires previous resources and transfers device ownership and cached schedulers.
		 * \~chinese
		 * @brief 回收原有资源，并接管设备所有权和缓存的调度器。
		 * \~
		 */
		Renderer& operator=(Renderer&& other) noexcept;
		/**
		 * \~english
		 * @brief Releases cached schedulers before the logical and physical devices.
		 * \~chinese
		 * @brief 先释放缓存的调度器，再释放逻辑设备和物理设备。
		 * \~
		 */
		~Renderer() noexcept;
		/**
		 * \~english
		 * @brief Returns the selected backend; an empty moved-from object throws std::logic_error.
		 * \~chinese
		 * @brief 返回已选择的后端。对移动后的空对象调用会抛出 std::logic_error。
		 * \~
		 */
		[[nodiscard]] RenderBackend GetBackend() const;
		/**
		 * \~english
		 * @brief Queries the adapter that owns this renderer's logical device.
		 * \~chinese
		 * @brief 查询此渲染器的逻辑设备所属的适配器。
		 * \~
		 */
		[[nodiscard]] PhysicalDeviceInfo GetDeviceInfo() const;
		/**
		 * \~english
		 * @brief Creates a Renderer-owned output with a Boost.Scope-managed, process-unique ID.
		 * \~chinese
		 * @brief 创建由 Renderer 持有的输出。进程唯一的输出 ID 由 Boost.Scope 管理。
		 * \~
		 */
		[[nodiscard]] RenderOutput CreateOutput(RenderOutputDescriptor const& descriptor);
		/**
		 * \~english
		 * @brief Reads World input and starts submission of the views in the supplied order.
		 * @param world Scene containing the cameras and visible placements.
		 * @param views Camera and viewport assignments to the renderer's outputs.
		 * @return A RenderOperation that yields the number of rendered views and distinct outputs.
		 * @note Stop placement movement and destruction while World input is read. World and views are
		 * borrowed only until this call returns. Output retirement may race with this call.
		 * Resident geometry is shared by objects and views; evicted geometry is uploaded again when needed.
		 * Submissions queue without blocking while move-only RHI resources belong to an earlier graph.
		 * Missing normals are generated once per cached geometry; CPU readback precedes completion.
		 * Input errors throw synchronously; queued preparation and execution errors are delivered by RenderOperation.
		 * A busy output rejects submission when its bounded frame pool has no free frame.
		 * \~chinese
		 * @brief 读取 World 输入，按给定顺序开始提交视图。
		 * @param world 包含相机及可见放置对象的场景。
		 * @param views 相机和视口与渲染输出之间的映射。
		 * @return 产生已渲染视图数和不同输出数的 RenderOperation。
		 * @note 读取 World 输入期间须停止移动或销毁放置对象。World 和 views 的借用在调用返回时结束。输出回收可与调用并发。对象和视图共享驻留的几何数据，数据被逐出后会按需重新上传。
		 * 上一个命令图仍持有仅可移动的 RHI 资源时，新提交会非阻塞排队。缺失法线按缓存几何生成一次，CPU 回读在完成前执行。输入错误同步抛出，排队准备和执行错误通过 RenderOperation 传递。
		 * 输出的有界帧池没有空闲帧时拒绝提交。
		 * \~
		 */
		[[nodiscard]] RenderOperation Render(World const& world, std::span<RenderView const> views);
	};
	/**
	 * \~english
	 * @brief Retires an output and keeps its registration page alive across Renderer moves or destruction.
	 * \~chinese
	 * @brief 回收输出，并在 Renderer 移动或销毁后继续保持其登记页存活。
	 * \~
	 */
	class RenderOutputDeleter {
	private:
		boost::intrusive_ptr<rendering::OutputPage> m_page;
		std::size_t m_slot = 0;
		/**
		 * \~english
		 * @brief Only output creation may bind a guard to a slot after admission succeeds.
		 * @note Public output operations cannot establish the internal slot lease required by this constructor.
		 * \~chinese
		 * @brief 只有输出创建通过接纳后，才能将守卫绑定到槽位。
		 * @note 公开的输出操作无法获取此构造函数所需的内部槽位租约。
		 * \~
		 */
		friend RenderOutput Renderer::CreateOutput(RenderOutputDescriptor const& descriptor);
		RenderOutputDeleter(rendering::OutputPage* page, std::size_t slot) noexcept;

	public:
		RenderOutputDeleter() noexcept;
		RenderOutputDeleter(RenderOutputDeleter const&) = delete;
		RenderOutputDeleter& operator=(RenderOutputDeleter const&) = delete;
		RenderOutputDeleter(RenderOutputDeleter&& other) noexcept;
		RenderOutputDeleter& operator=(RenderOutputDeleter&& other) noexcept;
		~RenderOutputDeleter() noexcept;
		/**
		 * \~english
		 * @brief Closes admission for this ID; in-flight submissions defer actual resource destruction.
		 * \~chinese
		 * @brief 停止接收此 ID 的新提交。实际资源的销毁延迟到在途提交结束。
		 * \~
		 */
		void operator()(std::uint64_t id) const noexcept;
	};
	/**
	 * \~english
	 * @brief Move-only observation of an already-started render submission.
	 * @note Discarding this object does not cancel GPU work or delay output retirement.
	 * One coroutine may await a pending operation; keep that coroutine alive until completion.
	 * Pending awaits resume on the completion delivery thread; ready awaits do not suspend.
	 * \~chinese
	 * @brief 用于观察已开始的渲染提交，仅可移动。
	 * @note 丢弃观察对象不会取消 GPU 工作或延迟输出回收。一个未完成操作只能由一个协程等待，该协程须存活至操作完成。未完成操作在完成通知线程恢复协程，已完成操作无需挂起。
	 * \~
	 */
	class RenderOperation {
	private:
		boost::intrusive_ptr<rendering::Completion> m_completion;
		/**
		 * \~english
		 * @brief Only Render may adopt the completion it has allocated and admitted for submission.
		 * @note Public await operations cannot create or admit a completion owner before graph submission.
		 * \~chinese
		 * @brief 只有 Render 可以接管其已分配并获准提交的完成状态。
		 * @note 公开等待接口无法在提交命令图前创建或接纳完成状态的所有者。
		 * \~
		 */
		friend RenderOperation Renderer::Render(
		    World const& world,
		    std::span<RenderView const> views
		);
		explicit RenderOperation(rendering::Completion* completion) noexcept;

	public:
		RenderOperation() noexcept;
		RenderOperation(RenderOperation const&) = delete;
		RenderOperation& operator=(RenderOperation const&) = delete;
		RenderOperation(RenderOperation&& other) noexcept;
		RenderOperation& operator=(RenderOperation&& other) noexcept;
		~RenderOperation() noexcept;
		/**
		 * \~english
		 * @brief Avoids suspending when completion is already available.
		 * \~chinese
		 * @brief 完成结果已可用时直接继续执行。
		 * \~
		 */
		bool await_ready() const noexcept;
		/**
		 * \~english
		 * @brief Registers the single suspended coroutine, resolving concurrent completion atomically.
		 * \~chinese
		 * @brief 登记唯一挂起的协程，并以原子方式处理并发完成。
		 * \~
		 */
		bool await_suspend(std::coroutine_handle<> Continuation);
		/**
		 * \~english
		 * @brief Returns rendered view/output counts, or rethrows the terminal execution failure.
		 * \~chinese
		 * @brief 返回已渲染视图数和输出数，或重新抛出最终执行错误。
		 * \~
		 */
		RenderResult await_resume() const;
	};
} // namespace fyuu_engine
