module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <cstdlib>
#include <stdexcept>
#include <utility>

#include <set>
#include <vector>

#include <algorithm>
#include <functional>

#include <string>

#include <cerrno>

#include <cstdint>

#include <array>

#include <mutex>

#include <system_error>

#include <shared_mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <boost/scope/defer.hpp>
#include <boost/scope/scope_fail.hpp>
#include <glad/gl.h>
#if defined(_WIN32)
#include <Windows.h>
#include <glad/wgl.h>
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#if defined(__ANDROID__)
#include <dlfcn.h>
#else
#include <GL/glx.h>
#include <GL/glxext.h>
#endif // defined(__ANDROID__)
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :instance_dispatching;
import :cache_directory;
import :opengl_shared_handle;
import :opengl_instance;
import :opengl_utility;

#if !defined(NDEBUG)
namespace {
	void GLAD_API_PTR DebugCallback(
	    GLenum,
	    GLenum,
	    GLuint,
	    GLenum severity,
	    GLsizei length,
	    GLchar const* message,
	    void const* user
	) noexcept {
		using fyuu_rhi::log::Level;
		auto level = Level::Debug;
		switch (severity) {
			case GL_DEBUG_SEVERITY_HIGH:
				level = Level::Error;
				break;
			case GL_DEBUG_SEVERITY_MEDIUM:
				level = Level::Warning;
				break;
			case GL_DEBUG_SEVERITY_LOW:
				level = Level::Info;
				break;
		}
		auto const* sinks = static_cast<fyuu_rhi::opengl::SinkSystem const*>(user);
		sinks->WriteLog(level, std::string_view{message, static_cast<std::size_t>(length)});
	}
} // namespace

namespace fyuu_rhi::opengl {
	void BindDebugOutput(GladGLContext const& gl, SinkSystem const* sinks) {
		if (gl.VERSION_4_3 || gl.ES_VERSION_3_2 || gl.KHR_debug) {
			auto const Register =
			    gl.DebugMessageCallback ? gl.DebugMessageCallback : gl.DebugMessageCallbackKHR;
			if (Register) {
				gl.Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
				Register(DebugCallback, sinks);
				gl.Enable(GL_DEBUG_OUTPUT);
			}
		} else if (gl.ARB_debug_output && gl.DebugMessageCallbackARB) {
			gl.Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS_ARB);
			gl.DebugMessageCallbackARB(DebugCallback, sinks);
		}
	}
} // namespace fyuu_rhi::opengl
#endif // !defined(NDEBUG)

#if !defined(_WIN32)
namespace {
	class EGLErrorCategory final : public std::error_category {
	public:
		char const* name() const noexcept override {
			return "EGL";
		}

		std::string message(int error) const override {
			switch (error) {
				case EGL_NOT_INITIALIZED:
					return "EGL_NOT_INITIALIZED (the display connection is not initialized)";
				case EGL_BAD_ACCESS:
					return "EGL_BAD_ACCESS (the requested resource is inaccessible or in use)";
				case EGL_BAD_ALLOC:
					return "EGL_BAD_ALLOC (insufficient resources for the operation)";
				case EGL_BAD_ATTRIBUTE:
					return "EGL_BAD_ATTRIBUTE (invalid attribute or attribute value)";
				case EGL_BAD_CONFIG:
					return "EGL_BAD_CONFIG (invalid framebuffer configuration)";
				case EGL_BAD_CONTEXT:
					return "EGL_BAD_CONTEXT (invalid rendering context)";
				case EGL_BAD_CURRENT_SURFACE:
					return "EGL_BAD_CURRENT_SURFACE (the current surface is no longer valid)";
				case EGL_BAD_DISPLAY:
					return "EGL_BAD_DISPLAY (invalid display connection)";
				case EGL_BAD_MATCH:
					return "EGL_BAD_MATCH (the arguments are incompatible)";
				case EGL_BAD_NATIVE_PIXMAP:
					return "EGL_BAD_NATIVE_PIXMAP (invalid native pixmap)";
				case EGL_BAD_NATIVE_WINDOW:
					return "EGL_BAD_NATIVE_WINDOW (invalid native window)";
				case EGL_BAD_PARAMETER:
					return "EGL_BAD_PARAMETER (invalid parameter value)";
				case EGL_BAD_SURFACE:
					return "EGL_BAD_SURFACE (invalid drawing surface)";
				case EGL_CONTEXT_LOST:
					return "EGL_CONTEXT_LOST (the rendering context must be recreated)";
				default:
					return std::format("Unknown EGL error {}", error);
			}
		}
	};

	EGLErrorCategory const s_egl_category;

#if !defined(__ANDROID__)
	class GLXErrorCategory final : public std::error_category {
	public:
		char const* name() const noexcept override {
			return "GLX";
		}

		std::string message(int error) const override {
			return std::format("X11 protocol error {}", error);
		}
	};

	/** @brief Xlib dispatches errors while the calling thread holds the display lock. */
	thread_local Display* s_display{};
	thread_local unsigned long s_first_request{};
	thread_local XErrorEvent s_error{};
	std::mutex s_glx_mutex;
	std::mutex s_handler_mutex;
	XErrorHandler s_previous_handler{};

	int HandleXError(Display* display, XErrorEvent* event) noexcept {
		if (display == s_display && event->serial >= s_first_request) {
			if (!s_error.error_code) {
				s_error = *event;
			}
			return 0;
		}
		XErrorHandler Previous;
		{
			std::lock_guard lock(s_handler_mutex);
			Previous = s_previous_handler;
		}
		return Previous ? Previous(display, event) : 0;
	}

	/** @brief Capture X11 protocol errors only while the calling thread owns the display. */
	class GLXErrorScope final {
		std::lock_guard<std::mutex> m_lock{s_glx_mutex};

	public:
		explicit GLXErrorScope(Display* display) {
			XLockDisplay(display);
			s_first_request = XNextRequest(display);
			s_display = display;
			s_error = {};
			std::lock_guard lock(s_handler_mutex);
			s_previous_handler = XSetErrorHandler(HandleXError);
		}

		~GLXErrorScope() noexcept {
			XSetErrorHandler(s_previous_handler);
			XUnlockDisplay(std::exchange(s_display, nullptr));
		}

		void Check(
		    fyuu_rhi::opengl::GLXInstance const* instance,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const {
			XSync(s_display, False);
			if (s_error.error_code) {
				instance->LogAndThrow(s_error.error_code, operation, location);
			}
		}
	};
#endif // !defined(__ANDROID__)
} // namespace

namespace fyuu_rhi::opengl {
	std::error_category const& s_egl_error_category = s_egl_category;
#if !defined(__ANDROID__)
	std::error_category const& s_glx_error_category = GLXErrorCategory{};
#endif // !defined(__ANDROID__)
} // namespace fyuu_rhi::opengl
#endif // !defined(_WIN32)

namespace {
#if defined(_WIN32)
	void ThrowIfFailed(BOOL result) {
		if (!result) {
			auto const error = GetLastError();
			throw std::system_error(static_cast<int>(error), std::system_category());
		}
	}
#endif // defined(_WIN32)
} // namespace

namespace fyuu_rhi::opengl {
#if defined(_WIN32)
	void WGLContext::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		if (!Invoke) {
			throw std::invalid_argument("OpenGL context callback is empty");
		}
		auto const owner = *this;
		auto const context = owner.Get();
		if (!context) {
			throw std::logic_error("Cannot bind an empty OpenGL context");
		}
		auto const& header = owner.GetHeader();
		auto const previous_dc = wglGetCurrentDC();
		auto const previous = wglGetCurrentContext();
		if (!header.dc) {
			auto const& api = header.instance.GetDispatcher();
			auto const associated = api.GetCurrentAssociatedContextAMD();
			auto const Restore = [&api, associated, previous_dc, previous]() noexcept {
				if (associated) {
					return api.MakeAssociatedContextCurrentAMD(associated);
				}
				if (!api.MakeAssociatedContextCurrentAMD(nullptr)) {
					return FALSE;
				}
				return previous ? wglMakeCurrent(previous_dc, previous) : TRUE;
			};
			if (!api.MakeAssociatedContextCurrentAMD(context)) {
				header.instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "wglMakeAssociatedContextCurrentAMD");
			}
			boost::scope::scope_fail restore{Restore};
			Invoke();
			restore.set_active(false);
			if (!Restore()) {
				header.instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "WGL context restoration");
			}
			return;
		}
		auto const Restore = [previous_dc, previous]() noexcept {
			return wglMakeCurrent(previous_dc, previous);
		};
		boost::scope::scope_fail restore{Restore};
		if (!wglMakeCurrent(header.dc, context)) {
			header.instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "wglMakeCurrent");
		}
		Invoke();
		if (!Restore()) {
			header.instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "WGL context restoration");
		}
	}
