module;
#include <version>
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if !defined(__cpp_lib_modules)
#include <cstddef>
#if defined(__linux__) && !defined(__ANDROID__)
#include <memory>
#endif

#include <vector>

#if defined(__linux__) && !defined(__ANDROID__)
#include <functional>
#endif

#include <optional>
#if defined(__linux__) && !defined(__ANDROID__)
#include <variant>
#endif

#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(__linux__) && !defined(__ANDROID__)
#include <EGL/egl.h>
#include <wayland-egl.h>
#endif
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi:opengl_execution;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if defined(__linux__) && !defined(__ANDROID__)
import plastic;
#endif
import :execution;
import :execution_dispatching;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :logical_device_dispatching;
#endif
import :opengl_logical_device;
import :opengl_pipeline;
import :opengl_resource;

namespace fyuu_rhi::opengl {
	struct CommandScheduler {
		LogicalDevice device;

		[[nodiscard]] bool operator==(CommandScheduler const& other) const noexcept;
	};

#if defined(__linux__) && !defined(__ANDROID__)
	/** @brief Destroy the EGL surface before the context and native window. */
	struct WaylandPresentation {
		std::unique_ptr<wl_egl_window, decltype(&wl_egl_window_destroy)> window;
		std::unique_ptr<
		    void, decltype(std::bind_front(&eglDestroyContext, EGLDisplay{}))> context;
		std::unique_ptr<
		    void, decltype(std::bind_front(&eglDestroySurface, EGLDisplay{}))> surface;
	};

	/** @brief The host display and surface must outlive the graph and its execution plans. */
	struct WaylandTarget {
		execution::WaylandPlatformHandle handle;
		std::optional<WaylandPresentation> presentation{};
	};
	using SharedWaylandTarget = plastic::InlineShared<WaylandTarget>;
#endif

	/** @brief Owns the native OpenGL objects bound to one command graph. */
	struct CommandExecutionBindings {
		std::vector<Resource> resources;
		std::vector<View> views;
		std::vector<Pipeline> pipelines;
		std::vector<ResourceGroup> resource_groups;
#if defined(__linux__) && !defined(__ANDROID__)
		std::vector<std::variant<execution::PlatformHandle, SharedWaylandTarget>> presentation_targets;
#else
		std::vector<execution::PlatformHandle> presentation_targets;
#endif
	};
} // namespace fyuu_rhi::opengl

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateScheduler<opengl::LogicalDevice> {
		opengl::LogicalDevice& logical_device;

		[[nodiscard]] opengl::CommandScheduler operator()() const;
	};

	template <>
	struct EnqueueOperation<opengl::CommandScheduler, opengl::CommandExecutionBindings> {
		void operator()(
		    execution::details::IOperation* op,
		    opengl::CommandScheduler const&,
		    opengl::CommandExecutionBindings const&,
		    std::span<execution::details::ExecutionBatch const> batches,
		    std::optional<execution::ReadbackOutput> const& output
		) const;
	};

	template <> struct AppendCommandBinding<opengl::CommandExecutionBindings, opengl::Resource> {
		opengl::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, opengl::Resource const& object) const;
	};

	template <> struct AppendCommandBinding<opengl::CommandExecutionBindings, opengl::View> {
		opengl::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, opengl::View const& object) const;
	};

	template <> struct AppendCommandBinding<opengl::CommandExecutionBindings, opengl::Pipeline> {
		opengl::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, opengl::Pipeline const& object) const;
	};

	template <>
	struct AppendCommandBinding<opengl::CommandExecutionBindings, opengl::ResourceGroup> {
		opengl::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, opengl::ResourceGroup const& object) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
