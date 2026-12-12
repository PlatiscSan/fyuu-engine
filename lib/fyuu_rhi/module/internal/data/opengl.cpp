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

#include <cstdint>
#include <array>
#include <unordered_map>

#include <chrono>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <optional>
#include <variant>

#include <string_view>

#include <span>
#include <stop_token>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <Windows.h>
#include <boost/scope/unique_resource.hpp>
#include <glad/glad.h>
#include <glad/glad_wgl.h>
#elif defined(__linux__) && !defined(__ANDROID__)
#include <boost/scope/unique_resource.hpp>
#include <glad/glad.h>
#include <glad/glad_egl.h>
#include <glad/glad_glx.h>
#include <X11/Xlib.h>
#elif defined(__ANDROID__)
#include <boost/scope/unique_resource.hpp>
#include <glad/glad.h>
#include <glad/glad_egl.h>
#endif

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_data;
#if !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :execution;
import :memory_pressure;
import :cache;
import :log;
import :pipeline;

namespace fyuu_rhi::opengl {
	enum class RetiredObjectType : std::uint8_t { Buffer, Texture, Sampler, Program };
} // namespace fyuu_rhi::opengl

namespace {
	struct RetiredObject {
		fyuu_rhi::opengl::RetiredObjectType type;
		GLuint impl;
		GLsync sync;
	};

	/// @brief Native objects waiting for a thread with a current context to delete them.
	std::deque<RetiredObject> s_retired_objects;
	/// @brief Guards @ref s_retired_objects.
	std::mutex s_retired_objects_mutex;
	/// @brief Lets the busy-polling consumer skip the retirement lock when empty.
	/// @note Producers publish only after insertion succeeds, and consumers clear the
	/// hint while holding @ref s_retired_objects_mutex.
	std::atomic_bool s_has_retired_objects = false;
} // namespace

namespace fyuu_rhi::opengl {
	void RetireObject(RetiredObjectType type, GLuint impl) noexcept {
		if (impl == 0u) {
			return;
		}
		try {
			std::unique_lock lock(s_retired_objects_mutex);
			s_retired_objects.emplace_back(type, impl, nullptr);
			s_has_retired_objects.store(true, std::memory_order_release);
		} catch (...) {
			// Leaking a native name during allocation failure is safer than entering
			// an OpenGL driver without a current context from this noexcept deleter.
		}
	}

	void RetireSync(GLsync sync) noexcept {
		if (!sync) {
			return;
		}
		try {
			std::unique_lock lock(s_retired_objects_mutex);
			s_retired_objects.emplace_back(RetiredObjectType::Buffer, 0u, sync);
			s_has_retired_objects.store(true, std::memory_order_release);
		} catch (...) {
			// See RetireObject(): failure must not call GL from the wrong thread.
		}
	}

	void CollectRetiredObjects() noexcept {
		if (!s_has_retired_objects.load(std::memory_order_acquire)) {
			return;
		}
		std::unique_lock lock(s_retired_objects_mutex);
		/** @brief Skip temporary deque construction on the fence-polling empty path.
		 * @note The emptiness check shares the producer lock, so retirement cannot
		 * race with draining. Native deletion remains outside that lock.
		 * Debug iterator proxies may allocate even for an empty container.
		 */
		if (s_retired_objects.empty()) {
			s_has_retired_objects.store(false, std::memory_order_release);
			return;
		}
		auto objects = std::move(s_retired_objects);
		s_retired_objects.clear();
		s_has_retired_objects.store(false, std::memory_order_release);
		lock.unlock();
		for (auto const& object : objects) {
			if (object.sync) {
				glDeleteSync(object.sync);
				continue;
			}
			switch (object.type) {
				case RetiredObjectType::Buffer: {
					glDeleteBuffers(1, &object.impl);
					break;
				}
				case RetiredObjectType::Texture: {
					glDeleteTextures(1, &object.impl);
					break;
				}
				case RetiredObjectType::Sampler:
					glDeleteSamplers(1, &object.impl);
					break;
				case RetiredObjectType::Program:
					glDeleteProgram(object.impl);
					break;
			}
		}
	}

#if defined(__linux__) || defined(__ANDROID__)
	/** @brief Reports the current EGL error for a failed operation. */
	[[noreturn]] void ThrowEGL(std::string_view operation);