#else
	void SharedEGLContext::WithCurrent(std::move_only_function<void()>&& Invoke) const {
#if defined(__ANDROID__)
		constexpr auto api = EGL_OPENGL_ES_API;
#else
		constexpr auto api = EGL_OPENGL_API;
#endif
		if (!Invoke) {
			throw std::invalid_argument("OpenGL context callback is empty");
		}
		auto const owner = *this;
		auto const context = owner.Get();
		if (!context) {
			throw std::logic_error("Cannot bind an empty OpenGL context");
		}
		auto const& header = owner.GetHeader();
		auto const previous_api = eglQueryAPI();
		if (!eglBindAPI(api)) {
			header.instance.LogAndThrow(eglGetError(), "eglBindAPI");
		}
		boost::scope::scope_fail restore_api{[previous_api]() noexcept {
			(void)eglBindAPI(previous_api);
		}};
		auto const previous_display = eglGetCurrentDisplay();
		auto const previous = eglGetCurrentContext();
		auto const draw = eglGetCurrentSurface(EGL_DRAW);
		auto const read = eglGetCurrentSurface(EGL_READ);
		auto const Restore = [target = previous ? previous_display : header.display,
		                      draw,
		                      read,
		                      previous]() noexcept {
			return eglMakeCurrent(target, draw, read, previous);
		};
		if (!eglMakeCurrent(header.display, header.surface, header.surface, context)) {
			header.instance.LogAndThrow(eglGetError(), "eglMakeCurrent");
		}
		boost::scope::scope_fail restore{Restore};
		Invoke();
		if (!Restore()) {
			header.instance.LogAndThrow(eglGetError(), "eglMakeCurrent");
		}
		restore.set_active(false);
		if (!eglBindAPI(previous_api)) {
			header.instance.LogAndThrow(eglGetError(), "eglBindAPI");
		}
	}

#if !defined(__ANDROID__)
	void SharedGLXContext::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		if (!Invoke) {
			throw std::invalid_argument("OpenGL context callback is empty");
		}
		auto const owner = *this;
		auto const context = owner.Get();
		if (!context) {
			throw std::logic_error("Cannot bind an empty OpenGL context");
		}
		auto const& header = owner.GetHeader();
		auto* display = header.instance.Get();
		auto* previous_display = glXGetCurrentDisplay();
		auto const previous = glXGetCurrentContext();
		auto const draw = glXGetCurrentDrawable();
		auto const read = glXGetCurrentReadDrawable();
		auto* target = previous ? previous_display : display;
		if (!header.pbuffer) {
			auto const& api = header.instance.GetDispatcher();
			auto const associated = api.GetCurrentAssociatedContextAMD();
			auto const Restore = [&api, associated, target, draw, read, previous]() noexcept {
				if (associated) {
					return api.MakeAssociatedContextCurrentAMD(associated);
				}
				if (!api.MakeAssociatedContextCurrentAMD(nullptr)) {
					return False;
				}
				return previous ? glXMakeContextCurrent(target, draw, read, previous) : True;
			};
			{
				GLXErrorScope errors{display};
				auto const bound = api.MakeAssociatedContextCurrentAMD(context);
				errors.Check(&header.instance, "glXMakeAssociatedContextCurrentAMD");
				if (!bound) {
					throw std::runtime_error("glXMakeAssociatedContextCurrentAMD returned False");
				}
			}
			boost::scope::scope_fail restore{Restore};
			Invoke();
			restore.set_active(false);
			GLXErrorScope errors{target};
			auto const restored = Restore();
			errors.Check(&header.instance, "GLX context restoration");
			if (!restored) {
				throw std::runtime_error("GLX could not restore the previous context");
			}
			return;
		}
		{
			GLXErrorScope errors{display};
			auto const bound =
			    glXMakeContextCurrent(display, header.pbuffer, header.pbuffer, context);
			errors.Check(&header.instance, "glXMakeContextCurrent");
			if (!bound) {
				throw std::runtime_error(
				    std::format(
				        "glXMakeContextCurrent returned False for context={}, pbuffer={:#x}, "
				        "current={}",
				        static_cast<void*>(context),
				        header.pbuffer,
				        static_cast<void*>(glXGetCurrentContext())
				    )
				);
			}
		}
		boost::scope::scope_fail restore{[&header, target, draw, read, previous]() noexcept {
			try {
				GLXErrorScope errors{target};
				(void)glXMakeContextCurrent(target, draw, read, previous);
				errors.Check(&header.instance, "glXMakeContextCurrent");
			} catch (...) {
				/** @brief Preserve the exception from the user callback. */
			}
		}};
		Invoke();
		restore.set_active(false);
		GLXErrorScope errors{target};
		auto const restored = glXMakeContextCurrent(target, draw, read, previous);
		errors.Check(&header.instance, "glXMakeContextCurrent");
		if (!restored) {
			throw std::runtime_error(
			    std::format(
			        "glXMakeContextCurrent returned False restoring context={}, draw={:#x}, "
			        "read={:#x}, current={}",
			        static_cast<void*>(previous),
			        draw,
			        read,
			        static_cast<void*>(glXGetCurrentContext())
			    )
			);
		}
	}

	void SharedContext::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		std::visit(
		    [&Invoke](auto const& owner) {
			    owner.WithCurrent(std::move(Invoke));
		    },
		    native
		);
	}
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)

#if defined(_WIN32)
	void WGLInstanceHeader::InternalDestroy(WGLInstanceHeader const& header, HWND window) noexcept {
		(void)ReleaseDC(window, header.dc);
		(void)DestroyWindow(window);
	}

	void WGLContextHeader::InternalDestroy(WGLContextHeader const& header, HGLRC context) noexcept {
		auto const& api = header.instance.GetDispatcher();
		if (!header.dc) {
			(void)api.DeleteAssociatedContextAMD(context);
			return;
		}
		(void)wglDeleteContext(context);
		if (header.pbuffer) {
			(void)api.ReleasePbufferDCARB(header.pbuffer, header.dc);
			(void)api.DestroyPbufferARB(header.pbuffer);
		} else {
			(void)api.DeleteDCNV(header.dc);
		}
	}
#else
	void EGLInstanceHeader::InternalDestroy(EGLInstanceHeader const&, EGLDisplay) noexcept {
		/** @brief The host may share the default EGL display. */
	}

	void EGLContextHeader::InternalDestroy(
	    EGLContextHeader const& header,
	    EGLContext context
	) noexcept {
		(void)eglDestroyContext(header.display, context);
		(void)eglDestroySurface(header.display, header.surface);
	}

