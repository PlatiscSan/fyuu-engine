module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <optional>
#include <variant>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :cache;
import :context;
import :core;
import :instance;
import :log;
import :instance_dispatch;
import :instance_factory;
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
import :metal_data;
import :metal_instance;
#endif // defined(__APPLE__)
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
import :d3d12_data;
import :d3d12_instance;
import :opengl_instance_wgl;
#endif // defined(_WIN32)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
import :opengl_data;
import :vulkan_data;
import :vulkan_instance;
#endif // !defined(__APPLE__)
#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
import :opengl_instance_egl;
import :opengl_instance_glx;
#endif // defined(__linux__) && !defined(__ANDROID__)
#if defined(__ANDROID__)
import :opengl_instance_egl;
#endif // defined(__ANDROID__)
import :webgpu_data;
import :webgpu_instance;

namespace {
	/** @brief The one backend root an instance owns; the variant holds exactly that backend. */
	using NativeInstance = std::variant<
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
	    fyuu_rhi::d3d12::Instance,
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	    fyuu_rhi::vulkan::Instance,
#if defined(__linux__) && !defined(__ANDROID__)
	    fyuu_rhi::opengl::EGL,
	    fyuu_rhi::opengl::GLX,
#elif defined(__ANDROID__)
	    fyuu_rhi::opengl::EGL,
#else
	    fyuu_rhi::opengl::WGL,
#endif // defined(__linux__) && !defined(__ANDROID__)
#elif defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	    fyuu_rhi::metal::Instance,
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	    fyuu_rhi::webgpu::Instance>;

	/** @brief Visits the engaged backend root through the variant's own type. */
	template <class Function>
	decltype(auto) VisitInstance(NativeInstance& native, Function&& Invoke) {
		return std::visit(
		    [&Invoke]<class Native>(Native& root) -> decltype(auto) {
			    return Invoke(std::addressof(root));
		    },
		    native
		);
	}

	/** @brief Visits the engaged backend root through the variant's own type. */
	template <class Function>
	decltype(auto) VisitInstance(NativeInstance const& native, Function&& Invoke) {
		return std::visit(
		    [&Invoke]<class Native>(Native const& root) -> decltype(auto) {
			    return Invoke(std::addressof(root));
		    },
		    native
		);
	}

	/** @brief Binds the instance parameters and creates the requested backend root. */
	NativeInstance CreateNativeRoot(
	    fyuu_rhi::Backend backend,
	    fyuu_rhi::InstanceDescriptor const& descriptor
	) {
#if defined(__linux__) && !defined(__ANDROID__)
		if (descriptor.egl_drm_master_fd && backend != fyuu_rhi::Backend::OpenGL) {
			throw std::invalid_argument("An EGL DRM master descriptor requires the OpenGL backend");
		}
#endif
		auto logger = fyuu_rhi::log::Acquire(descriptor.sink);
		auto cache = fyuu_rhi::cache::Create(
		    descriptor.application_name,
		    descriptor.application_version,
		    descriptor.engine_name,
		    descriptor.engine_version,
		    descriptor.cache_root
		);
		fyuu_rhi::BindContext(descriptor, logger.get());
		switch (backend) {
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
			case fyuu_rhi::Backend::DirectX12:
				return fyuu_rhi::CreateInstance<fyuu_rhi::d3d12::Instance>{
				    std::move(logger), std::move(cache)
				}();
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			case fyuu_rhi::Backend::Vulkan:
				return fyuu_rhi::CreateInstance<fyuu_rhi::vulkan::Instance>{
				    std::move(logger), std::move(cache)
				}();
			case fyuu_rhi::Backend::OpenGL:
#if defined(__linux__) && !defined(__ANDROID__)
				if (descriptor.egl_drm_master_fd || std::getenv("WAYLAND_DISPLAY") != nullptr) {
					return fyuu_rhi::CreateInstance<fyuu_rhi::opengl::EGL>{
					    std::move(logger), std::move(cache), descriptor.egl_drm_master_fd
					}();
				}
				return fyuu_rhi::CreateInstance<fyuu_rhi::opengl::GLX>{
				    std::move(logger), std::move(cache)
				}();
#elif defined(__ANDROID__)
				return fyuu_rhi::CreateInstance<fyuu_rhi::opengl::EGL>{
				    std::move(logger), std::move(cache)
				}();
#else
				return fyuu_rhi::CreateInstance<fyuu_rhi::opengl::WGL>{
				    std::move(logger), std::move(cache)
				}();
#endif // defined(__linux__) && !defined(__ANDROID__)
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			case fyuu_rhi::Backend::Metal:
				return fyuu_rhi::CreateInstance<fyuu_rhi::metal::Instance>{
				    std::move(logger), std::move(cache)
				}();
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
			case fyuu_rhi::Backend::WebGPU:
#if defined(_WIN32) && !defined(NDEBUG) && !defined(__EMSCRIPTEN__)
				/// @brief Enable D3D12 debug validation before Dawn creates its first device.
				(void)fyuu_rhi::CreateInstance<fyuu_rhi::d3d12::Instance>{}();
#endif // defined(_WIN32) && !defined(NDEBUG) && !defined(__EMSCRIPTEN__)
				return fyuu_rhi::CreateInstance<fyuu_rhi::webgpu::Instance>{
				    std::move(logger), std::move(cache)
				}();
			default:
				throw std::invalid_argument("Requested RHI backend is not available");
		}
	}

} // namespace

namespace fyuu_rhi {
	/** @brief Inline state of one instance: the backend root and the handles it owns.
	 * @note The logger and cache handles live inside the native instance, so there is a
	 * single owner and every device keeps borrowing stable slot addresses.
	 */
	struct InstanceImplementation {
		/// @brief Backend root that owns its own diagnostics and cache handles.
		NativeInstance native;
	};
	PhysicalDevices Instance::EnumeratePhysicalDevices() const {
		if (!m_impl) {
			return {};
		}
		return VisitInstance(
		    m_impl->native,
		    []<class Native>(Native const* native) -> PhysicalDevices {
			    return PhysicalDevices{fyuu_rhi::EnumeratePhysicalDevices<Native>{native}()};
		    }
		);
	}

	/** @brief Rebinds diagnostics without moving the stable Logger slot. */
	void Instance::RebindSink(log::Sink* sink) noexcept {
		if (!m_impl) {
			return;
		}
		VisitInstance(
		    m_impl->native,
		    [sink](auto* native) noexcept {
			    log::Rebind(native->log, sink);
		    }
		);
	}

	std::span<Backend const> EnumerateBackends() noexcept {
		static constexpr Backend backends[]{
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		    Backend::DirectX12,
#endif // defined(_WIN32)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		    Backend::Metal,
#elif !defined(__EMSCRIPTEN__)
		    Backend::Vulkan,
		    Backend::OpenGL,
#endif // defined(__APPLE__)
		    Backend::WebGPU
		};
		return backends;
	}

	Instance::Instance(Backend backend, InstanceDescriptor const& descriptor) :
	    m_impl(CreateNativeRoot(backend, descriptor)) {
	}

	Instance::Instance(Instance&&) noexcept = default;

	Instance& Instance::operator=(Instance&&) noexcept = default;

	Instance::~Instance() = default;

	/** @brief Reports whether this instance owns a backend. */
	Instance::operator bool() const noexcept {
		return static_cast<bool>(m_impl);
	}

} // namespace fyuu_rhi