	struct EGLDisplayDeleter {
		void operator()(EGLDisplay display) const noexcept;
	};

	struct EGLSurfaceDeleter {
		EGLDisplay display;

		void operator()(EGLSurface surface) const noexcept;
	};

	struct EGLContextDeleter {
		EGLDisplay display;

		void operator()(EGLContext context) const noexcept;
	};

	using ManagedEGLDisplay = boost::scope::unique_resource<EGLDisplay, EGLDisplayDeleter>;
	using ManagedEGLSurface = boost::scope::unique_resource<EGLSurface, EGLSurfaceDeleter>;
	using ManagedEGLContext = boost::scope::unique_resource<EGLContext, EGLContextDeleter>;

	struct EGLThreadContext {
		ManagedEGLSurface surface;
		ManagedEGLContext context;
		std::uint64_t generation;
	};
#if defined(__linux__) && !defined(__ANDROID__)
	struct DrmFileDeleter {
		void operator()(int descriptor) const noexcept;
	};
	using ManagedDrmFile = boost::scope::unique_resource<int, DrmFileDeleter>;

	/** @brief An EGL surface and its optional stream consumer, released in that order. */
	struct EGLPresentationDrawable {
		EGLSurface surface = EGL_NO_SURFACE;
		EGLStreamKHR stream = EGL_NO_STREAM_KHR;
		EGLOutputLayerEXT layer = EGL_NO_OUTPUT_LAYER_EXT;
		EGLAttrib original_swap_interval = 0;
	};

	struct EGLPresentationDrawableDeleter {
		EGLDisplay display;
		void operator()(EGLPresentationDrawable const& drawable) const noexcept;
	};

	using ManagedEGLPresentationDrawable =
	    boost::scope::unique_resource<EGLPresentationDrawable, EGLPresentationDrawableDeleter>;
#endif // defined(__linux__) && !defined(__ANDROID__)
#endif // defined(__linux__) || defined(__ANDROID__)

	/** @brief Window system an OpenGL instance was created through. */
	enum class WindowSystem : std::uint8_t {
		WGL,
		GLX,
		EGL
	};

	/** @brief Fields every OpenGL instance shares regardless of its window system. */
	struct GLInstance {
		/// @brief Diagnostics this instance owns for its lifetime.
		fyuu_rhi::log::LoggerHandle log;
		/// @brief Cache this instance owns for its lifetime.
		cache::CacheHandle cache;
		/// @brief Monotonic identity used to key per-thread contexts.
		std::uint64_t generation;
		/// @brief Window system whose native struct this object actually is.
		WindowSystem window_system;
	};
#if defined(_WIN32)
	struct WindowDeleter {
		void operator()(HWND window) const noexcept;
	};

	using Window = boost::scope::unique_resource<HWND, WindowDeleter>;

	struct DeviceContextDeleter {
		HWND window;
		void operator()(HDC device_context) const noexcept;
	};

	struct RenderingContextDeleter {
		void operator()(HGLRC context) const noexcept;
	};

	using ManagedDeviceContext = boost::scope::unique_resource<HDC, DeviceContextDeleter>;
	using ManagedRenderingContext = boost::scope::unique_resource<HGLRC, RenderingContextDeleter>;

	/** @brief One OpenGL instance created through WGL. */
	struct WGL : GLInstance {
		Window window;
		ManagedDeviceContext device_context;
		ManagedRenderingContext context;
		DWORD owner_thread;
		/// @brief Minor version of the context the driver created.
		std::uint32_t context_minor;
	};

#elif defined(__linux__) && !defined(__ANDROID__)
	struct DisplayDeleter {
		void operator()(Display* display) const noexcept;
	};

	struct ColormapDeleter {
		Display* display;

		void operator()(Colormap colormap) const noexcept;
	};

	struct DrawableDeleter {
		Display* display;

		void operator()(GLXDrawable drawable) const noexcept;
	};

	struct ContextDeleter {
		Display* display;

		void operator()(GLXContext context) const noexcept;
	};

	using ManagedDisplay = boost::scope::unique_resource<Display*, DisplayDeleter>;
	using ManagedColormap = boost::scope::unique_resource<Colormap, ColormapDeleter>;
	using ManagedDrawable = boost::scope::unique_resource<GLXDrawable, DrawableDeleter>;
	using ManagedContext = boost::scope::unique_resource<GLXContext, ContextDeleter>;