#if !defined(__ANDROID__)
	void GLXInstanceHeader::InternalDestroy(GLXInstanceHeader const&, Display* display) noexcept {
		(void)XCloseDisplay(display);
	}

	void GLXContextHeader::InternalDestroy(
	    GLXContextHeader const& header,
	    GLXContext context
	) noexcept {
		if (!header.pbuffer) {
			(void)header.instance.GetDispatcher().DeleteAssociatedContextAMD(context);
			return;
		}
		auto* display = header.instance.Get();
		glXDestroyContext(display, context);
		glXDestroyPbuffer(display, header.pbuffer);
	}
#endif
#endif

	Instance CreateInstance(InstanceDescriptor const& descriptor) {
		auto cache_directory = cache::PrepareCacheDirectory(descriptor);
#if defined(_WIN32)
		auto const module_handle = GetModuleHandle(nullptr);
		static std::once_flag s_registration;
		std::call_once(s_registration, [module_handle] {
			WNDCLASS const window_class{
			    .style = CS_OWNDC,
			    .lpfnWndProc = DefWindowProc,
			    .hInstance = module_handle,
			    .lpszClassName = s_class_name
			};
			if (!RegisterClass(&window_class)) {
				auto const error = GetLastError();
				if (error == ERROR_CLASS_ALREADY_EXISTS) {
					return;
				}
				throw std::system_error(static_cast<int>(error), std::system_category());
			}
			static boost::scope::defer_guard s_unregister_class{[module_handle]() noexcept {
				(void)UnregisterClass(s_class_name, module_handle);
			}};
		});
		auto const window = CreateWindowEx(
		    0,
		    s_class_name,
		    TEXT(""),
		    WS_POPUP,
		    0,
		    0,
		    1,
		    1,
		    nullptr,
		    nullptr,
		    module_handle,
		    nullptr
		);
		if (!window) {
			auto const error = GetLastError();
			throw std::system_error(static_cast<int>(error), std::system_category());
		}
		boost::scope::scope_fail destroy_window{[window]() noexcept {
			(void)DestroyWindow(window);
		}};
		SetLastError(ERROR_SUCCESS);
		auto const dc = GetDC(window);
		if (!dc) {
			auto const error = GetLastError();
			throw std::system_error(
			    error == ERROR_SUCCESS ? ERROR_GEN_FAILURE : static_cast<int>(error),
			    std::system_category()
			);
		}
		boost::scope::scope_fail release_dc{[window, dc]() noexcept {
			(void)ReleaseDC(window, dc);
		}};
		PIXELFORMATDESCRIPTOR const format{
		    .nSize = sizeof(PIXELFORMATDESCRIPTOR),
		    .nVersion = 1,
		    .dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL,
		    .iPixelType = PFD_TYPE_RGBA,
		    .cColorBits = 32
		};
		auto const pixel_format = ChoosePixelFormat(dc, &format);
		if (pixel_format == 0) {
			auto const error = GetLastError();
			throw std::system_error(static_cast<int>(error), std::system_category());
		}
		ThrowIfFailed(SetPixelFormat(dc, pixel_format, &format));
		auto const bootstrap = wglCreateContext(dc);
		if (!bootstrap) {
			auto const error = GetLastError();
			throw std::system_error(static_cast<int>(error), std::system_category());
		}
		boost::scope::defer_guard delete_bootstrap{[bootstrap]() noexcept {
			(void)wglDeleteContext(bootstrap);
		}};
		auto const previous_dc = wglGetCurrentDC();
		auto const previous = wglGetCurrentContext();
		auto const Restore = [previous_dc, previous]() noexcept {
			return wglMakeCurrent(previous_dc, previous);
		};
		boost::scope::scope_fail restore_bootstrap{Restore};
		ThrowIfFailed(wglMakeCurrent(dc, bootstrap));
		auto const Resolve = [](char const* name) noexcept -> PROC {
			auto const address = wglGetProcAddress(name);
			auto const value = reinterpret_cast<UINT_PTR>(address);
			return value <= 3 || value == static_cast<UINT_PTR>(-1) ? nullptr : address;
		};
		auto const ChoosePixelFormatARB =
		    reinterpret_cast<PFNWGLCHOOSEPIXELFORMATARBPROC>(Resolve("wglChoosePixelFormatARB"));
		auto const CreatePbufferARB =
		    reinterpret_cast<PFNWGLCREATEPBUFFERARBPROC>(Resolve("wglCreatePbufferARB"));
		auto const GetPbufferDCARB =
		    reinterpret_cast<PFNWGLGETPBUFFERDCARBPROC>(Resolve("wglGetPbufferDCARB"));
		auto const ReleasePbufferDCARB =
		    reinterpret_cast<PFNWGLRELEASEPBUFFERDCARBPROC>(Resolve("wglReleasePbufferDCARB"));
		auto const DestroyPbufferARB =
		    reinterpret_cast<PFNWGLDESTROYPBUFFERARBPROC>(Resolve("wglDestroyPbufferARB"));
		WGLInstance owner{
		    window,
		    std::move(cache_directory),
		    dc,
		    WGLDispatcher{
		        reinterpret_cast<PFNWGLGETEXTENSIONSSTRINGARBPROC>(
		            Resolve("wglGetExtensionsStringARB")
		        ),
		        reinterpret_cast<PFNWGLGETEXTENSIONSSTRINGEXTPROC>(
		            Resolve("wglGetExtensionsStringEXT")
		        ),
		        ChoosePixelFormatARB,
		        reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
		            Resolve("wglCreateContextAttribsARB")
		        ),
		        CreatePbufferARB,
		        GetPbufferDCARB,
		        ReleasePbufferDCARB,
		        DestroyPbufferARB,
		        reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(Resolve("wglSwapIntervalEXT")),
		        reinterpret_cast<PFNWGLENUMGPUSNVPROC>(Resolve("wglEnumGpusNV")),
		        reinterpret_cast<PFNWGLCREATEAFFINITYDCNVPROC>(Resolve("wglCreateAffinityDCNV")),
		        reinterpret_cast<PFNWGLDELETEDCNVPROC>(Resolve("wglDeleteDCNV")),
		        reinterpret_cast<PFNWGLGETGPUIDSAMDPROC>(Resolve("wglGetGPUIDsAMD")),
		        reinterpret_cast<PFNWGLCREATEASSOCIATEDCONTEXTAMDPROC>(
		            Resolve("wglCreateAssociatedContextAMD")
		        ),
		        reinterpret_cast<PFNWGLCREATEASSOCIATEDCONTEXTATTRIBSAMDPROC>(
		            Resolve("wglCreateAssociatedContextAttribsAMD")
		        ),
		        reinterpret_cast<PFNWGLGETCURRENTASSOCIATEDCONTEXTAMDPROC>(
		            Resolve("wglGetCurrentAssociatedContextAMD")
		        ),
		        reinterpret_cast<PFNWGLMAKEASSOCIATEDCONTEXTCURRENTAMDPROC>(
		            Resolve("wglMakeAssociatedContextCurrentAMD")
		        ),
		        reinterpret_cast<PFNWGLDELETEASSOCIATEDCONTEXTAMDPROC>(
		            Resolve("wglDeleteAssociatedContextAMD")
		        )
		    }
		};
		release_dc.set_active(false);
		destroy_window.set_active(false);
		ThrowIfFailed(Restore());
		restore_bootstrap.set_active(false);
		owner.GetSinkSystem().Rebind(descriptor.sinks);
		return owner;
