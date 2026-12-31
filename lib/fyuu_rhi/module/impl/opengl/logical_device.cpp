module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <utility>

#include <functional>

#include <mutex>

#include <cerrno>

#include <type_traits>

#include <system_error>

#include <optional>
#include <variant>

#include <string_view>

#include <source_location>

#include <span>

#include <format>
#endif
#include <boost/lockfree/queue.hpp>
#include <boost/scope/defer.hpp>
#include <boost/scope/scope_fail.hpp>
#include <boost/scope/unique_resource.hpp>
#if defined(_WIN32)
#include <Windows.h>
#endif
#include <glad/gl.h>
#if defined(_WIN32)
#include <glad/wgl.h>
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#if defined(__ANDROID__)
#include <dlfcn.h>
#else
#include <GL/glx.h>
#endif
#endif
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :instance_dispatching;
import :opengl_logical_device;
import :opengl_shared_handle;
import :opengl_instance;
import :opengl_utility;
import :core;
import :cache_disk;

namespace {
	/** @brief Creates an immutable buffer through direct state access. */
	[[nodiscard]] GLuint CreateBufferDirect(
	    GladGLContext const& gl,
	    GLsizeiptr size,
	    GLbitfield storage
	) {
		GLuint name{};
		gl.CreateBuffers(1, &name);
		if (name) {
			gl.NamedBufferStorage(name, size, nullptr, storage);
		}
		return name;
	}