	/** @brief One OpenGL instance created through GLX; owns its diagnostics and cache. */
	struct GLX : GLInstance {
		ManagedDisplay display;
		GLXFBConfig config;
		ManagedColormap colormap;
		ManagedDrawable drawable;
		ManagedContext context;
	};

	/** @brief One OpenGL instance created through EGL. */
	struct EGL : GLInstance {
		std::optional<ManagedDrmFile> drm_file;
		ManagedEGLDisplay display;
		EGLConfig config;
		ManagedEGLSurface surface;
		ManagedEGLContext context;
	};

#elif defined(__ANDROID__)
	/** @brief One OpenGL instance created through EGL. */
	struct EGL : GLInstance {
		ManagedEGLDisplay display;
		EGLConfig config;
		ManagedEGLSurface surface;
		ManagedEGLContext context;
	};

#endif

	/** @brief Concrete instance type a device holds on this platform. */
#if defined(_WIN32)
	using InstanceView = WGL;
#elif defined(__ANDROID__)
	using InstanceView = EGL;
#else
	using InstanceView = GLInstance;
#endif

#if defined(__linux__) || defined(__ANDROID__)
	/** @brief Creates a shared context with a pbuffer reserved for the calling thread. */
	EGLThreadContext CreateEGLThreadContext(EGL const* instance);

	/** @brief Returns the EGL view of @p instance, or null when it uses another window system. */
	inline EGL const* AsEGL(GLInstance const* instance) noexcept {
		if (!instance || instance->window_system != WindowSystem::EGL) {
			return nullptr;
		}
		return static_cast<EGL const*>(instance);
	}
#endif // defined(__linux__) || defined(__ANDROID__)
#if defined(__linux__) && !defined(__ANDROID__)
	/** @brief Returns the GLX view of @p instance, or null when it uses another window system. */
	inline GLX const* AsGLX(GLInstance const* instance) noexcept {
		if (!instance || instance->window_system != WindowSystem::GLX) {
			return nullptr;
		}
		return static_cast<GLX const*>(instance);
	}
#endif // defined(__linux__) && !defined(__ANDROID__)

	struct PhysicalDevice {
		/// @brief Diagnostics borrowed from the owning instance.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		InstanceView const* instance = nullptr;
	};

	struct LogicalDevice {
		/// @brief Diagnostics borrowed from the owning instance.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		InstanceView const* instance = nullptr;
	};

	struct CompletionState {
		std::atomic_bool complete = false;
		std::atomic_bool stopped = false;
		std::mutex mutex;
		/// Wakes the completion wait. The GL thread owns completion, so a waiting thread
		/// cannot poll the fence itself and must be notified instead.
		std::condition_variable condition;
		std::exception_ptr error;
	};

	struct CompletionToken {
		std::shared_ptr<CompletionState> state;
	};

	/// Native GL objects may reach their last RHI owner on the completion thread,
	/// which deliberately owns no OpenGL context. Their deleters therefore enqueue
	/// the native name here instead of entering the driver from an arbitrary thread.
	/// A thread with a current context in the same share group drains the queue.
	void RetireObject(RetiredObjectType type, GLuint impl) noexcept;
	void RetireSync(GLsync sync) noexcept;
	void CollectRetiredObjects() noexcept;

	struct Submission;

	/** @brief Owns the GL worker and its context-affine submission resources. */
	class CommandSchedulerContext {
	public:
		/** @brief Context-local VAO keyed by its complete attribute and divisor layout. */
		struct VertexArray {
			std::vector<pipeline::VertexBufferLayout> buffers;
			std::vector<pipeline::VertexAttribute> attributes;
			GLuint impl = 0u;
		};

		struct PendingSync {
			GLsync sync;
			std::shared_ptr<CompletionState> state;
		};

		struct PresentTarget {
			execution::PlatformHandle handle{};
#if defined(_WIN32)
			HDC device_context = nullptr;
#elif defined(__ANDROID__)
			EGLSurface surface = EGL_NO_SURFACE;
#elif defined(__linux__)
			std::optional<ManagedEGLPresentationDrawable> egl_drawable;
#endif
		};

