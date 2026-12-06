module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <vector>

#include <array>

#include <mutex>
#include <system_error>
#include <optional>
#include <variant>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <Windows.h>
#include <boost/scope/defer.hpp>
#include <boost/scope/unique_resource.hpp>
#include <glad/glad.h>
#include <glad/glad_wgl.h>
#endif // defined(_WIN32)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_instance_wgl;
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :instance_factory;
import :instance_dispatch;
import :opengl_data;
import :opengl_instance_common;
import :physical_device_factory;

namespace fyuu_rhi::opengl {
	/** @brief Owns one thread's shared WGL context and the drawable used to bind it. */
	struct WGLThreadContext {
		Window window;
		ManagedDeviceContext device_context;
		ManagedRenderingContext context;
		std::uint64_t generation;
	};
} // namespace fyuu_rhi::opengl

namespace {
	std::uint64_t NextInstanceGeneration() noexcept {
		static std::uint64_t generation = 0u;
		return ++generation;
	}

	constexpr int context_attributes[]{
	    WGL_CONTEXT_MAJOR_VERSION_ARB,
	    4,
	    WGL_CONTEXT_MINOR_VERSION_ARB,
	    3,
	    WGL_CONTEXT_PROFILE_MASK_ARB,
	    WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
#if !defined(NDEBUG)
	    WGL_CONTEXT_FLAGS_ARB,
	    WGL_CONTEXT_DEBUG_BIT_ARB,
#endif // !defined(NDEBUG)
	    0
	};

	thread_local std::optional<fyuu_rhi::opengl::WGLThreadContext>* s_scoped_thread_context = nullptr;

	std::optional<fyuu_rhi::opengl::WGLThreadContext>& CurrentThreadContextStorage() noexcept {
		if (s_scoped_thread_context) {
			return *s_scoped_thread_context;
		}
		thread_local std::optional<fyuu_rhi::opengl::WGLThreadContext> s_thread_context;
		return s_thread_context;
	}

	fyuu_rhi::opengl::Window CreateInstanceWindow() {
		static constexpr TCHAR class_name[] = TEXT("FyuuRHI.OpenGL.Instance");
		static std::once_flag registration;
		static ATOM atom;
		std::call_once(registration, []() {
			WNDCLASS description{
			    .style = CS_OWNDC,
			    .lpfnWndProc = DefWindowProc,
			    .hInstance = GetModuleHandle(nullptr),
			    .lpszClassName = class_name
			};
			atom = RegisterClass(&description);
			if (!atom) {
				throw std::system_error(
				    static_cast<int>(GetLastError()),
				    std::system_category(),
				    "Failed to register the OpenGL instance window class"
				);
			}
			static boost::scope::defer_guard unregister_class([]() noexcept {
				UnregisterClass(class_name, GetModuleHandle(nullptr));
			});
		});
		auto window = CreateWindowEx(
		    0u,
		    class_name,
		    TEXT("FyuuRHI OpenGL Instance"),
		    WS_POPUP,
		    0,
		    0,
		    1,
		    1,
		    nullptr,
		    nullptr,
		    GetModuleHandle(nullptr),
		    nullptr
		);
		if (!window) {
			throw std::system_error(
			    static_cast<int>(GetLastError()),
			    std::system_category(),
			    "Failed to create the OpenGL instance window"
			);
		}
		return fyuu_rhi::opengl::Window(window);
	}

	void ConfigurePixelFormat(HDC device_context) {
		PIXELFORMATDESCRIPTOR description{
		    .nSize = sizeof(PIXELFORMATDESCRIPTOR),
		    .nVersion = 1u,
		    .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER,
		    .iPixelType = PFD_TYPE_RGBA,
		    .cColorBits = 32u,
		    .cDepthBits = 24u,
		    .cStencilBits = 8u,
		    .iLayerType = PFD_MAIN_PLANE
		};
		auto format = ChoosePixelFormat(device_context, &description);
		if (!format || !SetPixelFormat(device_context, format, &description)) {
			throw std::runtime_error("Failed to configure the OpenGL pixel format");
		}
	}

	/** @brief Creates this thread's drawable and a context sharing with @p instance. */
	fyuu_rhi::opengl::WGLThreadContext CreateThreadContext(fyuu_rhi::opengl::WGL const* instance) {
		auto window = CreateInstanceWindow();
		auto native_device_context = GetDC(window.get());
		if (!native_device_context) {
			throw std::system_error(
			    static_cast<int>(GetLastError()),
			    std::system_category(),
			    "Failed to acquire the OpenGL thread device context"
			);
		}
		fyuu_rhi::opengl::ManagedDeviceContext device_context(
		    native_device_context,
		    fyuu_rhi::opengl::DeviceContextDeleter{window.get()}
		);
		/// @brief A shared context uses the root's exact pixel format, not a new choice.
		auto pixel_format = GetPixelFormat(instance->device_context.get());
		PIXELFORMATDESCRIPTOR description{};
		if (pixel_format == 0 ||
		    DescribePixelFormat(
		        instance->device_context.get(),
		        pixel_format,
		        sizeof(description),
		        &description
		    ) == 0 ||
		    !SetPixelFormat(native_device_context, pixel_format, &description)) {
			throw std::system_error(
			    static_cast<int>(GetLastError()),
			    std::system_category(),
			    "Failed to configure the shared WGL pixel format"
			);
		}
		auto native_context = wglCreateContextAttribsARB(
		    native_device_context,
		    instance->context.get(),
		    context_attributes
		);
		if (!native_context) {
			throw std::system_error(
			    static_cast<int>(GetLastError()),
			    std::system_category(),
			    "Failed to create the shared WGL context"
			);
		}
		fyuu_rhi::opengl::ManagedRenderingContext context(
		    native_context,
		    fyuu_rhi::opengl::RenderingContextDeleter{}
		);
		return {
		    std::move(window),
		    std::move(device_context),
		    std::move(context),
		    instance->generation
		};
	}

} // namespace