	/** @brief Creates an immutable buffer through a temporary array binding. */
	[[nodiscard]] GLuint CreateBufferImmutable(
	    GladGLContext const& gl,
	    GLsizeiptr size,
	    GLbitfield storage
	) {
		GLuint name{};
		gl.GenBuffers(1, &name);
		if (!name) {
			return name;
		}
		GLint previous{};
		gl.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous);
		gl.BindBuffer(GL_ARRAY_BUFFER, name);
		gl.BufferStorage(GL_ARRAY_BUFFER, size, nullptr, storage);
		gl.BindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous));
		return name;
	}

	/** @brief Creates an immutable buffer through the ES storage extension. */
	[[nodiscard]] GLuint CreateBufferImmutableExtension(
	    GladGLContext const& gl,
	    GLsizeiptr size,
	    GLbitfield storage
	) {
		GLuint name{};
		gl.GenBuffers(1, &name);
		if (!name) {
			return name;
		}
		GLint previous{};
		gl.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous);
		gl.BindBuffer(GL_ARRAY_BUFFER, name);
		gl.BufferStorageEXT(GL_ARRAY_BUFFER, size, nullptr, storage);
		gl.BindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous));
		return name;
	}

	/** @brief Creates a mutable buffer when immutable storage is unavailable. */
	[[nodiscard]] GLuint CreateBufferMutable(
	    GladGLContext const& gl,
	    GLsizeiptr size,
	    GLbitfield storage
	) {
		GLuint name{};
		gl.GenBuffers(1, &name);
		if (!name) {
			return name;
		}
		GLenum usage = (storage & GL_MAP_WRITE_BIT) ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW;
		if (storage & GL_MAP_READ_BIT) {
#if defined(__ANDROID__)
			usage = gl.ES_VERSION_3_0 ? GL_STREAM_READ : GL_STREAM_DRAW;
#else
			usage = GL_STREAM_READ;
#endif // defined(__ANDROID__)
		}
		GLint previous{};
		gl.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous);
		gl.BindBuffer(GL_ARRAY_BUFFER, name);
		gl.BufferData(GL_ARRAY_BUFFER, size, nullptr, usage);
		gl.BindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous));
		return name;
	}

	/** @brief Builds the buffer strategy from the current context's entry points. */
	[[nodiscard]] fyuu_rhi::opengl::BufferStrategy SelectBufferStrategy(
	    GladGLContext const& gl
	) noexcept {
#if defined(__ANDROID__)
		bool const supported = gl.ES_VERSION_2_0;
#else
		bool const supported = gl.VERSION_1_5;
#endif // defined(__ANDROID__)
		if (!supported || !gl.GetError || !gl.DeleteBuffers) {
			return {};
		}
#if !defined(__ANDROID__)
		if ((gl.VERSION_4_5 || gl.ARB_direct_state_access) && gl.CreateBuffers &&
		    gl.NamedBufferStorage) {
			return {.Create = CreateBufferDirect};
		}
#endif // !defined(__ANDROID__)
		if (!gl.GetIntegerv || !gl.GenBuffers || !gl.BindBuffer) {
			return {};
		}
#if defined(__ANDROID__)
		if (gl.EXT_buffer_storage && gl.BufferStorageEXT) {
			return {.Create = CreateBufferImmutableExtension};
		}
#else
		if ((gl.VERSION_4_4 || gl.ARB_buffer_storage) && gl.BufferStorage) {
			return {.Create = CreateBufferImmutable};
		}
#endif // defined(__ANDROID__)
		if (!gl.BufferData) {
			return {};
		}
		return {.Create = CreateBufferMutable};
	}

	/** @brief Creates a texture through direct state access. */
	[[nodiscard]] GLuint CreateTextureDirect(GladGLContext const& gl, GLenum target) {
		GLuint name{};
		gl.CreateTextures(target, 1, &name);
		return name;
	}

	/** @brief Creates a texture through the current texture binding. */
	[[nodiscard]] GLuint CreateTextureBound(GladGLContext const& gl, GLenum) {
		GLuint name{};
		gl.GenTextures(1, &name);
		return name;
	}

	/** @brief Allocates immutable texture storage through direct state access. */
	[[nodiscard]] GLint AllocateTextureStorageDirect(
	    GladGLContext const& gl,
	    GLuint texture,
	    GLenum target,
	    GLenum format,
	    GLsizei width,
	    GLsizei height,
	    GLsizei depth_or_layers,
	    GLsizei levels,
	    GLsizei sample_count
	) {
		switch (target) {
			case GL_TEXTURE_1D:
				gl.TextureStorage1D(texture, levels, format, width);
				break;
			case GL_TEXTURE_1D_ARRAY:
				gl.TextureStorage2D(texture, levels, format, width, depth_or_layers);
				break;
			case GL_TEXTURE_2D:
				gl.TextureStorage2D(texture, levels, format, width, height);
				break;
			case GL_TEXTURE_2D_ARRAY:
			case GL_TEXTURE_3D:
				gl.TextureStorage3D(texture, levels, format, width, height, depth_or_layers);
				break;
			case GL_TEXTURE_2D_MULTISAMPLE:
				gl.TextureStorage2DMultisample(
				    texture,
				    sample_count,
				    format,
				    width,
				    height,
				    GLboolean{GL_TRUE}
				);
				break;
			case GL_TEXTURE_2D_MULTISAMPLE_ARRAY:
				gl.TextureStorage3DMultisample(
				    texture,
				    sample_count,
				    format,
				    width,
				    height,
				    depth_or_layers,
				    GLboolean{GL_TRUE}
				);
				break;
			default:
				return 0;
		}
		GLint actual_samples = sample_count;
		if (sample_count > 1) {
			gl.GetTextureLevelParameteriv(texture, 0, GL_TEXTURE_SAMPLES, &actual_samples);
		}
		return actual_samples;
	}

	/** @brief Allocates immutable texture storage through a temporary target binding. */
	[[nodiscard]] GLint AllocateTextureStorageBound(
	    GladGLContext const& gl,
	    GLuint texture,
	    GLenum target,
	    GLenum format,
	    GLsizei width,
	    GLsizei height,
	    GLsizei depth_or_layers,
	    GLsizei levels,
	    GLsizei sample_count
	) {
#if defined(__ANDROID__)
		bool const storage = gl.ES_VERSION_3_0;
		bool const multisample = gl.ES_VERSION_3_1;
		auto Storage3DMultisample = gl.ES_VERSION_3_2   ? gl.TexStorage3DMultisample :
		    gl.OES_texture_storage_multisample_2d_array ? gl.TexStorage3DMultisampleOES :
		                                                  nullptr;
#else
		bool const storage = gl.VERSION_4_2 || gl.ARB_texture_storage;
		bool const multisample = gl.VERSION_4_3 || gl.ARB_texture_storage_multisample;
		auto Storage3DMultisample = multisample ? gl.TexStorage3DMultisample : nullptr;
#endif // defined(__ANDROID__)
		bool const extension = gl.EXT_texture_storage;
		auto const Storage1D = storage ? gl.TexStorage1D : extension ? gl.TexStorage1DEXT : nullptr;
		auto const Storage2D = storage ? gl.TexStorage2D : extension ? gl.TexStorage2DEXT : nullptr;
		auto const Storage3D = storage ? gl.TexStorage3D : extension ? gl.TexStorage3DEXT : nullptr;
		auto const binding = fyuu_rhi::opengl::BindTexture(gl, target, texture);
		switch (target) {
			case GL_TEXTURE_1D:
				if (!Storage1D) {
					return 0;
				}
				Storage1D(target, levels, format, width);
				break;
			case GL_TEXTURE_1D_ARRAY:
				if (!Storage2D) {
					return 0;
				}
				Storage2D(target, levels, format, width, depth_or_layers);
				break;
			case GL_TEXTURE_2D:
				if (!Storage2D) {
					return 0;
				}
				Storage2D(target, levels, format, width, height);
				break;
			case GL_TEXTURE_2D_ARRAY:
			case GL_TEXTURE_3D:
				if (!Storage3D) {
					return 0;
				}
				Storage3D(target, levels, format, width, height, depth_or_layers);
				break;
			case GL_TEXTURE_2D_MULTISAMPLE:
				if (!multisample || !gl.TexStorage2DMultisample) {
					return 0;
				}
				gl.TexStorage2DMultisample(
				    target,
				    sample_count,
				    format,
				    width,
				    height,
				    GLboolean{GL_TRUE}
				);
				break;
			case GL_TEXTURE_2D_MULTISAMPLE_ARRAY:
				if (!Storage3DMultisample) {
					return 0;
				}
				Storage3DMultisample(
				    target,
				    sample_count,
				    format,
				    width,
				    height,
				    depth_or_layers,
				    GLboolean{GL_TRUE}
				);
				break;
		}
		GLint actual_samples = sample_count;
		if (sample_count > 1) {
			if (!gl.GetTexLevelParameteriv) {
				return 0;
			}
			gl.GetTexLevelParameteriv(target, 0, GL_TEXTURE_SAMPLES, &actual_samples);
		}
		return actual_samples;
	}

	/** @brief Builds the texture strategy from the current context's entry points. */
	[[nodiscard]] fyuu_rhi::opengl::TextureStrategy SelectTextureStrategy(
	    GladGLContext const& gl
	) noexcept {
		if (!gl.GetError || !gl.DeleteTextures) {
			return {};
		}
#if !defined(__ANDROID__)
		bool const direct_state_access = (gl.VERSION_4_5 || gl.ARB_direct_state_access) &&
		    gl.CreateTextures && gl.TextureStorage1D && gl.TextureStorage2D &&
		    gl.TextureStorage3D && gl.TextureStorage2DMultisample &&
		    gl.TextureStorage3DMultisample && gl.GetTextureLevelParameteriv;
		if (direct_state_access) {
			return {.Create = CreateTextureDirect, .AllocateStorage = AllocateTextureStorageDirect};
		}
#endif // defined(__ANDROID__)
		if (!gl.GetIntegerv || !gl.GenTextures || !gl.BindTexture) {
			return {};
		}
		return {.Create = CreateTextureBound, .AllocateStorage = AllocateTextureStorageBound};
	}

	/** @brief Creates a sampler through the direct-state-access entry point. */
	[[nodiscard]] GLuint CreateSamplerDirect(GladGLContext const& gl) {
		GLuint sampler{};
		gl.CreateSamplers(1, &sampler);
		return sampler;
	}

	/** @brief Creates a sampler through the bound-object entry point. */
	[[nodiscard]] GLuint CreateSamplerBound(GladGLContext const& gl) {
		GLuint sampler{};
		gl.GenSamplers(1, &sampler);
		return sampler;
	}

	/** @brief Configures sampler anisotropy when the extension is available. */
	void SetSamplerAnisotropy(GladGLContext const& gl, GLuint sampler, GLfloat value) {
		gl.SamplerParameterf(sampler, GL_TEXTURE_MAX_ANISOTROPY, value);
	}

	/** @brief Leaves sampler anisotropy at its default when the extension is unavailable. */
	void IgnoreSamplerAnisotropy(GladGLContext const& gl, GLuint, GLfloat) {
	}

	/** @brief Builds the sampler strategy from the current context's entry points. */
	[[nodiscard]] fyuu_rhi::opengl::SamplerStrategy SelectSamplerStrategy(
	    GladGLContext const& gl
	) noexcept {
		bool const sampler_objects = gl.VERSION_3_3 || gl.ES_VERSION_3_0 || gl.ARB_sampler_objects;
		if (!sampler_objects || !gl.GenSamplers || !gl.DeleteSamplers || !gl.SamplerParameteri ||
		    !gl.SamplerParameterf || !gl.SamplerParameterfv) {
			return {};
		}
		bool const direct_state_access =
		    (gl.VERSION_4_5 || gl.ARB_direct_state_access) && gl.CreateSamplers;
		bool const anisotropy =
		    gl.EXT_texture_filter_anisotropic || gl.ARB_texture_filter_anisotropic;
		return {
		    .Create = direct_state_access ? CreateSamplerDirect : CreateSamplerBound,
		    .SetAnisotropy = anisotropy ? SetSamplerAnisotropy : IgnoreSamplerAnisotropy
		};
	}
} // namespace