		InstanceView const* m_instance = nullptr;
		/// @brief Diagnostics borrowed from the owning logical device.
		fyuu_rhi::log::Logger* m_log = nullptr;
		std::atomic<std::mutex*> m_submission_mutex = nullptr;
		std::atomic<std::condition_variable*> m_submission_condition = nullptr;
		std::atomic<std::deque<Submission>*> m_submissions = nullptr;
		std::deque<PendingSync> m_pending;
		/// @brief Layouts, not reusable GL program names, identify cached vertex arrays.
		std::vector<VertexArray> m_vertex_arrays;
		/// Read framebuffer reused by Present for its blit source, created on first use and
		/// released with the rest of the scheduler objects.
		GLuint m_present_read_framebuffer = 0u;
		std::vector<PresentTarget> m_present_targets;
		/// @brief Recent graph demand for idle presentation-target retention.
		std::size_t m_present_target_demand = 0u;
		std::exception_ptr m_fatal_error;
		std::atomic_bool m_context_ready = false;
		std::jthread m_thread;

		explicit CommandSchedulerContext(
		    InstanceView const* instance,
		    fyuu_rhi::log::Logger* log
		) noexcept : m_instance(instance), m_log(log) {
		}

		CommandSchedulerContext(CommandSchedulerContext const&) = delete;
		CommandSchedulerContext& operator=(CommandSchedulerContext const&) = delete;
		CommandSchedulerContext(CommandSchedulerContext&& other) noexcept;
		~CommandSchedulerContext() noexcept;

		void Run(std::stop_token stop_token);
		void ReapSignaled();
		void DrainPendingOnShutdown();
	};

	enum class ResourceType : std::uint8_t { Buffer, Texture };

	/** @brief Retire a native name after its last resource, view or descriptor owner releases it. */
	struct ObjectDeleter {
		RetiredObjectType type;
		void operator()(GLuint impl) const noexcept {
			RetireObject(type, impl);
		}
	};
	using ManagedObject = boost::scope::unique_resource<GLuint, ObjectDeleter>;

	struct SyncDeleter {
		void operator()(GLsync sync) const noexcept;
	};

	using ManagedSync = boost::scope::unique_resource<GLsync, SyncDeleter>;

	struct Resource {
		std::shared_ptr<ManagedObject> impl;
		ManagedSync creation_sync;
		GLenum target;
		GLenum format;
		ResourceType type;
		/// @brief Creation default used only by attachment ClearDefault operations.
		TextureClearValue default_clear_value{};
		GLInstance const* instance; ///< Borrows the share group used for native buffer mappings.
	};

	struct View {
		struct BufferRange {
			std::size_t offset;
			std::size_t size;
		};

		std::shared_ptr<ManagedObject> impl;
		std::optional<BufferRange> buffer_range;
		GLenum target;
		GLenum format;
	};

	struct Sampler {
		std::shared_ptr<ManagedObject> impl;
	};

	struct PipelineDeleter {
		void operator()(GLuint impl) const noexcept;
	};

	using ManagedPipeline = boost::scope::unique_resource<GLuint, PipelineDeleter>;

	/// One logical binding of the pipeline ABI: the pair (space, slot), plus the
	/// number of consecutive GL units a resource array occupies.
	struct BindingKey {
		std::uint32_t space;
		std::uint32_t slot;
		std::uint32_t count;
	};

	/// The GL binding unit one logical binding is addressed through.
	struct BindingUnit {
		std::uint32_t space;
		std::uint32_t slot;
		std::uint32_t unit;
		/// @brief Marks an image binding that supplies no sampler of its own.
		bool samplerless = false;
	};

	/// The complete GL binding-unit table of one pipeline.
	struct BindingUnits {
		/// One entry per reflected resource binding, in reflection order.
		std::vector<BindingUnit> bindings;
		/// One entry per pipeline-constant range, in reflection order.
		std::vector<BindingUnit> constants;
	};