#else
#if !defined(__ANDROID__)
		if (std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY")) {
			if (!XInitThreads()) {
				throw std::runtime_error("Failed to initialize Xlib threading");
			}
			errno = 0;
			auto* display = XOpenDisplay(nullptr);
			if (!display) {
				auto const error = errno;
				throw std::system_error(
				    error ? error : ENODEV,
				    std::generic_category(),
				    XDisplayName(nullptr)
				);
			}
			boost::scope::scope_fail close_display{[display]() noexcept {
				(void)XCloseDisplay(display);
			}};
			auto const Resolve = [](char const* name) noexcept {
				return glXGetProcAddressARB(reinterpret_cast<GLubyte const*>(name));
			};
			GLXInstance owner{
			    display,
			    std::move(cache_directory),
			    GLXDispatcher{
			        &glXQueryVersion,
			        reinterpret_cast<PFNGLXCREATECONTEXTATTRIBSARBPROC>(
			            Resolve("glXCreateContextAttribsARB")
			        ),
			        reinterpret_cast<PFNGLXSWAPINTERVALEXTPROC>(Resolve("glXSwapIntervalEXT")),
			        reinterpret_cast<PFNGLXQUERYRENDERERINTEGERMESAPROC>(
			            Resolve("glXQueryRendererIntegerMESA")
			        ),
			        reinterpret_cast<PFNGLXQUERYRENDERERSTRINGMESAPROC>(
			            Resolve("glXQueryRendererStringMESA")
			        ),
			        reinterpret_cast<PFNGLXGETGPUIDSAMDPROC>(Resolve("glXGetGPUIDsAMD")),
			        reinterpret_cast<PFNGLXCREATEASSOCIATEDCONTEXTAMDPROC>(
			            Resolve("glXCreateAssociatedContextAMD")
			        ),
			        reinterpret_cast<PFNGLXCREATEASSOCIATEDCONTEXTATTRIBSAMDPROC>(
			            Resolve("glXCreateAssociatedContextAttribsAMD")
			        ),
			        reinterpret_cast<PFNGLXGETCURRENTASSOCIATEDCONTEXTAMDPROC>(
			            Resolve("glXGetCurrentAssociatedContextAMD")
			        ),
			        reinterpret_cast<PFNGLXMAKEASSOCIATEDCONTEXTCURRENTAMDPROC>(
			            Resolve("glXMakeAssociatedContextCurrentAMD")
			        ),
			        reinterpret_cast<PFNGLXDELETEASSOCIATEDCONTEXTAMDPROC>(
			            Resolve("glXDeleteAssociatedContextAMD")
			        )
			    }
			};
			close_display.set_active(false);
			owner.GetSinkSystem().Rebind(descriptor.sinks);
			return LinuxInstance{std::move(owner)};
		}
#endif
		/** @brief The default EGL display can also be in use by the host application. */
		(void)eglGetError();
#if defined(__ANDROID__)
		auto const display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
#else
		auto const display = std::getenv("DISPLAY") ?
		    eglGetPlatformDisplay(EGL_PLATFORM_X11_EXT, EGL_DEFAULT_DISPLAY, nullptr) :
		    eglGetDisplay(EGL_DEFAULT_DISPLAY);
#endif
		if (display == EGL_NO_DISPLAY) {
			auto const error = eglGetError();
			if (error != EGL_SUCCESS) {
				throw std::system_error(error, s_egl_category);
			}
			throw std::runtime_error("Cannot acquire the default EGL display");
		}
		auto const Resolve = [](char const* name) noexcept -> GLADapiproc {
#if defined(__ANDROID__)
			if (auto* address = dlsym(RTLD_DEFAULT, name)) {
				return reinterpret_cast<GLADapiproc>(address);
			}
#endif
			return reinterpret_cast<GLADapiproc>(eglGetProcAddress(name));
		};
		EGLInstance owner{
		    display,
		    std::move(cache_directory),
		    EGLDispatcher{
		        &eglGetDisplay,
		        reinterpret_cast<PFNEGLQUERYDEVICESEXTPROC>(Resolve("eglQueryDevicesEXT")),
		        reinterpret_cast<PFNEGLQUERYDEVICESTRINGEXTPROC>(
		            Resolve("eglQueryDeviceStringEXT")
		        ),
		        reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
		            Resolve("eglGetPlatformDisplayEXT")
		        ),
		        reinterpret_cast<PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC>(
		            Resolve("eglCreatePlatformWindowSurfaceEXT")
		        ),
		        reinterpret_cast<PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC>(
		            Resolve("eglSwapBuffersWithDamageKHR")
		        )
		    }
		};
		owner.GetSinkSystem().Rebind(descriptor.sinks);
#if defined(__ANDROID__)
		return owner;
#else
		return LinuxInstance{std::move(owner)};
#endif
#endif
	}
} // namespace fyuu_rhi::opengl