namespace fyuu_rhi::opengl {
#if defined(_WIN32)
	void LogicalDevice::WithSharedContext(
	    std::move_only_function<void(SharedContext&&)>&& Invoke
	) const {
		auto device = GetDevice();
		auto const& gl = device.GetDispatcher();
		auto& pool = GetHeader().shared_contexts;
		LogicalDeviceHeader::PooledContext entry{};

		std::move_only_function<void(LogicalDeviceHeader::PooledContext const&) noexcept> Retire =
		    [owner = *this](LogicalDeviceHeader::PooledContext const& owned) noexcept {
			    auto const native = owner.GetDevice();
			    if (std::uncaught_exceptions() == 0) {
				    try {
					    if (owner.GetHeader().shared_contexts.push(owned)) {
						    return;
					    }
				    } catch (...) {
					    native.WriteLog(
					        log::Level::Error,
					        "Cannot return shared WGL context to pool"
					    );
				    }
			    }
			    if (owned.dc) {
				    wglDeleteContext(owned.context);
				    native.GetDispatcher().ReleasePbufferDCARB(owned.pbuffer, owned.dc);
				    native.GetDispatcher().DestroyPbufferARB(owned.pbuffer);
			    } else {
				    native.GetDispatcher().DeleteAssociatedContextAMD(owned.context);
			    }
		    };
		if (!pool.pop(entry)) {
			device.WithCurrent([&] {
				auto const dc = wglGetCurrentDC();
				if (!dc) {
					auto const GetId = reinterpret_cast<PFNWGLGETCONTEXTGPUIDAMDPROC>(
					    wglGetProcAddress("wglGetContextGPUIDAMD")
					);
					if (!GetId || !gl.CreateAssociatedContextAttribsAMD) {
						throw std::runtime_error("AMD context sharing unavailable");
					}
					entry.context = gl.CreateAssociatedContextAttribsAMD(
					    GetId(device.Get()),
					    device.Get(),
					    nullptr
					);
				} else if (gl.CreateContextAttribsARB) {
					entry.context = gl.CreateContextAttribsARB(dc, device.Get(), nullptr);
				} else {
					entry.context = wglCreateContext(dc);
					if (entry.context && !wglShareLists(device.Get(), entry.context)) {
						wglDeleteContext(entry.context);
						throw std::runtime_error("Cannot share WGL objects");
					}
				}
				if (!entry.context) {
					throw std::runtime_error("Cannot create shared WGL context");
				}
				/// @brief Concurrent workers must not render through the device's window DC.
				if (dc) {
					if (gl.CreatePbufferARB && gl.GetPbufferDCARB && gl.ReleasePbufferDCARB &&
					    gl.DestroyPbufferARB) {
						entry.pbuffer = gl.CreatePbufferARB(dc, GetPixelFormat(dc), 1, 1, nullptr);
					}
					if (entry.pbuffer) {
						entry.dc = gl.GetPbufferDCARB(entry.pbuffer);
					}
					if (!entry.dc) {
						if (entry.pbuffer) {
							gl.DestroyPbufferARB(entry.pbuffer);
						}
						wglDeleteContext(entry.context);
						throw std::runtime_error("Cannot allocate an independent WGL drawable");
					}
				}
			});
		}
		entry.dispatcher = &gl;
		std::optional<SharedContext> lease;
		boost::scope::scope_fail rollback{std::bind_front(std::ref(Retire), std::cref(entry))};
		entry.WithCurrent([&] {
			if (!entry.vertex_array) {
#if !defined(NDEBUG)
				BindDebugOutput(gl, &device.GetSinkSystem());
#endif
				gl.GenVertexArrays(1, &entry.vertex_array);
				gl.GenFramebuffers(1, &entry.read_framebuffer);
				gl.GenFramebuffers(1, &entry.draw_framebuffer);
				if (auto const error = gl.GetError(); error != GL_NO_ERROR) {
					device.LogAndThrow(error, "Creating shared OpenGL context objects");
				}
				if (!entry.vertex_array || !entry.read_framebuffer || !entry.draw_framebuffer) {
					throw std::runtime_error("Cannot create shared WGL context objects");
				}
			}

			lease.emplace(entry, std::move(Retire));
			rollback.set_active(false);
			Invoke(std::move(*lease));
		});
	}

	void LogicalDeviceHeader::PooledContext::WithCurrent(
	    std::move_only_function<void()>&& Invoke
	) const {
		auto const& gl = *dispatcher;

		auto const previous = wglGetCurrentContext();
		auto const previous_dc = wglGetCurrentDC();
		auto const associated =
		    gl.GetCurrentAssociatedContextAMD ? gl.GetCurrentAssociatedContextAMD() : nullptr;

		if (!(dc ? wglMakeCurrent(dc, context) : gl.MakeAssociatedContextCurrentAMD(context))) {
			throw std::runtime_error("Cannot bind shared WGL context");
		}
		boost::scope::defer_guard restore{[&]() noexcept {
			if (!dc) {
				gl.MakeAssociatedContextCurrentAMD(nullptr);
			}
			if (associated) {
				gl.MakeAssociatedContextCurrentAMD(associated);
			} else {
				wglMakeCurrent(previous_dc, previous);
			}
		}};

		Invoke();
	}

	void WGLDevice::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		if (!Invoke) {
			throw std::invalid_argument("OpenGL context callback is empty");
		}
		auto const owner = *this;
		if (!owner.Get()) {
			throw std::logic_error("Cannot bind an empty WGL logical device");
		}
		auto const& header = owner.GetHeader();
		std::lock_guard lock(header.current_mutex);
		auto const& api = header.dispatcher;
		auto const previous = wglGetCurrentContext();
		auto const previous_dc = wglGetCurrentDC();
		auto const associated =
		    api.GetCurrentAssociatedContextAMD && api.MakeAssociatedContextCurrentAMD ?
		    api.GetCurrentAssociatedContextAMD() :
		    nullptr;
		bool const amd = !header.dc;
		boost::scope::defer_guard restore{
		    [&api, associated, amd, previous_dc, previous]() noexcept {
			    if (associated) {
				    (void)api.MakeAssociatedContextCurrentAMD(associated);
				    return;
			    }
			    if (amd) {
				    (void)api.MakeAssociatedContextCurrentAMD(nullptr);
				    if (!previous) {
					    return;
				    }
			    }
			    (void)wglMakeCurrent(previous_dc, previous);
		    }
		};
		auto const bound = amd ? api.MakeAssociatedContextCurrentAMD(owner.Get()) :
		                         wglMakeCurrent(header.dc, owner.Get());
		if (!bound) {
			auto const error = GetLastError();
			owner.LogAndThrow(
			    HRESULT_FROM_WIN32(error),
			    amd ? "wglMakeAssociatedContextCurrentAMD" : "wglMakeCurrent"
			);
		}
		Invoke();
	}

	LogicalDeviceHeader::~LogicalDeviceHeader() noexcept {
		if (!device || shared_contexts.empty()) {
			return;
		}
		try {
			device.WithCurrent([this] {
				auto const& dispatcher = device.GetDispatcher();
				bool const amd = dispatcher.GetCurrentAssociatedContextAMD &&
				    dispatcher.GetCurrentAssociatedContextAMD() == device.Get();
				PooledContext entry{};
				while (shared_contexts.pop(entry)) {
					auto const context = entry.context;
					if (amd) {
						(void)dispatcher.DeleteAssociatedContextAMD(context);
					} else {
						(void)wglDeleteContext(context);
						dispatcher.ReleasePbufferDCARB(entry.pbuffer, entry.dc);
						dispatcher.DestroyPbufferARB(entry.pbuffer);
					}
				}
			});
		} catch (std::exception const&) {
			/** @brief Never issue GL commands against an unrelated current context. */
		}
	}

	void WGLDeviceHeader::InternalDestroy(WGLDeviceHeader const& header, HGLRC context) noexcept {
		auto const& api = header.dispatcher;
		if (!header.dc) {
			(void)api.DeleteAssociatedContextAMD(context);
		} else {
			(void)wglDeleteContext(context);
			if (header.pbuffer) {
				(void)api.ReleasePbufferDCARB(header.pbuffer, header.dc);
				(void)api.DestroyPbufferARB(header.pbuffer);
			} else if (header.window) {
				(void)ReleaseDC(header.window, header.dc);
			} else {
				(void)api.DeleteDCNV(header.dc);
			}
		}
		if (header.window) {
			(void)DestroyWindow(header.window);
		}
	}