	/// Assigns every logical binding a unique GL binding unit.
	///
	/// OpenGL numbers uniform buffers, storage buffers, sampled textures, images,
	/// samplers and pipeline-constant blocks in one flat namespace of binding
	/// points, and the generated GLSL can only name that number
	/// (`layout(binding = N)`, or the matching texture/image unit). The pipeline
	/// ABI identifies a binding by (space, slot), which GLSL cannot express, so
	/// using the raw slot as the unit aliases every binding that shares a slot
	/// across spaces - including a pipeline-constant block, which owns a slot
	/// in every space it may be declared against.
	///
	/// This is the single place the (space, slot) -> unit mapping is computed.
	/// Every key takes the next free unit in order and reserves `count`
	/// consecutive units (one per array element), so array bindings keep their
	/// GLSL array-of-units layout and no two logical bindings collide, whatever
	/// their kind. Pipeline-constant ranges are allocated after the resource
	/// bindings so they can never land on a resource binding's unit.
	BindingUnits AssignBindingUnits(
	    std::span<BindingKey const> bindings,
	    std::span<BindingKey const> constants
	) {
		BindingUnits result;
		result.bindings.reserve(bindings.size());
		result.constants.reserve(constants.size());
		std::uint32_t next = 0u;
		for (auto const& key : bindings) {
			if (key.count == 0u) {
				throw std::invalid_argument("An OpenGL binding must reserve at least one unit");
			}
			result.bindings.push_back(BindingUnit{key.space, key.slot, next});
			next += key.count;
		}
		for (auto const& key : constants) {
			result.constants.push_back(BindingUnit{key.space, key.slot, next});
			++next;
		}
		return result;
	}

	/// Looks up the unit assigned to one logical binding, or null when the
	/// pipeline never assigned one (e.g. the separate halves of a combined image
	/// sampler, which GLSL never emits as resources of their own).
	BindingUnit const* FindBindingUnit(
	    std::span<BindingUnit const> units,
	    std::uint32_t space,
	    std::uint32_t slot
	) noexcept {
		auto found = std::ranges::find_if(units, [space, slot](auto const& candidate) {
			return candidate.space == space && candidate.slot == slot;
		});
		return found == units.end() ? nullptr : &*found;
	}

	/// Resolves one logical binding to the GL unit assigned to it; throws when
	/// the pipeline assigned none, since every binding the pipeline reflects and
	/// the resource groups are built from must have one.
	std::uint32_t BindingUnitOf(
	    std::span<BindingUnit const> units,
	    std::uint32_t space,
	    std::uint32_t slot
	) {
		auto found = FindBindingUnit(units, space, slot);
		if (!found) {
			throw std::invalid_argument(
			    "An OpenGL pipeline has no binding unit for the requested space and slot"
			);
		}
		return found->unit;
	}

	/// Records that one logical binding is addressed through another's unit.
	/// GLSL combines a texture and a separately declared sampler into one sampled
	/// image, so the shader's binding, the bound texture unit and the bound
	/// sampler unit are all the same number and both halves must resolve to it.
	void ShareBindingUnit(
	    std::vector<BindingUnit>& units,
	    std::uint32_t space,
	    std::uint32_t slot,
	    std::uint32_t source_space,
	    std::uint32_t source_slot
	) {
		auto unit = BindingUnitOf(units, source_space, source_slot);
		auto existing = std::ranges::find_if(units, [space, slot](auto const& candidate) {
			return candidate.space == space && candidate.slot == slot;
		});
		if (existing != units.end()) {
			existing->unit = unit;
			return;
		}
		units.push_back(BindingUnit{space, slot, unit});
	}

	struct Pipeline {
		/// One texture/sampler pair the GLSL combines into a single sampled image,
		/// in the pipeline's logical (space, slot) coordinates. Only used while the
		/// pipeline's binding units are being assigned.
		struct CombinedSampler {
			std::uint32_t texture_slot;
			std::uint32_t texture_space;
			std::uint32_t sampler_slot;
			std::uint32_t sampler_space;
			/// @brief Marks an image binding that supplies no sampler of its own.
			bool samplerless = false;
		};

		struct ConstantRange {
			std::uint32_t abi_slot;
			std::uint32_t abi_space;
			/// GL binding unit emulating the range as a uniform buffer.
			std::uint32_t unit;
			std::uint32_t offset;
			std::uint32_t size;
			GLenum target;
		};

		/** @brief GL_EXT_mesh_shader workgroup dispatch limits; a zero total marks a non-mesh pipeline. */
		struct MeshLimits {
			GLuint total = 0u;
			std::array<GLuint, 3> group_count{};
		};