namespace {
#if defined(_WIN32)
	[[nodiscard]] fyuu_rhi::opengl::WGLContext CreateContext(
	    fyuu_rhi::opengl::WGLInstance const& instance,
	    HGPUNV gpu
	) {
		auto const& api = instance.GetDispatcher();
		HGPUNV const mask[]{gpu, nullptr};
		auto const dc = api.CreateAffinityDCNV(mask);
		if (!dc) {
			instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "wglCreateAffinityDCNV");
		}
		boost::scope::scope_fail release{[&api, dc]() noexcept {
			(void)api.DeleteDCNV(dc);
		}};
		PIXELFORMATDESCRIPTOR const format{
		    .nSize = sizeof(PIXELFORMATDESCRIPTOR),
		    .nVersion = 1,
		    .dwFlags = PFD_SUPPORT_OPENGL,
		    .iPixelType = PFD_TYPE_RGBA,
		    .cColorBits = 32
		};
		auto const selected = ChoosePixelFormat(dc, &format);
		if (!selected) {
			instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "ChoosePixelFormat");
		}
		if (!SetPixelFormat(dc, selected, &format)) {
			instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "SetPixelFormat");
		}
		auto const context = wglCreateContext(dc);
		if (!context) {
			instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "wglCreateContext");
		}
		boost::scope::scope_fail destroy{[context]() noexcept {
			(void)wglDeleteContext(context);
		}};
		fyuu_rhi::opengl::WGLContext query{context, instance, dc, nullptr};
		destroy.set_active(false);
		release.set_active(false);
		return query;
	}

	[[nodiscard]] fyuu_rhi::opengl::WGLContext CreateContext(
	    fyuu_rhi::opengl::WGLInstance const& instance,
	    UINT id
	) {
		auto const& api = instance.GetDispatcher();
		auto const context = api.CreateAssociatedContextAMD(id);
		if (!context) {
			instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "wglCreateAssociatedContextAMD");
		}
		boost::scope::scope_fail destroy{[&api, context]() noexcept {
			(void)api.DeleteAssociatedContextAMD(context);
		}};
		fyuu_rhi::opengl::WGLContext query{context, instance, nullptr, nullptr};
		destroy.set_active(false);
		return query;
	}

	[[nodiscard]] fyuu_rhi::opengl::WGLContext CreateContext(
	    fyuu_rhi::opengl::WGLInstance const& instance,
	    std::monostate
	) {
		auto const& api = instance.GetDispatcher();
		auto const instance_dc = instance.GetDeviceContext();
		if (!api.ChoosePixelFormatARB || !api.CreatePbufferARB || !api.GetPbufferDCARB ||
		    !api.ReleasePbufferDCARB || !api.DestroyPbufferARB) {
			std::runtime_error const failure("WGL pbuffer support is unavailable");
			instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		constexpr int attributes[]{
		    WGL_DRAW_TO_PBUFFER_ARB,
		    TRUE,
		    WGL_SUPPORT_OPENGL_ARB,
		    TRUE,
		    WGL_PIXEL_TYPE_ARB,
		    WGL_TYPE_RGBA_ARB,
		    WGL_COLOR_BITS_ARB,
		    32,
		    0
		};
		int selected{};
		UINT count{};
		if (!api.ChoosePixelFormatARB(instance_dc, attributes, nullptr, 1, &selected, &count)) {
			instance.LogAndThrow(HRESULT_FROM_WIN32(GetLastError()), "wglChoosePixelFormatARB");
		}
		if (!count) {
			std::runtime_error const failure("No compatible WGL pbuffer format");
			instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		auto const buffer = api.CreatePbufferARB(instance_dc, selected, 1, 1, nullptr);
		if (!buffer) {
			auto const error = GetLastError();
			instance.LogAndThrow(HRESULT_FROM_WIN32(error), "wglCreatePbufferARB");
		}
		boost::scope::scope_fail destroy_buffer{[buffer, &api]() noexcept {
			(void)api.DestroyPbufferARB(buffer);
		}};
		auto const drawable = api.GetPbufferDCARB(buffer);
		if (!drawable) {
			auto const error = GetLastError();
			instance.LogAndThrow(HRESULT_FROM_WIN32(error), "wglGetPbufferDCARB");
		}
		boost::scope::scope_fail release_buffer{[buffer, drawable, &api]() noexcept {
			(void)api.ReleasePbufferDCARB(buffer, drawable);
		}};
		auto const context = wglCreateContext(drawable);
		if (!context) {
			auto const error = GetLastError();
			instance.LogAndThrow(HRESULT_FROM_WIN32(error), "wglCreateContext");
		}
		boost::scope::scope_fail destroy_context{[context]() noexcept {
			(void)wglDeleteContext(context);
		}};
		fyuu_rhi::opengl::WGLContext query{context, instance, drawable, buffer};
		destroy_context.set_active(false);
		release_buffer.set_active(false);
		destroy_buffer.set_active(false);
		return query;
	}

	std::vector<fyuu_rhi::opengl::WGLPhysicalDevice> EnumerateDevices(
	    fyuu_rhi::opengl::WGLInstance const& instance
	) {
		std::vector<fyuu_rhi::opengl::WGLPhysicalDevice> devices;
		if (!instance.Get()) {
			throw std::logic_error("Cannot enumerate an empty WGL instance");
		}
		auto const& api = instance.GetDispatcher();
		auto const instance_dc = instance.GetDeviceContext();
		auto const* extensions = api.GetExtensionsStringARB ?
		    api.GetExtensionsStringARB(instance_dc) :
		    (api.GetExtensionsStringEXT ? api.GetExtensionsStringEXT() : nullptr);
		auto const Supports = [extensions](std::string_view name) {
			return extensions &&
			    std::format(" {} ", extensions).contains(std::format(" {} ", name));
		};

		if (Supports("WGL_NV_gpu_affinity") && api.EnumGpusNV && api.CreateAffinityDCNV &&
		    api.DeleteDCNV) {
			for (UINT index = 0;; ++index) {
				HGPUNV gpu{};
				SetLastError(ERROR_SUCCESS);
				if (!api.EnumGpusNV(index, &gpu)) {
					auto const error = GetLastError();
					if (error != ERROR_SUCCESS && error != ERROR_NO_MORE_ITEMS) {
						instance.LogAndThrow(HRESULT_FROM_WIN32(error), "wglEnumGpusNV");
					}
					break;
				}
				devices.push_back({CreateContext(instance, gpu), gpu});
			}
		}
		if (Supports("WGL_AMD_gpu_association") && api.GetGPUIDsAMD &&
		    api.CreateAssociatedContextAMD && api.DeleteAssociatedContextAMD &&
		    api.GetCurrentAssociatedContextAMD && api.MakeAssociatedContextCurrentAMD) {
			std::vector<UINT> ids(api.GetGPUIDsAMD(0, nullptr));
			if (!ids.empty()) {
				ids.resize(api.GetGPUIDsAMD(static_cast<UINT>(ids.size()), ids.data()));
			}
			for (auto id : ids) {
				devices.push_back({CreateContext(instance, id), id});
			}
		}
		devices.push_back({CreateContext(instance, std::monostate{}), std::monostate{}});
		return devices;
	}
#else
	[[nodiscard]] fyuu_rhi::opengl::SharedEGLContext CreateContext(
	    fyuu_rhi::opengl::EGLInstance const& instance,
	    EGLDeviceEXT id
	) {
		auto const& platform = instance.GetDispatcher();
		auto const display = id ?
		    platform.GetPlatformDisplayEXT(EGL_PLATFORM_DEVICE_EXT, id, nullptr) :
		    instance.Get();
		if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
			(void)eglGetError();
			return {};
		}
		auto const previous_api = eglQueryAPI();
#if defined(__ANDROID__)
		constexpr auto api = EGL_OPENGL_ES_API;
		constexpr auto renderable = EGL_OPENGL_ES3_BIT_KHR;
		constexpr EGLint context_attributes[]{EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
#else
		constexpr auto api = EGL_OPENGL_API;
		constexpr auto renderable = EGL_OPENGL_BIT;
		constexpr EGLint context_attributes[]{EGL_NONE};
#endif
		if (!eglBindAPI(api)) {
			instance.LogAndThrow(eglGetError(), "eglBindAPI");
		}
		boost::scope::scope_fail restore_api{[previous_api]() noexcept {
			(void)eglBindAPI(previous_api);
		}};
		EGLint const attributes[]{
		    EGL_SURFACE_TYPE,
#if defined(__ANDROID__)
		    EGL_PBUFFER_BIT,
#else
		    EGL_PBUFFER_BIT | (!id && std::getenv("DISPLAY") ? EGL_WINDOW_BIT : 0),
#endif
		    EGL_RENDERABLE_TYPE,
		    renderable,
		    EGL_NONE
		};
		EGLConfig config{};
		EGLint count{};
		if (!eglChooseConfig(display, attributes, &config, 1, &count)) {
			instance.LogAndThrow(eglGetError(), "eglChooseConfig");
		}
		if (!count) {
			if (!eglBindAPI(previous_api)) {
				instance.LogAndThrow(eglGetError(), "eglBindAPI");
			}
			return {};
		}
		constexpr EGLint size[]{EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
		auto const surface = eglCreatePbufferSurface(display, config, size);
		if (surface == EGL_NO_SURFACE) {
			instance.LogAndThrow(eglGetError(), "eglCreatePbufferSurface");
		}
		boost::scope::scope_fail destroy_surface{[display, surface]() noexcept {
			(void)eglDestroySurface(display, surface);
		}};
		auto const context = eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
		if (context == EGL_NO_CONTEXT) {
			instance.LogAndThrow(eglGetError(), "eglCreateContext");
		}
		boost::scope::scope_fail destroy_context{[display, context]() noexcept {
			(void)eglDestroyContext(display, context);
		}};
		fyuu_rhi::opengl::SharedEGLContext query{context, instance, display, surface};
		destroy_context.set_active(false);
		destroy_surface.set_active(false);
		if (!eglBindAPI(previous_api)) {
			instance.LogAndThrow(eglGetError(), "eglBindAPI");
		}
		restore_api.set_active(false);
		return query;
	}

#if defined(__ANDROID__)
	std::vector<fyuu_rhi::opengl::EGLPhysicalDevice> EnumerateDevices(
	    fyuu_rhi::opengl::EGLInstance const& instance
	) {
		std::vector<fyuu_rhi::opengl::EGLPhysicalDevice> devices;
#else
	std::vector<fyuu_rhi::opengl::LinuxPhysicalDevice> EnumerateDevices(
	    fyuu_rhi::opengl::EGLInstance const& instance
	) {
		std::vector<fyuu_rhi::opengl::LinuxPhysicalDevice> devices;
#endif
		if (!instance.Get()) {
			throw std::logic_error("Cannot enumerate an empty EGL instance");
		}
		auto const& platform = instance.GetDispatcher();
		auto const* extensions = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
		auto const Supports = [extensions](std::string_view name) {
			return extensions &&
			    std::format(" {} ", extensions).contains(std::format(" {} ", name));
		};
		std::vector<EGLDeviceEXT> ids;
		if (platform.QueryDevicesEXT && platform.GetPlatformDisplayEXT &&
		    Supports("EGL_EXT_platform_device") &&
		    (Supports("EGL_EXT_device_enumeration") || Supports("EGL_EXT_device_base"))) {
			EGLint count{};
			if (!platform.QueryDevicesEXT(0, nullptr, &count)) {
				instance.LogAndThrow(eglGetError(), "eglQueryDevicesEXT");
			}
			if (count > 0) {
				ids.resize(static_cast<std::size_t>(count));
				if (!platform.QueryDevicesEXT(count, ids.data(), &count)) {
					instance.LogAndThrow(eglGetError(), "eglQueryDevicesEXT");
				}
				ids.resize(static_cast<std::size_t>(count));
			}
		}
#if !defined(__ANDROID__)
		/** @brief Prefer the X11 display before deduplicating GPUs by UUID. */
		if (std::getenv("DISPLAY")) {
			ids.insert(ids.begin(), EGL_NO_DEVICE_EXT);
		}
#endif
		if (ids.empty()) {
			ids.push_back(EGL_NO_DEVICE_EXT);
		}
		for (auto id : ids) {
			auto query = CreateContext(instance, id);
			if (!query) {
				continue;
			}
#if defined(__ANDROID__)
			devices.push_back({std::move(query), id});
#else
			devices.push_back({fyuu_rhi::opengl::SharedContext{std::move(query)}, id});
#endif
		}
		return devices;
	}

#if !defined(__ANDROID__)
	[[nodiscard]] fyuu_rhi::opengl::SharedGLXContext CreateContext(
	    fyuu_rhi::opengl::GLXInstance const& instance,
	    unsigned int id
	) {
		auto const& api = instance.GetDispatcher();
		GLXErrorScope errors{instance.Get()};
		auto const context = api.CreateAssociatedContextAMD(id, nullptr);
		errors.Check(&instance, "glXCreateAssociatedContextAMD");
		if (!context) {
			return {};
		}
		boost::scope::scope_fail destroy{[&api, context]() noexcept {
			(void)api.DeleteAssociatedContextAMD(context);
		}};
		fyuu_rhi::opengl::SharedGLXContext query{context, instance, GLXPbuffer{}};
		destroy.set_active(false);
		return query;
	}

	[[nodiscard]] fyuu_rhi::opengl::SharedGLXContext CreateContext(
	    fyuu_rhi::opengl::GLXInstance const& instance,
	    int screen
	) {
		auto* display = instance.Get();
		GLXFBConfig config;
		GLXPbuffer buffer;
		{
			GLXErrorScope errors{display};
			int major{}, minor{};
			auto const available = glXQueryVersion(display, &major, &minor);
			errors.Check(&instance, "glXQueryVersion");
			if (!available) {
				int error_base{}, event_base{};
				auto const supported = glXQueryExtension(display, &error_base, &event_base);
				errors.Check(&instance, "glXQueryExtension");
				if (!supported) {
					std::runtime_error const failure(
					        std::format("X server {} does not expose GLX", XDisplayString(display))
					    );
					instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
					throw failure;
				}
				std::runtime_error const failure(
				        std::format(
				            "X server {} advertises GLX but glXQueryVersion returned False",
				            XDisplayString(display)
				        )
				    );
				instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			if (major < 1 || (major == 1 && minor < 3)) {
				std::runtime_error const failure(
				        std::format("GLX {}.{} lacks GLX 1.3 pbuffer support", major, minor)
				    );
				instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			constexpr int attributes[]{
			    GLX_DRAWABLE_TYPE,
			    GLX_PBUFFER_BIT | GLX_WINDOW_BIT,
			    GLX_DOUBLEBUFFER,
			    True,
			    GLX_RENDER_TYPE,
			    GLX_RGBA_BIT,
			    None
			};
			int count{};
			auto* configs = glXChooseFBConfig(display, screen, attributes, &count);
			boost::scope::defer_guard free_configs{[configs]() noexcept {
				if (configs) {
					(void)XFree(configs);
				}
			}};
			errors.Check(&instance, "glXChooseFBConfig");
			if (!configs || count == 0) {
				return {};
			}
			config = configs[0];
			constexpr int size[]{GLX_PBUFFER_WIDTH, 1, GLX_PBUFFER_HEIGHT, 1, None};
			buffer = glXCreatePbuffer(display, config, size);
			errors.Check(&instance, "glXCreatePbuffer");
			if (!buffer) {
				std::runtime_error const failure(
				        std::format(
				            "glXCreatePbuffer returned None for FBConfig {} on {}",
				            static_cast<void*>(config),
				            XDisplayString(display)
				        )
				    );
				instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
		}
		boost::scope::scope_fail destroy_buffer{[display, buffer]() noexcept {
			glXDestroyPbuffer(display, buffer);
		}};
		GLXContext context;
		{
			GLXErrorScope errors{display};
			context = glXCreateNewContext(display, config, GLX_RGBA_TYPE, nullptr, True);
			errors.Check(&instance, "glXCreateNewContext");
		}
		if (!context) {
			std::runtime_error const failure(
			        std::format(
			            "glXCreateNewContext returned null for FBConfig {} on {}",
			            static_cast<void*>(config),
			            XDisplayString(display)
			        )
			    );
			instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		boost::scope::scope_fail destroy_context{[display, context]() noexcept {
			glXDestroyContext(display, context);
		}};
		fyuu_rhi::opengl::SharedGLXContext query{context, instance, buffer};
		destroy_context.set_active(false);
		destroy_buffer.set_active(false);
		return query;
	}

	std::vector<fyuu_rhi::opengl::LinuxPhysicalDevice> EnumerateDevices(
	    fyuu_rhi::opengl::GLXInstance const& instance
	) {
		auto* display = instance.Get();
		if (!display) {
			throw std::logic_error("Cannot enumerate an empty GLX instance");
		}
		auto const& api = instance.GetDispatcher();
		std::vector<fyuu_rhi::opengl::LinuxPhysicalDevice> devices;
		auto const* extensions = glXQueryExtensionsString(display, DefaultScreen(display));
		if (extensions && std::format(" {} ", extensions).contains(" GLX_AMD_gpu_association ") &&
		    api.GetGPUIDsAMD && api.CreateAssociatedContextAMD && api.DeleteAssociatedContextAMD &&
		    api.GetCurrentAssociatedContextAMD && api.MakeAssociatedContextCurrentAMD) {
			std::vector<unsigned int> ids;
			{
				GLXErrorScope errors{display};
				ids.resize(api.GetGPUIDsAMD(0, nullptr));
				errors.Check(&instance, "glXGetGPUIDsAMD");
				if (!ids.empty()) {
					ids.resize(api.GetGPUIDsAMD(static_cast<unsigned int>(ids.size()), ids.data()));
					errors.Check(&instance, "glXGetGPUIDsAMD");
				}
			}
			for (auto id : ids) {
				auto query = CreateContext(instance, id);
				if (!query) {
					continue;
				}
				devices.push_back({fyuu_rhi::opengl::SharedContext{std::move(query)}, id});
			}
		}
		for (int screen = 0; screen < ScreenCount(display); ++screen) {
			auto query = CreateContext(instance, screen);
			if (!query) {
				continue;
			}
			devices.push_back({fyuu_rhi::opengl::SharedContext{std::move(query)}, screen});
		}
		return devices;
	}
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)
} // namespace

namespace fyuu_rhi {
	std::vector<opengl::PhysicalDevice> EnumeratePhysicalDevices<
	    opengl::Instance>::operator()() const {
#if defined(_WIN32) || defined(__ANDROID__)
		auto devices = EnumerateDevices(instance);
#else
		auto devices = std::visit(
		    [](auto const& owner) {
			    return EnumerateDevices(owner);
		    },
		    instance.native
		);
#endif
		using UUID = std::array<GLubyte, GL_UUID_SIZE_EXT>;
		std::set<UUID> seen;
		for (auto device = devices.begin(); device != devices.end();) {
			auto& context = device->context;
			UUID uuid{};
			context.WithCurrent([&] {
				auto& gl = context.GetDispatcher();
#if defined(__ANDROID__)
				auto const Resolve = [](char const* name) noexcept -> GLADapiproc {
					if (auto* address = dlsym(RTLD_DEFAULT, name)) {
						return reinterpret_cast<GLADapiproc>(address);
					}
					return reinterpret_cast<GLADapiproc>(eglGetProcAddress(name));
				};
				auto const version = gladLoadGLES2Context(&gl, Resolve);
#elif defined(_WIN32)
				auto const version = gladLoaderLoadGLContext(&gl);
#else
				auto const Resolve = [](char const* name) noexcept {
					return reinterpret_cast<GLADapiproc>(eglGetProcAddress(name));
				};
				auto const version =
				    std::holds_alternative<opengl::SharedEGLContext>(context.native) ?
				    gladLoadGLContext(&gl, Resolve) :
				    gladLoaderLoadGLContext(&gl);
#endif
				if (!version) {
					std::runtime_error const failure(
					        "GLAD could not load the selected GPU's OpenGL entry points"
					    );
					instance.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
					throw failure;
				}
#if !defined(NDEBUG)
				opengl::BindDebugOutput(gl, &instance.GetSinkSystem());
#endif
				if ((gl.EXT_memory_object || gl.EXT_semaphore) && gl.GetUnsignedBytei_vEXT) {
					GLint count{};
					gl.GetIntegerv(GL_NUM_DEVICE_UUIDS_EXT, &count);
					if (count == 1) {
						gl.GetUnsignedBytei_vEXT(GL_DEVICE_UUID_EXT, 0, uuid.data());
					}
				}
			});
			if (uuid != UUID{} && !seen.insert(uuid).second) {
				device = devices.erase(device);
			} else {
				++device;
			}
		}
		return devices;
	}
} // namespace fyuu_rhi

namespace fyuu_rhi::opengl {
	void SinkSystem::Unbind() noexcept {
		std::unique_lock lock(m_mutex);
		m_sinks.clear();
	}

	void SinkSystem::Rebind(std::span<log::Sink* const> sinks) {
		if (sinks.empty()) {
			Unbind();
			return;
		}
		for (auto it = sinks.begin(); it != sinks.end(); ++it) {
			if (!*it || std::find(sinks.begin(), it, *it) != it) {
				throw std::invalid_argument("OpenGL sinks must be non-null and distinct");
			}
		}
		std::vector<log::Sink*> replacement(sinks.begin(), sinks.end());
		std::unique_lock lock(m_mutex);
		m_sinks.swap(replacement);
	}

	void SinkSystem::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		std::shared_lock lock(m_mutex);
		for (auto* sink : m_sinks) {
			sink->Write(level, message, location);
		}
	}

#if defined(_WIN32)
	WGLDispatcher const& WGLInstance::GetDispatcher() const noexcept {
		return GetHeader().dispatcher;
	}

	HDC WGLInstance::GetDeviceContext() const noexcept {
		return GetHeader().dc;
	}

	std::filesystem::path const& WGLInstance::GetCacheDirectory() const noexcept {
		return GetHeader().cache_directory;
	}

	void WGLInstance::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		GetHeader().sinks.WriteLog(level, message, location);
	}

	[[noreturn]] void WGLInstance::LogAndThrow(
	    HRESULT result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		std::system_error error{static_cast<int>(result), std::system_category()};
		WriteLog(
		    log::Level::Error,
		    std::format("{} (HRESULT {:#010x}): {}", operation, static_cast<UINT>(result), error.what()),
		    location
		);
		throw error;
	}

	[[noreturn]] void WGLInstance::LogAndThrow(
	    GLenum result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		std::runtime_error error{
		    std::format("{} failed: {} (0x{:04X})", operation, GetGLErrorName(result), result)
		};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	SinkSystem& WGLInstance::GetSinkSystem() const noexcept {
		return GetHeader().sinks;
	}
#else
	EGLDispatcher const& EGLInstance::GetDispatcher() const noexcept {
		return GetHeader().dispatcher;
	}

	std::filesystem::path const& EGLInstance::GetCacheDirectory() const noexcept {
		return GetHeader().cache_directory;
	}

	void EGLInstance::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		GetHeader().sinks.WriteLog(level, message, location);
	}

	[[noreturn]] void EGLInstance::LogAndThrow(
	    GLenum result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		std::runtime_error error{
		    std::format("{} failed: {} (0x{:04X})", operation, GetGLErrorName(result), result)
		};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	[[noreturn]] void EGLInstance::LogAndThrow(
	    EGLint result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		if (result == EGL_SUCCESS) {
			std::runtime_error error{std::format("{} failed without an EGL error code", operation)};
			WriteLog(log::Level::Error, error.what(), location);
			throw error;
		}
		std::system_error error{result, s_egl_error_category, std::format("{} (EGL {:#x})", operation, result)};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	SinkSystem& EGLInstance::GetSinkSystem() const noexcept {
		return GetHeader().sinks;
	}

#if !defined(__ANDROID__)
	GLXDispatcher const& GLXInstance::GetDispatcher() const noexcept {
		return GetHeader().dispatcher;
	}

	std::filesystem::path const& GLXInstance::GetCacheDirectory() const noexcept {
		return GetHeader().cache_directory;
	}

	void GLXInstance::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		GetHeader().sinks.WriteLog(level, message, location);
	}

	[[noreturn]] void GLXInstance::LogAndThrow(
	    GLenum result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		std::runtime_error error{
		    std::format("{} failed: {} (0x{:04X})", operation, GetGLErrorName(result), result)
		};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	[[noreturn]] void GLXInstance::LogAndThrow(
	    unsigned char result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		char message[512]{};
		XGetErrorText(Get(), result, message, sizeof(message));
		std::system_error error{result, s_glx_error_category, std::format("{}: {}", operation, message)};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	SinkSystem& GLXInstance::GetSinkSystem() const noexcept {
		return GetHeader().sinks;
	}

	std::filesystem::path const& LinuxInstance::GetCacheDirectory() const {
		return std::visit(
		    [](auto const& owner) -> std::filesystem::path const& {
			    return owner.GetCacheDirectory();
		    },
		    native
		);
	}

	void LinuxInstance::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		std::visit(
		    [&](auto const& owner) {
			    owner.WriteLog(level, message, location);
		    },
		    native
		);
	}

	[[noreturn]] void LinuxInstance::LogAndThrow(
	    GLenum result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		std::runtime_error error{
		    std::format("{} failed: {} (0x{:04X})", operation, GetGLErrorName(result), result)
		};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	SinkSystem& LinuxInstance::GetSinkSystem() const {
		return std::visit(
		    [](auto const& owner) -> SinkSystem& {
			    return owner.GetSinkSystem();
		    },
		    native
		);
	}
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)

#if defined(_WIN32)
	WGLInstance WGLContext::GetInstance() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty OpenGL context");
		}
		return GetHeader().instance;
	}

	SinkSystem& WGLContext::GetSinkSystem() const noexcept {
		return GetHeader().sinks;
	}

	GladGLContext& WGLContext::GetDispatcher() noexcept {
		return GetHeader().gl;
	}
#else
	EGLInstance SharedEGLContext::GetInstance() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty OpenGL context");
		}
		return GetHeader().instance;
	}

	SinkSystem& SharedEGLContext::GetSinkSystem() const noexcept {
		return GetHeader().sinks;
	}

	GladGLContext& SharedEGLContext::GetDispatcher() noexcept {
		return GetHeader().gl;
	}
#endif // defined(_WIN32)

#if defined(__linux__) && !defined(__ANDROID__)
	GLXInstance SharedGLXContext::GetInstance() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty OpenGL context");
		}
		return GetHeader().instance;
	}

	SinkSystem& SharedGLXContext::GetSinkSystem() const noexcept {
		return GetHeader().sinks;
	}

	GladGLContext& SharedGLXContext::GetDispatcher() noexcept {
		return GetHeader().gl;
	}

	LinuxInstance SharedContext::GetInstance() const {
		return std::visit(
		    [](auto const& owner) {
			    return LinuxInstance{owner.GetInstance()};
		    },
		    native
		);
	}

	SinkSystem& SharedContext::GetSinkSystem() const {
		return std::visit(
		    [](auto const& owner) -> SinkSystem& {
			    return owner.GetSinkSystem();
		    },
		    native
		);
	}

	GladGLContext& SharedContext::GetDispatcher() {
		return std::visit(
		    [](auto& owner) -> GladGLContext& {
			    return owner.GetDispatcher();
		    },
		    native
		);
	}
#endif
} // namespace fyuu_rhi::opengl