#else
	void EGLLogicalDevice::WithSharedContext(
	    std::move_only_function<void(SharedContext&&)>&& Invoke
	) const {
		auto device = GetDevice();
		auto const& gl = device.GetDispatcher();
		auto& pool = GetHeader().shared_contexts;
		EGLLogicalDeviceHeader::PooledContext entry{};

		std::move_only_function<void(EGLLogicalDeviceHeader::PooledContext const&) noexcept>
		    Retire = [owner = *this](EGLLogicalDeviceHeader::PooledContext const& owned) noexcept {
			    auto const native = owner.GetDevice();
			    if (std::uncaught_exceptions() == 0) {
				    try {
					    if (owner.GetHeader().shared_contexts.push(owned)) {
						    return;
					    }
				    } catch (...) {
					    native.WriteLog(
					        log::Level::Error,
					        "Cannot return shared EGL context to pool"
					    );
				    }
			    }
			    eglDestroyContext(owned.display, owned.context);
		    };
		if (!pool.pop(entry)) {
			device.WithCurrent([&] {
				entry.display = eglGetCurrentDisplay();
				auto const display = entry.display;
				EGLint id{};
				if (!eglQueryContext(display, device.Get(), EGL_CONFIG_ID, &id)) {
					throw std::runtime_error("Missing EGL configuration");
				}
				EGLint const attrs[]{EGL_CONFIG_ID, id, EGL_NONE};
				EGLConfig config{};
				EGLint count{};
				if (!eglChooseConfig(display, attrs, &config, 1, &count) || !count) {
					throw std::runtime_error("Cannot match EGL configuration");
				}
#if defined(__ANDROID__)
				EGLint const version[]{EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
#else
				EGLint const version[]{EGL_NONE};
#endif
				entry.context = eglCreateContext(display, config, device.Get(), version);
				if (!entry.context) {
					throw std::runtime_error("Cannot create shared EGL context");
				}
			});
		}

		std::optional<SharedContext> lease;
		boost::scope::scope_fail rollback{std::bind_front(std::ref(Retire), std::cref(entry))};
		entry.WithCurrent([&] {
			if (!entry.vertex_array) {
#if !defined(NDEBUG)
				BindDebugOutput(gl, &device.GetSinkSystem());
#endif
				gl.GenVertexArrays(1, &entry.vertex_array);
				gl.GenFramebuffers(1, &entry.read_framebuffer);
				gl.GenFramebuffers(1, &entry.draw_framebuffer);
				if (auto const error = gl.GetError(); error != GL_NO_ERROR) {
					device.LogAndThrow(error, "Creating shared OpenGL context objects");
				}
				if (!entry.vertex_array || !entry.read_framebuffer || !entry.draw_framebuffer) {
					throw std::runtime_error("Cannot create shared EGL context objects");
				}
			}

			lease.emplace(entry, std::move(Retire));
			rollback.set_active(false);
			Invoke(std::move(*lease));
		});
	}

	void EGLLogicalDeviceHeader::PooledContext::WithCurrent(
	    std::move_only_function<void()>&& Invoke
	) const {

		auto const old_api = eglQueryAPI();
#if defined(__ANDROID__)
		constexpr auto api = EGL_OPENGL_ES_API;
#else
		constexpr auto api = EGL_OPENGL_API;
#endif
		if (!eglBindAPI(api)) {
			throw std::runtime_error("Cannot select EGL client API");
		}
		boost::scope::defer_guard restore_api{[old_api]() noexcept {
			eglBindAPI(old_api);
		}};
		auto const previous = eglGetCurrentContext();
		auto const previous_display = eglGetCurrentDisplay();
		auto const draw = eglGetCurrentSurface(EGL_DRAW);
		auto const read = eglGetCurrentSurface(EGL_READ);

		EGLSurface surface = EGL_NO_SURFACE;
		boost::scope::defer_guard release_surface{[&]() noexcept {
			if (surface != EGL_NO_SURFACE) {
				eglDestroySurface(display, surface);
			}
		}};
		if (!eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) {
			(void)eglGetError();
			EGLint id{}, count{};
			if (!eglQueryContext(display, context, EGL_CONFIG_ID, &id)) {
				throw std::runtime_error("Cannot query EGL context configuration");
			}
			EGLint const attrs[]{EGL_CONFIG_ID, id, EGL_NONE};
			EGLConfig config{};
			constexpr EGLint size[]{EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
			if (!eglChooseConfig(display, attrs, &config, 1, &count) || !count ||
			    !(surface = eglCreatePbufferSurface(display, config, size)) ||
			    !eglMakeCurrent(display, surface, surface, context)) {
				throw std::runtime_error("Cannot bind shared EGL context");
			}
		}
		boost::scope::defer_guard restore{[&]() noexcept {
			eglMakeCurrent(previous ? previous_display : display, draw, read, previous);
		}};

		Invoke();
	}

	void EGLDevice::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		if (!Invoke) {
			throw std::invalid_argument("OpenGL context callback is empty");
		}
		auto const owner = *this;
		if (!owner.Get()) {
			throw std::logic_error("Cannot bind an empty EGL logical device");
		}
		auto const& header = owner.GetHeader();
		std::lock_guard lock(header.current_mutex);
#if defined(__ANDROID__)
		constexpr auto api = EGL_OPENGL_ES_API;
#else
		constexpr auto api = EGL_OPENGL_API;
#endif
		auto const previous_api = eglQueryAPI();
		if (previous_api != api && !eglBindAPI(api)) {
			owner.LogAndThrow(eglGetError(), "eglBindAPI");
		}
		boost::scope::defer_guard restore_api{[previous_api]() noexcept {
			if (eglQueryAPI() != previous_api) {
				(void)eglBindAPI(previous_api);
			}
		}};
		auto const previous = eglGetCurrentContext();
		auto const display = previous ? eglGetCurrentDisplay() : header.display;
		auto const draw = eglGetCurrentSurface(EGL_DRAW);
		auto const read = eglGetCurrentSurface(EGL_READ);
		if (!eglMakeCurrent(header.display, header.surface, header.surface, owner.Get())) {
			owner.LogAndThrow(eglGetError(), "eglMakeCurrent");
		}
		boost::scope::defer_guard restore{[display, draw, read, previous]() noexcept {
			(void)eglMakeCurrent(display, draw, read, previous);
		}};
		Invoke();
	}

	EGLLogicalDeviceHeader::~EGLLogicalDeviceHeader() noexcept {
		if (!device || shared_contexts.empty()) {
			return;
		}
		try {
			device.WithCurrent([this] {
				auto const display = eglGetCurrentDisplay();
				PooledContext entry{};
				while (shared_contexts.pop(entry)) {
					auto const context = entry.context;
					(void)eglDestroyContext(display, context);
				}
			});
		} catch (std::exception const&) {
			/** @brief Never issue GL commands against an unrelated current context. */
		}
	}

	void EGLDeviceHeader::InternalDestroy(
	    EGLDeviceHeader const& header,
	    EGLContext context
	) noexcept {
		(void)eglDestroyContext(header.display, context);
		if (header.surface != EGL_NO_SURFACE) {
			(void)eglDestroySurface(header.display, header.surface);
		}
	}

#if !defined(__ANDROID__)
	void GLXLogicalDevice::WithSharedContext(
	    std::move_only_function<void(SharedContext&&)>&& Invoke
	) const {
		auto device = GetDevice();
		auto const& gl = device.GetDispatcher();
		auto& pool = GetHeader().shared_contexts;
		GLXLogicalDeviceHeader::PooledContext entry{};

		std::move_only_function<void(GLXLogicalDeviceHeader::PooledContext const&) noexcept>
		    Retire = [owner = *this](GLXLogicalDeviceHeader::PooledContext const& owned) noexcept {
			    auto const native = owner.GetDevice();
			    if (std::uncaught_exceptions() == 0) {
				    try {
					    if (owner.GetHeader().shared_contexts.push(owned)) {
						    return;
					    }
				    } catch (...) {
					    native.WriteLog(
					        log::Level::Error,
					        "Cannot return shared GLX context to pool"
					    );
				    }
			    }
			    if (owned.drawable) {
				    glXDestroyContext(owned.display, owned.context);
			    } else {
				    native.GetDispatcher().DeleteAssociatedContextAMD(owned.context);
			    }
		    };
		if (!pool.pop(entry)) {
			device.WithCurrent([&] {
				entry.display = glXGetCurrentDisplay();
				entry.drawable = glXGetCurrentDrawable();
				auto const drawable = entry.drawable;
				auto const display = entry.display;
				if (!drawable) {
					auto const GetId = reinterpret_cast<PFNGLXGETCONTEXTGPUIDAMDPROC>(
					    glXGetProcAddress(reinterpret_cast<GLubyte const*>("glXGetContextGPUIDAMD"))
					);
					if (!GetId || !gl.CreateAssociatedContextAMD) {
						throw std::runtime_error("AMD GLX context sharing unavailable");
					}
					entry.context =
					    gl.CreateAssociatedContextAMD(GetId(device.Get()), device.Get());
				} else {
					int id{}, screen{};
					if (glXQueryContext(display, device.Get(), GLX_FBCONFIG_ID, &id) ||
					    glXQueryContext(display, device.Get(), GLX_SCREEN, &screen)) {
						throw std::runtime_error("Missing GLX configuration");
					}
					int const attrs[]{GLX_FBCONFIG_ID, id, 0};
					int count{};
					auto* configs = glXChooseFBConfig(display, screen, attrs, &count);
					boost::scope::defer_guard release{[&]() noexcept {
						if (configs) {
							XFree(configs);
						}
					}};
					if (!configs || !count) {
						throw std::runtime_error("Cannot match GLX configuration");
					}
					entry.context =
					    glXCreateNewContext(display, configs[0], GLX_RGBA_TYPE, device.Get(), True);
				}
				if (!entry.context) {
					throw std::runtime_error("Cannot create shared GLX context");
				}
			});
		}
		entry.dispatcher = &gl;
		std::optional<SharedContext> lease;
		boost::scope::scope_fail rollback{std::bind_front(std::ref(Retire), std::cref(entry))};
		entry.WithCurrent([&] {
			if (!entry.vertex_array) {
#if !defined(NDEBUG)
				BindDebugOutput(gl, &device.GetSinkSystem());
#endif
				gl.GenVertexArrays(1, &entry.vertex_array);
				gl.GenFramebuffers(1, &entry.read_framebuffer);
				gl.GenFramebuffers(1, &entry.draw_framebuffer);
				if (auto const error = gl.GetError(); error != GL_NO_ERROR) {
					device.LogAndThrow(error, "Creating shared OpenGL context objects");
				}
				if (!entry.vertex_array || !entry.read_framebuffer || !entry.draw_framebuffer) {
					throw std::runtime_error("Cannot create shared GLX context objects");
				}
			}

			lease.emplace(entry, std::move(Retire));
			rollback.set_active(false);
			Invoke(std::move(*lease));
		});
	}

	void GLXLogicalDeviceHeader::PooledContext::WithCurrent(
	    std::move_only_function<void()>&& Invoke
	) const {
		auto const& gl = *dispatcher;

		auto const previous = glXGetCurrentContext();
		auto* prior = glXGetCurrentDisplay();
		auto const draw = glXGetCurrentDrawable();
		auto const read = glXGetCurrentReadDrawable();
		auto const associated =
		    gl.GetCurrentAssociatedContextAMD ? gl.GetCurrentAssociatedContextAMD() : nullptr;

		if (!(drawable ? glXMakeContextCurrent(display, drawable, drawable, context) :
		                 gl.MakeAssociatedContextCurrentAMD(context))) {
			throw std::runtime_error("Cannot bind shared GLX context");
		}
		boost::scope::defer_guard restore{[&]() noexcept {
			if (!drawable) {
				gl.MakeAssociatedContextCurrentAMD(nullptr);
			}
			if (associated) {
				gl.MakeAssociatedContextCurrentAMD(associated);
			} else if (previous || drawable) {
				glXMakeContextCurrent(previous ? prior : display, draw, read, previous);
			}
		}};

		Invoke();
	}

	void GLXDevice::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		if (!Invoke) {
			throw std::invalid_argument("OpenGL context callback is empty");
		}
		auto const owner = *this;
		if (!owner.Get()) {
			throw std::logic_error("Cannot bind an empty GLX logical device");
		}
		auto const& header = owner.GetHeader();
		std::lock_guard lock(header.current_mutex);
		auto const& api = header.dispatcher;
		auto const previous = glXGetCurrentContext();
		auto* display = previous ? glXGetCurrentDisplay() : header.display;
		auto const draw = glXGetCurrentDrawable();
		auto const read = glXGetCurrentReadDrawable();
		auto const associated =
		    api.GetCurrentAssociatedContextAMD && api.MakeAssociatedContextCurrentAMD ?
		    api.GetCurrentAssociatedContextAMD() :
		    nullptr;
		bool const amd = !header.pbuffer;
		boost::scope::defer_guard restore{
		    [&api, associated, amd, display, draw, read, previous]() noexcept {
			    if (associated) {
				    (void)api.MakeAssociatedContextCurrentAMD(associated);
				    return;
			    }
			    if (amd) {
				    (void)api.MakeAssociatedContextCurrentAMD(nullptr);
				    if (!previous) {
					    return;
				    }
			    }
			    (void)glXMakeContextCurrent(display, draw, read, previous);
		    }
		};
		auto const bound = amd ?
		    api.MakeAssociatedContextCurrentAMD(owner.Get()) :
		    glXMakeContextCurrent(header.display, header.pbuffer, header.pbuffer, owner.Get());
		if (!bound) {
			std::runtime_error const failure(
			    std::format(
			        "GLX returned False binding context {} on {}",
			        static_cast<void*>(owner.Get()),
			        XDisplayString(header.display)
			    )
			);
			owner.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
			throw failure;
		}
		Invoke();
	}

	GLXLogicalDeviceHeader::~GLXLogicalDeviceHeader() noexcept {
		if (!device || shared_contexts.empty()) {
			return;
		}
		try {
			device.WithCurrent([this] {
				auto const& dispatcher = device.GetDispatcher();
				bool const amd = dispatcher.GetCurrentAssociatedContextAMD &&
				    dispatcher.GetCurrentAssociatedContextAMD() == device.Get();
				auto* display = glXGetCurrentDisplay();
				PooledContext entry{};
				while (shared_contexts.pop(entry)) {
					auto const context = entry.context;
					if (amd) {
						(void)dispatcher.DeleteAssociatedContextAMD(context);
					} else {
						glXDestroyContext(display, context);
					}
				}
			});
		} catch (std::exception const&) {
			/** @brief Never issue GL commands against an unrelated current context. */
		}
	}

	void GLXDeviceHeader::InternalDestroy(
	    GLXDeviceHeader const& header,
	    GLXContext context
	) noexcept {
		if (header.pbuffer) {
			glXDestroyContext(header.display, context);
			glXDestroyPbuffer(header.display, header.pbuffer);
		} else {
			(void)header.dispatcher.DeleteAssociatedContextAMD(context);
		}
		if (header.display) {
			(void)XCloseDisplay(header.display);
		}
	}
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)
} // namespace fyuu_rhi::opengl