		ManagedPipeline impl;
		bool compute;
		std::vector<pipeline::VertexBufferLayout> vertex_buffers;
		std::vector<pipeline::VertexAttribute> vertex_attributes;
		pipeline::PrimitiveState primitive;
		pipeline::RasterizationState rasterization;
		pipeline::MultisampleState multisample;
		std::optional<pipeline::DepthStencilState> depth_stencil;
		std::vector<pipeline::ColorTargetState> color_targets;
		std::vector<pipeline::BindingMetadata> bindings;
		/// Logical (space, slot) -> GL unit map for `bindings`; the generated
		/// GLSL and the scheduler both resolve through it.
		std::vector<BindingUnit> binding_units;
		std::vector<ConstantRange> constant_ranges;
		/// @brief Mesh workgroup limits; stays zero for vertex pipelines.
		MeshLimits mesh_limits{};
	};

	struct PipelineResourceGroup {
		/** @brief Own native binding objects independently of the borrowed public wrappers. */
		struct Binding {
			std::uint32_t slot;
			std::uint32_t array_element;
			std::shared_ptr<ManagedObject> buffer;
			std::size_t buffer_offset;
			std::size_t buffer_size;
			std::size_t buffer_capacity;
			bool dynamic_buffer;
			std::shared_ptr<ManagedObject> view;
			GLenum view_target;
			GLenum view_format;
			std::shared_ptr<ManagedObject> sampler;
		};

		std::uint32_t space;
		std::vector<Binding> bindings;
	};

	struct Submission {
		struct ResourceSnapshot {
			GLuint impl;
			GLsync creation_sync;
			GLenum target;
			GLenum format;
			std::size_t size;
			std::uint32_t width;
			std::uint32_t height;
			enum class Type : std::uint8_t { Buffer, Texture } type;
			/// @brief Snapshot of immutable attachment defaults for asynchronous replay.
			TextureClearValue default_clear_value{};
		};

		struct ViewSnapshot {
			GLuint impl;
			GLenum target;
			GLenum format;
			bool texture;
		};

		struct SamplerSnapshot {
			GLuint impl;
		};

		struct PipelineSnapshot {
			GLuint impl;
			bool compute;
			std::span<pipeline::VertexBufferLayout const> vertex_buffers;
			std::span<pipeline::VertexAttribute const> vertex_attributes;
			pipeline::PrimitiveState primitive;
			pipeline::RasterizationState rasterization;
			std::optional<pipeline::DepthStencilState> depth_stencil;
			std::optional<pipeline::BlendState> blend;
			pipeline::ColorWriteMask write_mask;
			std::span<pipeline::BindingMetadata const> bindings;
			std::span<BindingUnit const> binding_units;
			std::span<Pipeline::ConstantRange const> constant_ranges;
			/// @brief Mesh workgroup limits mirrored from the pipeline for draw validation.
			Pipeline::MeshLimits mesh_limits{};
		};

		struct GroupBindingSnapshot {
			std::uint32_t slot;
			std::uint32_t array_element;
			GLuint buffer;
			std::size_t buffer_offset;
			std::size_t buffer_size;
			std::size_t buffer_capacity;
			bool dynamic_buffer;
			GLuint view;
			GLenum view_target;
			GLenum view_format;
			GLuint sampler;
		};

		struct GroupSnapshot {
			std::uint32_t space;
			std::vector<GroupBindingSnapshot> bindings;
		};

		execution::ExecutionPlan plan;
		std::vector<ResourceSnapshot> resources;
		std::vector<ViewSnapshot> views;
		std::vector<SamplerSnapshot> samplers;
		std::vector<PipelineSnapshot> pipelines;
		/** @brief Contiguous owned snapshots keep asynchronous replay independent of callers.
		 * Each array is reserved once before spans are published; moving Submission
		 * transfers its allocations without invalidating those spans.
		 */
		std::vector<pipeline::VertexBufferLayout> vertex_buffers;
		std::vector<pipeline::VertexAttribute> vertex_attributes;
		std::vector<pipeline::BindingMetadata> bindings;
		std::vector<BindingUnit> binding_units;
		std::vector<Pipeline::ConstantRange> constant_ranges;
		std::vector<GroupSnapshot> groups;
		std::vector<execution::PlatformHandle> presentation_targets;
		std::shared_ptr<CompletionState> state;
	};

} // namespace fyuu_rhi::opengl
#endif // !defined(__EMSCRIPTEN__)
