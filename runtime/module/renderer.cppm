/** @file renderer.cppm
 * @brief Renderer devices, window and offscreen outputs, and asynchronous frame completion.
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

	/** @brief Boost.Scope owner of a numeric output ID; get() supplies RenderView::output_id. */
	using RenderOutput = boost::scope::unique_resource<std::uint64_t, RenderOutputDeleter>;

#if defined(__linux__)
	using X11PlatformHandle = fyuu_rhi::execution::X11PlatformHandle;
	using WaylandPlatformHandle = fyuu_rhi::execution::WaylandPlatformHandle;
#endif
	using PlatformHandle = fyuu_rhi::execution::PlatformHandle;

	/** @brief Fixed-size output configuration; window omission selects offscreen rendering. */
	struct RenderOutputDescriptor {
		std::uint32_t width = 1;
		std::uint32_t height = 1;
		fyuu_rhi::ResourceFlagBits color_format = fyuu_rhi::ResourceFlagBits::R8G8B8A8Unorm;
		std::optional<PlatformHandle> window; ///< Native window borrowed through retirement of its in-flight frames.
		std::uint32_t frames_in_flight = 2; ///< Per-output frame capacity in the range [1, 8].
		bool vertical_sync = true;
		fyuu_rhi::ColorClearValue clear{0, 0, 0, 1};
	};
	/** @brief Maps one World camera to a viewport of a Renderer-owned output. */
	struct RenderView {
		std::uint64_t camera_id; ///< ID of a camera placed in the World passed to Render().
		std::uint64_t output_id; ///< ID from the RenderOutput returned by this Renderer.
		fyuu_rhi::execution::Viewport viewport; ///< Viewport within the target output in pixels.
		/** @brief Optional tightly packed RGBA8 output snapshot written before render completion.
		 * @note Storage must remain valid and exclusively writable until completion. Reads the entire final output.
		 * Only R8G8B8A8Unorm and R8G8B8A8Srgb outputs are supported; size must equal width * height * 4.
		 */
		std::span<std::byte> readback;
	};
	/** @brief Counts the active views and distinct outputs submitted by one completed Render call. */
	struct RenderResult {
		std::size_t rendered_views = 0;
		std::size_t rendered_outputs = 0;
	};
	/** @brief Parameterless physical-device ranking strategies. */
	enum class DeviceSelectionPolicy {
		PreferPerformance,   ///< Prefer device type, then dedicated memory.
		PreferIntegrated,    ///< Prefer integrated GPUs, then performance.
		MostDedicatedMemory, ///< Prefer the largest reported dedicated memory, then device type.
		MostFeatures         ///< Prefer the most optional shader capabilities, then performance.
	};
	/** @brief Prefers an adapter reporting the given vendor, then the performance ranking.
	 * @note Falls back to the performance ranking when no adapter reports the vendor.
	 */
	struct VendorPreference {
		/** @brief Vendor identifier compared with PhysicalDevice::Info::vendor_id. */
		std::uint32_t vendor_id;
	};
	/** @brief Selects the fastest adapter reporting every required capability. */
	struct CapabilityRequirement {
		/** @brief Every enabled capability must be reported. */
		fyuu_rhi::PhysicalDevice::Capabilities required;
	};
	/** @brief Physical-device selection: one parameterless policy or one parameterized strategy. */
	using DeviceSelection =
	    std::variant<DeviceSelectionPolicy, VendorPreference, CapabilityRequirement>;

	/** @brief Owns an independent renderer device, shared GPU geometry cache and scheduler pool.
	 * @note Finish direct calls before destruction or moving; output guards remain valid across moves.
	 * Destruction drains submitted frames before releasing the device.
	 * Serialize renderer lifecycle with process initialization and shutdown.
	 */
	class Renderer {
	private:
		fyuu_rhi::Backend m_backend;
		/** @brief Owns device resources and queued submissions at a stable address across Renderer moves. */
		std::shared_ptr<rendering::GeometryCache> m_geometry;
		/** @brief Stable scheduler slots are allocated in pages and reclaimed after all borrowers stop. */
		struct SchedulerPage;
		static_assert(std::atomic<SchedulerPage*>::is_always_lock_free);
		std::atomic<SchedulerPage*> m_schedulers{nullptr};
		std::atomic<rendering::OutputPage*> m_outputs{nullptr};
		/** @brief Closes output admission, drains active leases and releases all published output pages. */
		void RetireOutputs() noexcept;

		/** @brief Claims a ready slot with CAS or creates a scheduler when none is available. */
		fyuu_rhi::execution::CommandScheduler TakeScheduler();

		/** @brief Returns a scheduler to the pool; page-allocation failures are logged and discard the local scheduler. */
		void ReturnScheduler(fyuu_rhi::execution::CommandScheduler&& scheduler) noexcept;

		/** @brief Borrows an idle scheduler or creates one, then attempts to cache it on every exit.
		 * @note The pool uses lock-free slot claims in stable pages. Submitted RHI operations retain their own
		 * scheduler state; this scope does not wait for GPU completion. Do not retain the borrowed reference.
		 * Stop all borrowers before destroying this renderer.
		 * Failed page allocation discards the local scheduler without replacing the callback result or exception.
		 */
		template <class Callable> auto WithScheduler(Callable const& Function) {
			auto scheduler = TakeScheduler();
			boost::scope::scope_exit Return{[&]() noexcept {
				ReturnScheduler(std::move(scheduler));
			}};
			return std::invoke(Function, scheduler);
		}

	public:
		/** @brief Adopts a prepared device; create renderers through Runtime::CreateRenderer. */
		Renderer(fyuu_rhi::Backend backend, std::shared_ptr<rendering::GeometryCache> const& geometry);
		Renderer(Renderer const&) = delete;
		Renderer& operator=(Renderer const&) = delete;
		/** @brief Transfers device ownership and cached schedulers, leaving the source empty. */
		Renderer(Renderer&& other) noexcept;
		/** @brief Retires previous resources and transfers device ownership and cached schedulers. */
		Renderer& operator=(Renderer&& other) noexcept;
		/** @brief Releases cached schedulers before the logical and physical devices. */
		~Renderer() noexcept;
		/** @brief Returns the selected backend; an empty moved-from object throws std::logic_error. */
		[[nodiscard]] fyuu_rhi::Backend GetBackend() const;
		/** @brief Queries the adapter that owns this renderer's logical device. */
		[[nodiscard]] fyuu_rhi::PhysicalDevice::Info GetDeviceInfo() const;
		/** @brief Creates a Renderer-owned output with a Boost.Scope-managed, process-unique ID. */
		[[nodiscard]] RenderOutput CreateOutput(RenderOutputDescriptor const& descriptor);
		/** @brief Reads World input and starts submission of the views in the supplied order.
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
		 */
		[[nodiscard]] RenderOperation Render(World const& world, std::span<RenderView const> views);
	};
	/** @brief Retires an output and keeps its registration page alive across Renderer moves or destruction. */
	class RenderOutputDeleter {
	private:
		boost::intrusive_ptr<rendering::OutputPage> m_page;
		std::size_t m_slot = 0;
		/** @brief Only output creation may bind a guard to a slot after admission succeeds.
		 * @note Public output operations cannot establish the internal slot lease required by this constructor.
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
		/** @brief Closes admission for this ID; in-flight submissions defer actual resource destruction. */
		void operator()(std::uint64_t id) const noexcept;
	};
	/** @brief Move-only observation of an already-started render submission.
	 * @note Discarding this object does not cancel GPU work or delay output retirement.
	 * One coroutine may await a pending operation; keep that coroutine alive until completion.
	 * Pending awaits resume on the completion delivery thread; ready awaits do not suspend.
	 */
	class RenderOperation {
	private:
		boost::intrusive_ptr<rendering::Completion> m_completion;
		/** @brief Only Render may adopt the completion it has allocated and admitted for submission.
		 * @note Public await operations cannot create or admit a completion owner before graph submission.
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
		/** @brief Avoids suspending when completion is already available. */
		bool await_ready() const noexcept;
		/** @brief Registers the single suspended coroutine, resolving concurrent completion atomically. */
		bool await_suspend(std::coroutine_handle<> Continuation);
		/** @brief Returns rendered view/output counts, or rethrows the terminal execution failure. */
		RenderResult await_resume() const;
	};
} // namespace fyuu_engine