namespace fyuu_rhi {
	void RebindSinks<opengl::Instance>::operator()(std::span<log::Sink* const> sinks) const {
		instance.GetSinkSystem().Rebind(sinks);
	}

	details::PhysicalDeviceInfo GetInfo<opengl::PhysicalDevice>::operator()() const {
		auto query = physical_device.context;
		details::PhysicalDeviceInfo info{};
		query.WithCurrent([&] {
			auto const& gl = query.GetDispatcher();
			auto const* renderer = gl.GetString(GL_RENDERER);
			if (!renderer) {
				std::runtime_error const failure("glGetString(GL_RENDERER) returned null");
				query.GetInstance().WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			info.name = reinterpret_cast<char const*>(renderer);
			if (auto const* text = gl.GetString(GL_VENDOR)) {
				std::string_view const vendor{reinterpret_cast<char const*>(text)};
				if (vendor.starts_with("NVIDIA")) {
					info.vendor_id = 0x10DEu;
				} else if (vendor.starts_with("Intel")) {
					info.vendor_id = 0x8086u;
				} else if (
				    vendor.starts_with("ATI") || vendor.starts_with("AMD") ||
				    vendor.starts_with("Advanced Micro Devices")
				) {
					info.vendor_id = 0x1002u;
				} else if (vendor.starts_with("ARM")) {
					info.vendor_id = 0x13B5u;
				} else if (vendor.starts_with("Qualcomm")) {
					info.vendor_id = 0x5143u;
				}
			}
			if (gl.NVX_gpu_memory_info) {
				GLint kib{};
				gl.GetIntegerv(GL_GPU_MEMORY_INFO_DEDICATED_VIDMEM_NVX, &kib);
				if (kib > 0 && std::in_range<std::size_t>(std::uint64_t(kib) * 1024)) {
					info.dedicated_memory = static_cast<std::size_t>(kib) * 1024;
				}
			}
		});
		return info;
	}

	details::PhysicalDeviceCapabilities GetCapabilities<opengl::PhysicalDevice>::operator()() const {
		auto query = physical_device.context;
		details::PhysicalDeviceCapabilities capabilities{};
		query.WithCurrent([&] {
			auto const extension = opengl::SelectMeshShaderExtension(query.GetDispatcher());
			capabilities.mesh_shader = extension != opengl::MeshShaderExtension::Unavailable;
			capabilities.task_shader = capabilities.mesh_shader;
		});
		return capabilities;
	}

	std::optional<details::MeshShaderLimits> GetMeshShaderLimits<opengl::PhysicalDevice>::operator()() const {
		auto query = physical_device.context;
		std::optional<details::MeshShaderLimits> limits;
		query.WithCurrent([&] {
			auto const& gl = query.GetDispatcher();
			auto const extension = opengl::SelectMeshShaderExtension(gl);
			if (extension == opengl::MeshShaderExtension::Unavailable) {
				return;
			}

			auto const Query = [&gl](GLenum property) {
				GLint value{};
				gl.GetIntegerv(property, &value);
				return static_cast<std::uint32_t>(value);
			};
			auto const WorkGroup = [&](GLenum invocations, GLenum size) {
				details::ShaderWorkGroupLimits group{};
				group.max_invocations = Query(invocations);
				for (GLuint axis = 0; axis < group.max_size.size(); ++axis) {
					GLint value{};
					gl.GetIntegeri_v(size, axis, &value);
					group.max_size[axis] = static_cast<std::uint32_t>(value);
				}
				return group;
			};

			auto& mesh = limits.emplace();
			auto& task = mesh.task.emplace();
			if (extension == opengl::MeshShaderExtension::NV) {
				mesh.work_group = WorkGroup(
				    GL_MAX_MESH_WORK_GROUP_INVOCATIONS_NV,
				    GL_MAX_MESH_WORK_GROUP_SIZE_NV
				);
				mesh.max_output_vertices = Query(GL_MAX_MESH_OUTPUT_VERTICES_NV);
				mesh.max_output_primitives = Query(GL_MAX_MESH_OUTPUT_PRIMITIVES_NV);
				task.work_group = WorkGroup(
				    GL_MAX_TASK_WORK_GROUP_INVOCATIONS_NV,
				    GL_MAX_TASK_WORK_GROUP_SIZE_NV
				);
				task.max_payload_and_shared_memory_size =
				    Query(GL_MAX_TASK_TOTAL_MEMORY_SIZE_NV);
				return;
			}

			mesh.work_group = WorkGroup(
			    GL_MAX_MESH_WORK_GROUP_INVOCATIONS_EXT,
			    GL_MAX_MESH_WORK_GROUP_SIZE_EXT
			);
			mesh.work_group.max_shared_memory_size = Query(GL_MAX_MESH_SHARED_MEMORY_SIZE_EXT);
			mesh.max_output_vertices = Query(GL_MAX_MESH_OUTPUT_VERTICES_EXT);
			mesh.max_output_primitives = Query(GL_MAX_MESH_OUTPUT_PRIMITIVES_EXT);
			mesh.max_output_memory_size = Query(GL_MAX_MESH_OUTPUT_MEMORY_SIZE_EXT);
			mesh.max_payload_and_shared_memory_size =
			    Query(GL_MAX_MESH_PAYLOAD_AND_SHARED_MEMORY_SIZE_EXT);
			mesh.max_payload_and_output_memory_size =
			    Query(GL_MAX_MESH_PAYLOAD_AND_OUTPUT_MEMORY_SIZE_EXT);
			task.work_group = WorkGroup(
			    GL_MAX_TASK_WORK_GROUP_INVOCATIONS_EXT,
			    GL_MAX_TASK_WORK_GROUP_SIZE_EXT
			);
			task.work_group.max_shared_memory_size = Query(GL_MAX_TASK_SHARED_MEMORY_SIZE_EXT);
			task.max_payload_size = Query(GL_MAX_TASK_PAYLOAD_SIZE_EXT);
			task.max_payload_and_shared_memory_size =
			    Query(GL_MAX_TASK_PAYLOAD_AND_SHARED_MEMORY_SIZE_EXT);
		});
		return limits;
	}
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