namespace fyuu_rhi {
	opengl::LogicalDevice CreateLogicalDevice<opengl::PhysicalDevice>::operator()(
	    std::span<log::Sink* const> sinks
	) const {
		auto const Prepare = [](auto& gl) {
			int version{};
#if !defined(_WIN32)
			if constexpr (
			    std::is_same_v<std::remove_cvref_t<decltype(gl)>, opengl::EGLDeviceDispatcher>
			) {
				auto const Resolve = [](char const* name) noexcept -> GLADapiproc {
#if defined(__ANDROID__)
					if (auto* address = dlsym(RTLD_DEFAULT, name)) {
						return reinterpret_cast<GLADapiproc>(address);
					}
#endif
					return reinterpret_cast<GLADapiproc>(eglGetProcAddress(name));
				};
#if defined(__ANDROID__)
				version = gladLoadGLES2Context(&gl, Resolve);
#else
				version = gladLoadGLContext(&gl, Resolve);
#endif
			} else
#endif
			{
				version = gladLoaderLoadGLContext(&gl);
			}
			if (!version) {
				throw std::runtime_error("GLAD could not load the OpenGL logical device context");
			}
			gl.buffer = SelectBufferStrategy(gl);
			gl.texture = SelectTextureStrategy(gl);
			gl.sampler = SelectSamplerStrategy(gl);
		};
		auto const BindSinks = [sinks](auto& device) {
			auto& system = device.GetSinkSystem();
			system.Rebind(sinks);
#if !defined(NDEBUG)
			opengl::BindDebugOutput(device.GetDispatcher(), &system);
#endif
		};
		auto const instance = physical_device.context.GetInstance();
#if defined(_WIN32)
		auto const& api = instance.GetDispatcher();
		auto device = std::visit(
		    [&](auto id) -> opengl::WGLDevice {
			    using Id = decltype(id);
			    HWND window{};
			    HDC dc{};
			    HGLRC context{};
			    boost::scope::scope_fail rollback{[&]() noexcept {
				    if constexpr (std::is_same_v<Id, UINT>) {
					    if (context) {
						    (void)api.DeleteAssociatedContextAMD(context);
					    }
				    } else {
					    if (context) {
						    (void)wglDeleteContext(context);
					    }
					    if constexpr (std::is_same_v<Id, HGPUNV>) {
						    if (dc) {
							    (void)api.DeleteDCNV(dc);
						    }
					    } else if (window) {
						    if (dc) {
							    (void)ReleaseDC(window, dc);
						    }
						    (void)DestroyWindow(window);
					    }
				    }
			    }};
			    if constexpr (std::is_same_v<Id, UINT>) {
				    context = api.CreateAssociatedContextAMD(id);
			    } else {
				    if constexpr (std::is_same_v<Id, HGPUNV>) {
					    HGPUNV const mask[]{id, nullptr};
					    dc = api.CreateAffinityDCNV(mask);
				    } else {
					    window = CreateWindowEx(
					        0,
					        opengl::s_class_name,
					        TEXT(""),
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
						    instance.LogAndThrow(
						        HRESULT_FROM_WIN32(GetLastError()),
						        "CreateWindowEx"
						    );
					    }
					    SetLastError(ERROR_SUCCESS);
					    dc = GetDC(window);
				    }
				    if (!dc) {
					    auto const error = GetLastError();
					    instance.LogAndThrow(
					        HRESULT_FROM_WIN32(error ? error : ERROR_GEN_FAILURE),
					        std::is_same_v<Id, HGPUNV> ? "wglCreateAffinityDCNV" : "GetDC"
					    );
				    }
				    PIXELFORMATDESCRIPTOR const format{
				        .nSize = sizeof(PIXELFORMATDESCRIPTOR),
				        .nVersion = 1,
				        .dwFlags = PFD_SUPPORT_OPENGL |
				            (std::is_same_v<Id, HGPUNV> ? 0u :
							                              PFD_DRAW_TO_WINDOW | PFD_DOUBLEBUFFER),
				        .iPixelType = PFD_TYPE_RGBA,
				        .cColorBits = 32
				    };
				    auto const selected = ChoosePixelFormat(dc, &format);
				    if (!selected || !SetPixelFormat(dc, selected, &format)) {
					    instance.LogAndThrow(
					        HRESULT_FROM_WIN32(GetLastError()),
					        selected ? "SetPixelFormat" : "ChoosePixelFormat"
					    );
				    }
				    context = wglCreateContext(dc);
			    }
			    if (!context) {
				    instance.LogAndThrow(
				        HRESULT_FROM_WIN32(GetLastError()),
				        std::is_same_v<Id, UINT> ? "wglCreateAssociatedContextAMD" :
				                                   "wglCreateContext"
				    );
			    }
			    opengl::WGLDevice result;
			    auto const previous = wglGetCurrentContext();
			    auto const previous_dc = wglGetCurrentDC();
			    auto const associated =
			        api.GetCurrentAssociatedContextAMD && api.MakeAssociatedContextCurrentAMD ?
			        api.GetCurrentAssociatedContextAMD() :
			        nullptr;
			    boost::scope::defer_guard restore{
			        [&api, previous, previous_dc, associated]() noexcept {
				        if (associated) {
					        (void)api.MakeAssociatedContextCurrentAMD(associated);
					        return;
				        }
				        if constexpr (std::is_same_v<Id, UINT>) {
					        (void)api.MakeAssociatedContextCurrentAMD(nullptr);
					        if (!previous) {
						        return;
					        }
				        }
				        (void)wglMakeCurrent(previous_dc, previous);
			        }
			    };
			    if (!(dc ? wglMakeCurrent(dc, context) :
				           api.MakeAssociatedContextCurrentAMD(context))) {
				    instance.LogAndThrow(
				        HRESULT_FROM_WIN32(GetLastError()),
				        dc ? "wglMakeCurrent" : "wglMakeAssociatedContextCurrentAMD"
				    );
			    }
			    opengl::WGLDeviceDispatcher gl{{}, api};
			    Prepare(gl);
			    result = opengl::WGLDevice{
			        context,
			        window,
			        dc,
			        nullptr,
			        std::move(gl),
			        cache::DiskCache{instance.GetCacheDirectory()}
			    };
			    rollback.set_active(false);
			    BindSinks(result);
			    return result;
		    },
		    physical_device.native
		);
		return opengl::LogicalDevice{opengl::DummyHandle::Valid, std::move(device)};
#else
		auto const CreateEGL = [&Prepare,
		                        &BindSinks](opengl::EGLInstance const& owner, EGLDeviceEXT id) {
			auto const& platform = owner.GetDispatcher();
			auto const display = id ?
			    platform.GetPlatformDisplayEXT(EGL_PLATFORM_DEVICE_EXT, id, nullptr) :
			    owner.Get();
			if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
				owner.LogAndThrow(eglGetError(), "eglInitialize");
			}
#if defined(__ANDROID__)
			constexpr auto api = EGL_OPENGL_ES_API;
			constexpr auto renderable = EGL_OPENGL_ES3_BIT_KHR;
			constexpr EGLint context_attributes[]{EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
#else
			constexpr auto api = EGL_OPENGL_API;
			constexpr auto renderable = EGL_OPENGL_BIT;
			constexpr EGLint context_attributes[]{EGL_NONE};
#endif
			auto const previous = eglQueryAPI();
			if (!eglBindAPI(api)) {
				owner.LogAndThrow(eglGetError(), "eglBindAPI");
			}
			boost::scope::defer_guard restore{[previous]() noexcept {
				(void)eglBindAPI(previous);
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
				owner.LogAndThrow(eglGetError(), "eglChooseConfig");
			}
			if (!count) {
				std::runtime_error const failure(
				    "No EGL configuration supports a pbuffer for this device"
				);
				owner.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
				throw failure;
			}
			constexpr EGLint size[]{EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
			auto const surface = eglCreatePbufferSurface(display, config, size);
			if (surface == EGL_NO_SURFACE) {
				owner.LogAndThrow(eglGetError(), "eglCreatePbufferSurface");
			}
			boost::scope::scope_fail release_surface{[display, surface]() noexcept {
				(void)eglDestroySurface(display, surface);
			}};
			auto const context =
			    eglCreateContext(display, config, EGL_NO_CONTEXT, context_attributes);
			if (context == EGL_NO_CONTEXT) {
				owner.LogAndThrow(eglGetError(), "eglCreateContext");
			}
			boost::scope::scope_fail release_context{[display, context]() noexcept {
				(void)eglDestroyContext(display, context);
			}};
			opengl::EGLDevice device;
			auto const current = eglGetCurrentContext();
			auto const target = current ? eglGetCurrentDisplay() : display;
			auto const draw = eglGetCurrentSurface(EGL_DRAW);
			auto const read = eglGetCurrentSurface(EGL_READ);
			if (!eglMakeCurrent(display, surface, surface, context)) {
				owner.LogAndThrow(eglGetError(), "eglMakeCurrent");
			}
			boost::scope::defer_guard restore_context{[target, draw, read, current]() noexcept {
				(void)eglMakeCurrent(target, draw, read, current);
			}};
			opengl::EGLDeviceDispatcher gl{{}, platform};
			Prepare(gl);
			device = opengl::EGLDevice{
			    context,
			    display,
			    surface,
			    std::move(gl),
			    cache::DiskCache{owner.GetCacheDirectory()}
			};
			release_context.set_active(false);
			release_surface.set_active(false);
			BindSinks(device);
			return opengl::EGLLogicalDevice{opengl::DummyHandle::Valid, std::move(device)};
		};
#if defined(__ANDROID__)
		return CreateEGL(instance, physical_device.native);
#else
		return std::visit(
		    [&](auto const& owner, auto id) -> opengl::LogicalDevice {
			    using Platform = std::remove_cvref_t<decltype(owner)>;
			    using Id = decltype(id);
			    if constexpr (
			        std::is_same_v<Platform, opengl::EGLInstance> &&
			        std::is_same_v<Id, EGLDeviceEXT>
			    ) {
				    return {CreateEGL(owner, id)};
			    } else if constexpr (
			        std::is_same_v<Platform, opengl::GLXInstance> &&
			        (std::is_same_v<Id, unsigned int> || std::is_same_v<Id, int>)
			    ) {
				    auto const& platform = owner.GetDispatcher();
				    auto const* name = XDisplayString(owner.Get());
				    errno = 0;
				    auto* display = XOpenDisplay(name);
				    if (!display) {
					    std::system_error const failure(
					        errno ? errno : ENODEV,
					        std::generic_category(),
					        name
					    );
					    owner.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
					    throw failure;
				    }
				    GLXPbuffer buffer{};
				    GLXContext context{};
				    boost::scope::scope_fail rollback{[&]() noexcept {
					    if (context) {
						    if constexpr (std::is_same_v<Id, unsigned int>) {
							    (void)platform.DeleteAssociatedContextAMD(context);
						    } else {
							    glXDestroyContext(display, context);
						    }
					    }
					    if (buffer) {
						    glXDestroyPbuffer(display, buffer);
					    }
					    (void)XCloseDisplay(display);
				    }};
				    if constexpr (std::is_same_v<Id, unsigned int>) {
					    context = platform.CreateAssociatedContextAMD(id, nullptr);
				    } else {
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
					    auto* configs = glXChooseFBConfig(display, id, attributes, &count);
					    boost::scope::defer_guard release{[configs]() noexcept {
						    if (configs) {
							    (void)XFree(configs);
						    }
					    }};
					    if (!configs || !count) {
						    std::runtime_error const failure(
						        std::format(
						            "No GLX pbuffer configuration on {} screen {}",
						            name,
						            id
						        )
						    );
						    owner.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
						    throw failure;
					    }
					    constexpr int size[]{GLX_PBUFFER_WIDTH, 1, GLX_PBUFFER_HEIGHT, 1, None};
					    buffer = glXCreatePbuffer(display, configs[0], size);
					    if (!buffer) {
						    std::runtime_error const failure(
						        std::format(
						            "glXCreatePbuffer returned None on {} screen {}",
						            name,
						            id
						        )
						    );
						    owner.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
						    throw failure;
					    }
					    context =
					        glXCreateNewContext(display, configs[0], GLX_RGBA_TYPE, nullptr, True);
				    }
				    if (!context) {
					    auto const message = std::format(
					        "GLX returned a null context on {} for device {}",
					        name,
					        id
					    );
					    std::runtime_error const failure(message);
					    owner.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
					    throw failure;
				    }
				    opengl::GLXDevice device;
				    auto const previous = glXGetCurrentContext();
				    auto* target = previous ? glXGetCurrentDisplay() : display;
				    auto const draw = glXGetCurrentDrawable();
				    auto const read = glXGetCurrentReadDrawable();
				    auto const associated = platform.GetCurrentAssociatedContextAMD &&
				            platform.MakeAssociatedContextCurrentAMD ?
				        platform.GetCurrentAssociatedContextAMD() :
				        nullptr;
				    boost::scope::defer_guard restore{
				        [&platform, previous, target, draw, read, associated]() noexcept {
					        if (associated) {
						        (void)platform.MakeAssociatedContextCurrentAMD(associated);
						        return;
					        }
					        if constexpr (std::is_same_v<Id, unsigned int>) {
						        (void)platform.MakeAssociatedContextCurrentAMD(nullptr);
						        if (!previous) {
							        return;
						        }
					        }
					        (void)glXMakeContextCurrent(target, draw, read, previous);
				        }
				    };
				    auto const bound = buffer ?
				        glXMakeContextCurrent(display, buffer, buffer, context) :
				        platform.MakeAssociatedContextCurrentAMD(context);
				    if (!bound) {
					    std::runtime_error const failure(
					        std::format(
					            "GLX returned False binding context {} on {}",
					            static_cast<void*>(context),
					            name
					        )
					    );
					    owner.WriteLog(fyuu_rhi::log::Level::Error, failure.what());
					    throw failure;
				    }
				    opengl::GLXDeviceDispatcher gl{{}, platform};
				    Prepare(gl);
				    device = opengl::GLXDevice{
				        context,
				        display,
				        buffer,
				        std::move(gl),
				        cache::DiskCache{owner.GetCacheDirectory()}
				    };
				    rollback.set_active(false);
				    BindSinks(device);
				    return {
				        opengl::GLXLogicalDevice{opengl::DummyHandle::Valid, std::move(device)}
				    };
			    } else {
				    throw std::invalid_argument(
				        "The OpenGL device identifier does not match its platform"
				    );
			    }
		    },
		    instance.native,
		    physical_device.native
		);
#endif
#endif
	}
} // namespace fyuu_rhi

namespace fyuu_rhi::opengl {
#if defined(_WIN32)
	SinkSystem& WGLDevice::GetSinkSystem() {
		if (!Get()) {
			throw std::logic_error("Cannot access sinks on an empty WGL logical device");
		}
		return GetHeader().sinks;
	}

	void WGLDevice::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		if (Get()) {
			GetHeader().sinks.WriteLog(level, message, location);
		}
	}

	[[noreturn]] void WGLDevice::LogAndThrow(
	    HRESULT result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		std::system_error error{static_cast<int>(result), std::system_category()};
		WriteLog(
		    log::Level::Error,
		    std::format(
		        "{} (HRESULT {:#010x}): {}",
		        operation,
		        static_cast<UINT>(result),
		        error.what()
		    ),
		    location
		);
		throw error;
	}

	[[noreturn]] void WGLDevice::LogAndThrow(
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

	cache::DiskCache& WGLDevice::GetDiskCache() {
		if (!Get()) {
			throw std::logic_error("Cannot access the cache of an empty WGL logical device");
		}
		return GetHeader().disk_cache;
	}

	WGLDeviceDispatcher const& WGLDevice::GetDispatcher() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty WGL logical device");
		}
		return GetHeader().dispatcher;
	}