namespace fyuu_rhi {
	namespace opengl {
		/** @brief Keeps an RHI worker's WGL cleanup outside Windows thread detach. */
		class WGLThreadContextScope {
			std::optional<WGLThreadContext> m_context;
			std::optional<WGLThreadContext>* m_previous;

		public:
			WGLThreadContextScope() noexcept :
			    m_previous(std::exchange(s_scoped_thread_context, &m_context)) {
			}
			~WGLThreadContextScope() noexcept {
				s_scoped_thread_context = m_previous;
			}
		};

		void WindowDeleter::operator()(HWND window) const noexcept {
			DestroyWindow(window);
		}
		void DeviceContextDeleter::operator()(HDC device_context) const noexcept {
			(void)ReleaseDC(window, device_context);
		}
		void RenderingContextDeleter::operator()(HGLRC context) const noexcept {
			if (wglGetCurrentContext() == context) {
				(void)wglMakeCurrent(nullptr, nullptr);
			}
			(void)wglDeleteContext(context);
		}
	} // namespace opengl

	template <> struct CreateInstance<opengl::WGL> {
		/// @brief Diagnostics handed over to the created instance.
		fyuu_rhi::log::LoggerHandle log_handle;
		/// @brief Cache handed over to the created instance.
		fyuu_rhi::cache::CacheHandle cache_handle;

		opengl::WGL operator()() {
			auto window = CreateInstanceWindow();
			auto const native_device_context = GetDC(window.get());
			if (!native_device_context) {
				throw std::system_error(
				    static_cast<int>(GetLastError()),
				    std::system_category(),
				    "Failed to acquire the OpenGL instance device context"
				);
			}
			opengl::ManagedDeviceContext device_context(
			    native_device_context,
			    opengl::DeviceContextDeleter{window.get()}
			);
			ConfigurePixelFormat(device_context.get());
			auto context = [&]() {
				auto const native_bootstrap = wglCreateContext(device_context.get());
				if (!native_bootstrap) {
					throw std::runtime_error("Failed to create the OpenGL bootstrap context");
				}
				opengl::ManagedRenderingContext bootstrap(
				    native_bootstrap,
				    opengl::RenderingContextDeleter{}
				);
				if (!wglMakeCurrent(device_context.get(), bootstrap.get())) {
					throw std::runtime_error("Failed to bind the OpenGL bootstrap context");
				}
				if (!gladLoadWGL(device_context.get()) || !WGL_ARB_create_context) {
					throw std::runtime_error("WGL_ARB_create_context is unavailable");
				}
				auto const native_context =
				    wglCreateContextAttribsARB(device_context.get(), nullptr, context_attributes);
				if (!native_context) {
					throw std::runtime_error("Failed to create the OpenGL core context");
				}
				opengl::ManagedRenderingContext core(native_context, opengl::RenderingContextDeleter{});
				if (!wglMakeCurrent(device_context.get(), core.get())) {
					throw std::runtime_error("Failed to bind the OpenGL core context");
				}
				return core;
			}();
			opengl::InitializeOpenGL();
			GLint context_minor = 0;
			glGetIntegerv(GL_MINOR_VERSION, &context_minor);
			fyuu_rhi::opengl::AttachDebugOutput(log_handle.get());
			opengl::WGL result{
			    {std::move(log_handle), std::move(cache_handle), NextInstanceGeneration(),
			     opengl::WindowSystem::WGL},
			    std::move(window),
			    std::move(device_context),
			    std::move(context),
			    GetCurrentThreadId(),
			    static_cast<std::uint32_t>(context_minor)
			};
			/// @brief The root is never kept current after initialization.
			if (!wglMakeCurrent(nullptr, nullptr)) {
				throw std::system_error(
				    static_cast<int>(GetLastError()),
				    std::system_category(),
				    "Failed to detach the WGL sharing root"
				);
			}
			auto current = CreateThreadContext(&result);
			if (!wglMakeCurrent(current.device_context.get(), current.context.get())) {
				throw std::system_error(
				    static_cast<int>(GetLastError()),
				    std::system_category(),
				    "Failed to bind the WGL owner thread context"
				);
			}
			CurrentThreadContextStorage().emplace(std::move(current));
			return result;
		}
	};

	template <> struct ShareContextOnCurrentThread<opengl::WGL> {
		opengl::WGL const* instance;

		void operator()() const {
			if (wglGetCurrentContext() == instance->context.get()) {
				return;
			}
			auto& storage = CurrentThreadContextStorage();
			if (!storage || storage->generation != instance->generation) {
				(void)wglMakeCurrent(nullptr, nullptr);
				storage.reset();
				storage.emplace(CreateThreadContext(instance));
			}
			auto const& context = *storage;
			if (!wglMakeCurrent(context.device_context.get(), context.context.get())) {
				throw std::runtime_error("Failed to make the shared WGL context current");
			}
		}
	};

	template <> struct EnumeratePhysicalDevices<opengl::WGL> {
		opengl::WGL const* instance;

		std::vector<PhysicalDevice> operator()() const {
			std::vector<PhysicalDevice> physical_devices;
			physical_devices.emplace_back(
			    MakePhysicalDevice(
			        opengl::PhysicalDevice{instance->log.get(), instance->cache.get(), instance}
			    )
			);
			return physical_devices;
		}
	};

} // namespace fyuu_rhi
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__)