	void LogicalDeviceHeader::InternalDestroy(LogicalDeviceHeader const&, DummyHandle) noexcept {
	}

	WGLDevice LogicalDevice::GetDevice() const {
		if (Get() == DummyHandle::Empty) {
			throw std::logic_error("Cannot access an empty WGL device context");
		}
		return GetHeader().device;
	}
#else
	SinkSystem& EGLDevice::GetSinkSystem() {
		if (!Get()) {
			throw std::logic_error("Cannot access sinks on an empty EGL logical device");
		}
		return GetHeader().sinks;
	}

	void EGLDevice::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		if (Get()) {
			GetHeader().sinks.WriteLog(level, message, location);
		}
	}

	[[noreturn]] void EGLDevice::LogAndThrow(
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

	[[noreturn]] void EGLDevice::LogAndThrow(
	    EGLint result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		if (result == EGL_SUCCESS) {
			std::runtime_error error{std::format("{} failed without an EGL error code", operation)};
			WriteLog(log::Level::Error, error.what(), location);
			throw error;
		}
		std::system_error error{
		    result,
		    s_egl_error_category,
		    std::format("{} (EGL {:#x})", operation, result)
		};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	cache::DiskCache& EGLDevice::GetDiskCache() {
		if (!Get()) {
			throw std::logic_error("Cannot access the cache of an empty EGL logical device");
		}
		return GetHeader().disk_cache;
	}

	EGLDeviceDispatcher const& EGLDevice::GetDispatcher() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty EGL logical device");
		}
		return GetHeader().dispatcher;
	}

	void EGLLogicalDeviceHeader::InternalDestroy(
	    EGLLogicalDeviceHeader const&,
	    DummyHandle
	) noexcept {
	}

	EGLDevice EGLLogicalDevice::GetDevice() const {
		if (Get() == DummyHandle::Empty) {
			throw std::logic_error("Cannot access an empty EGL device context");
		}
		return GetHeader().device;
	}

#if !defined(__ANDROID__)
	SinkSystem& GLXDevice::GetSinkSystem() {
		if (!Get()) {
			throw std::logic_error("Cannot access sinks on an empty GLX logical device");
		}
		return GetHeader().sinks;
	}

	void GLXDevice::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		if (Get()) {
			GetHeader().sinks.WriteLog(level, message, location);
		}
	}

	[[noreturn]] void GLXDevice::LogAndThrow(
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

	[[noreturn]] void GLXDevice::LogAndThrow(
	    unsigned char result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		char message[512]{};
		XGetErrorText(GetHeader().display, result, message, sizeof(message));
		std::system_error error{
		    result,
		    s_glx_error_category,
		    std::format("{}: {}", operation, message)
		};
		WriteLog(log::Level::Error, error.what(), location);
		throw error;
	}

	cache::DiskCache& GLXDevice::GetDiskCache() {
		if (!Get()) {
			throw std::logic_error("Cannot access the cache of an empty GLX logical device");
		}
		return GetHeader().disk_cache;
	}

	GLXDeviceDispatcher const& GLXDevice::GetDispatcher() const {
		if (!Get()) {
			throw std::logic_error("Cannot access an empty GLX logical device");
		}
		return GetHeader().dispatcher;
	}

	cache::DiskCache& LinuxDevice::GetDiskCache() {
		return std::visit(
		    [](auto& device) -> cache::DiskCache& {
			    return device.GetDiskCache();
		    },
		    native
		);
	}

	void LinuxDevice::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		std::visit(
		    [&Invoke](auto const& device) {
			    device.WithCurrent(std::move(Invoke));
		    },
		    native
		);
	}

	void LinuxDevice::WriteLog(
	    log::Level level,
	    std::string_view message,
	    std::source_location const& location
	) const noexcept {
		std::visit(
		    [&](auto const& device) {
			    device.WriteLog(level, message, location);
		    },
		    native
		);
	}

	[[noreturn]] void LinuxDevice::LogAndThrow(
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

	GLDispatcher const& LinuxDevice::GetDispatcher() const {
		return std::visit(
		    [](auto const& device) -> GLDispatcher const& {
			    return device.GetDispatcher();
		    },
		    native
		);
	}

	void GLXLogicalDeviceHeader::InternalDestroy(
	    GLXLogicalDeviceHeader const&,
	    DummyHandle
	) noexcept {
	}

	GLXDevice GLXLogicalDevice::GetDevice() const {
		if (Get() == DummyHandle::Empty) {
			throw std::logic_error("Cannot access an empty GLX device context");
		}
		return GetHeader().device;
	}

	void LogicalDevice::WithSharedContext(
	    std::move_only_function<void(SharedContext&&)>&& Invoke
	) const {
		std::optional<SharedContext> lease;
		std::visit(
		    [&](auto const& device) {
			    device.WithSharedContext([&](auto&& context) {
				    lease.emplace(SharedContext{std::move(context)});
				    Invoke(std::move(*lease));
			    });
		    },
		    native
		);
	}

	void LogicalDevice::SharedContext::WithCurrent(std::move_only_function<void()>&& Invoke) const {
		std::visit(
		    [&](auto const& context) {
			    context.get().WithCurrent(std::move(Invoke));
		    },
		    native
		);
	}

	LinuxDevice LogicalDevice::GetDevice() const {
		return std::visit(
		    [](auto const& context) {
			    return LinuxDevice{context.GetDevice()};
		    },
		    native
		);
	}
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)
} // namespace fyuu_rhi::opengl

namespace fyuu_rhi {
	void RebindSinks<opengl::LogicalDevice>::operator()(std::span<log::Sink* const> sinks) const {
#if defined(_WIN32) || defined(__ANDROID__)
		auto device = native.GetDevice();
		device.GetSinkSystem().Rebind(sinks);
#else
		std::visit(
		    [sinks](auto const& context) {
			    auto device = context.GetDevice();
			    device.GetSinkSystem().Rebind(sinks);
		    },
		    native.native
		);
#endif
	}
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
