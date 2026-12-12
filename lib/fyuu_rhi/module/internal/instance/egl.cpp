module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cstdint>
#include <initializer_list>

#include <array>

#include <atomic>

#include <system_error>

#include <optional>

#include <string_view>

#include <format>
#endif // !defined(__cpp_lib_modules)
#if defined(__linux__) || defined(__ANDROID__)
#include <boost/scope/unique_resource.hpp>
#include <glad/glad.h>
#include <glad/glad_egl.h>
#endif // defined(__linux__) || defined(__ANDROID__)
#if defined(__linux__) && !defined(__ANDROID__)
#include <cerrno>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <xf86drm.h>
#endif

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:opengl_instance_egl;
#if !defined(__EMSCRIPTEN__)
#if defined(__linux__) || defined(__ANDROID__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :log;
import :cache;
import :instance_factory;
import :instance_dispatch;
import :opengl_data;
import :opengl_instance_common;
import :physical_device_factory;

namespace fyuu_rhi::opengl {
	[[noreturn]] void ThrowEGL(std::string_view operation) {
		throw std::runtime_error(
			std::format(
				"{} failed with EGL error 0x{:04X}",
				operation,
				static_cast<unsigned int>(eglGetError())
			)
		);
	}
} // namespace fyuu_rhi::opengl

namespace {
	using fyuu_rhi::opengl::ThrowEGL;

	std::uint64_t NextInstanceGeneration() noexcept {
		static std::atomic_uint64_t s_generation = 0u;
		return s_generation.fetch_add(1u, std::memory_order_relaxed) + 1u;
	}

	bool HasExtension(char const* extensions, std::string_view extension) noexcept {
		if (!extensions || extension.empty()) {
			return false;
		}
		std::string_view available(extensions);
		auto offset = available.find(extension);
		while (offset != std::string_view::npos) {
			auto left_matches = offset == 0u || available[offset - 1u] == ' ';
			auto end = offset + extension.size();
			auto right_matches = end == available.size() || available[end] == ' ';
			if (left_matches && right_matches) {
				return true;
			}
			offset = available.find(extension, end);
		}
		return false;
	}

#if defined(__linux__) && !defined(__ANDROID__)
	fyuu_rhi::opengl::ManagedDrmFile DuplicateDrmMaster(int descriptor) {
		auto const duplicate = fcntl(descriptor, F_DUPFD_CLOEXEC, 0);
		if (duplicate < 0) {
			throw std::system_error(errno, std::generic_category(), "Cannot duplicate EGL DRM descriptor");
		}
		fyuu_rhi::opengl::ManagedDrmFile file(duplicate, fyuu_rhi::opengl::DrmFileDeleter{});
		if (drmGetNodeTypeFromFd(duplicate) != DRM_NODE_PRIMARY || !drmIsMaster(duplicate)) {
			throw std::invalid_argument("EGL direct display requires a primary DRM node with master permissions");
		}
		return file;
	}

	EGLDisplay CreateDrmDisplay(int descriptor) {
		auto const* extensions = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
		if (!HasExtension(extensions, "EGL_EXT_platform_device") || !eglGetPlatformDisplayEXT ||
		    !eglQueryDevicesEXT || !eglQueryDeviceStringEXT) {
			throw std::runtime_error("EGL direct display requires EGL device enumeration and EGL_EXT_platform_device");
		}
		struct stat drm_node{};
		if (fstat(descriptor, &drm_node) != 0) {
			throw std::system_error(errno, std::generic_category(), "Cannot identify EGL DRM device");
		}
		EGLint count = 0;
		if (!eglQueryDevicesEXT(0, nullptr, &count)) {
			ThrowEGL("eglQueryDevicesEXT");
		}
		std::vector<EGLDeviceEXT> devices(static_cast<std::size_t>(count));
		if (count != 0 && !eglQueryDevicesEXT(count, devices.data(), &count)) {
			ThrowEGL("eglQueryDevicesEXT");
		}
		for (EGLint i = 0; i < count; ++i) {
			auto const device = devices[static_cast<std::size_t>(i)];
			if (!HasExtension(eglQueryDeviceStringEXT(device, EGL_EXTENSIONS), "EGL_EXT_device_drm")) {
				continue;
			}
			auto const* path = eglQueryDeviceStringEXT(device, EGL_DRM_DEVICE_FILE_EXT);
			struct stat egl_node{};
			if (path && stat(path, &egl_node) == 0 && S_ISCHR(egl_node.st_mode) &&
			    egl_node.st_rdev == drm_node.st_rdev) {
				EGLint const attributes[]{EGL_DRM_MASTER_FD_EXT, descriptor, EGL_NONE};
				auto const display = eglGetPlatformDisplayEXT(EGL_PLATFORM_DEVICE_EXT, device, attributes);
				if (display == EGL_NO_DISPLAY) {
					ThrowEGL("eglGetPlatformDisplayEXT(EGL_PLATFORM_DEVICE_EXT)");
				}
				return display;
			}
		}
		throw std::runtime_error("No EGL device matches the DRM master descriptor");
	}

	void RequireEGLDirectDisplay(char const* extensions) {
		for (auto const* required : {"EGL_EXT_output_base", "EGL_EXT_output_drm",
		                             "EGL_EXT_stream_consumer_egloutput", "EGL_KHR_stream",
		                             "EGL_KHR_stream_producer_eglsurface"}) {
			if (!HasExtension(extensions, required)) {
				throw std::runtime_error(std::format("EGL direct display requires {}", required));
			}
		}
		if (!eglGetOutputLayersEXT || !eglOutputLayerAttribEXT || !eglQueryOutputLayerAttribEXT ||
		    !eglCreateStreamKHR || !eglDestroyStreamKHR || !eglStreamConsumerOutputEXT ||
		    !eglCreateStreamProducerSurfaceKHR) {
			throw std::runtime_error("EGL direct-display entry points are unavailable");
		}
	}
#endif // defined(__linux__) && !defined(__ANDROID__)

	EGLDisplay CreateDisplay() {
#if defined(__linux__) && !defined(__ANDROID__)
		auto client_extensions = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
		if (HasExtension(client_extensions,"EGL_EXT_platform_base") &&
			HasExtension(client_extensions,"EGL_MESA_platform_surfaceless") &&
			glad_eglGetPlatformDisplayEXT
		) {
			auto display = eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
			if (display != EGL_NO_DISPLAY) {
				return display;
			}
		}
#endif // defined(__linux__) && !defined(__ANDROID__)
		return eglGetDisplay(EGL_DEFAULT_DISPLAY);
	}

#if defined(__ANDROID__)
	constexpr EGLint config_attributes[]{
		EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
		EGL_RED_SIZE, 8,
		EGL_GREEN_SIZE, 8,
		EGL_BLUE_SIZE, 8,
		EGL_ALPHA_SIZE, 8,
		EGL_DEPTH_SIZE, 24,
		EGL_STENCIL_SIZE, 8,
		EGL_NONE
	};

	constexpr EGLint context_attributes[]{
		EGL_CONTEXT_CLIENT_VERSION, 3,
		EGL_NONE
	};
#else
	constexpr EGLint config_attributes[]{
		EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
		EGL_RED_SIZE, 8,
		EGL_GREEN_SIZE, 8,
		EGL_BLUE_SIZE, 8,
		EGL_ALPHA_SIZE, 8,
		EGL_DEPTH_SIZE, 24,
		EGL_STENCIL_SIZE, 8,
		EGL_NONE
	};

	constexpr EGLint context_attributes[]{
		EGL_CONTEXT_MAJOR_VERSION_KHR, 4,
		EGL_CONTEXT_MINOR_VERSION_KHR, 3,
		EGL_CONTEXT_OPENGL_PROFILE_MASK_KHR,
		EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT_KHR,
#if !defined(NDEBUG)
		EGL_CONTEXT_FLAGS_KHR, EGL_CONTEXT_OPENGL_DEBUG_BIT_KHR,
#endif // !defined(NDEBUG)
		EGL_NONE
	};
#endif // defined(__ANDROID__)

	constexpr EGLint surface_attributes[]{
		EGL_WIDTH, 1,
		EGL_HEIGHT, 1,
		EGL_NONE
	};

} // namespace

namespace fyuu_rhi::opengl {
	EGLThreadContext CreateEGLThreadContext(EGL const* instance) {
		auto display = instance->display.get();
#if defined(__ANDROID__)
		if (!eglBindAPI(EGL_OPENGL_ES_API)) {
			ThrowEGL("eglBindAPI(EGL_OPENGL_ES_API)");
		}
#else
		if (!eglBindAPI(EGL_OPENGL_API)) {
			ThrowEGL("eglBindAPI(EGL_OPENGL_API)");
		}
#endif // defined(__ANDROID__)

		auto native_surface = eglCreatePbufferSurface(
			display,
			instance->config,
			surface_attributes
		);
		if (native_surface == EGL_NO_SURFACE) {
			ThrowEGL("eglCreatePbufferSurface");
		}
		fyuu_rhi::opengl::ManagedEGLSurface surface(
			native_surface,
			fyuu_rhi::opengl::EGLSurfaceDeleter{ display }
		);

		auto native_context = eglCreateContext(
			display,
			instance->config,
			instance->context.get(),
			context_attributes
		);
		if (native_context == EGL_NO_CONTEXT) {
			ThrowEGL("eglCreateContext");
		}
		fyuu_rhi::opengl::ManagedEGLContext context(
			native_context,
			fyuu_rhi::opengl::EGLContextDeleter{ display }
		);
		return {
			std::move(surface),
			std::move(context),
			instance->generation
		};
	}
} // namespace fyuu_rhi::opengl

namespace {

	/// @brief This thread's drawable and context, engaged for the instance it currently serves.
	thread_local std::optional<fyuu_rhi::opengl::EGLThreadContext> s_thread_context;

	fyuu_rhi::opengl::EGLThreadContext& CurrentThreadContext(fyuu_rhi::opengl::EGL const* instance) {
		if (!s_thread_context || s_thread_context->generation != instance->generation) {
			auto current_display = eglGetCurrentDisplay();
			if (current_display != EGL_NO_DISPLAY) {
				(void)eglMakeCurrent(
					current_display,
					EGL_NO_SURFACE,
					EGL_NO_SURFACE,
					EGL_NO_CONTEXT
				);
			}
			s_thread_context.reset();
			s_thread_context.emplace(fyuu_rhi::opengl::CreateEGLThreadContext(instance));
		}
		return *s_thread_context;
	}

	fyuu_rhi::opengl::EGL CreateEGLInstance(
		fyuu_rhi::log::LoggerHandle log,
		fyuu_rhi::cache::CacheHandle cache
#if defined(__linux__) && !defined(__ANDROID__)
		, std::optional<int> drm_master_fd
#endif
	) {
		static bool const s_egl_loaded = gladLoadEGL();
		if (!s_egl_loaded) {
			throw std::runtime_error("Failed to load EGL functions");
		}

#if defined(__linux__) && !defined(__ANDROID__)
		std::optional<fyuu_rhi::opengl::ManagedDrmFile> drm_file;
		if (drm_master_fd) {
			drm_file.emplace(DuplicateDrmMaster(*drm_master_fd));
		}
		auto native_display = drm_file ? CreateDrmDisplay(drm_file->get()) : CreateDisplay();
#else
		auto native_display = CreateDisplay();
#endif
		if (native_display == EGL_NO_DISPLAY) {
			ThrowEGL("eglGetDisplay");
		}
		fyuu_rhi::opengl::ManagedEGLDisplay display(
			native_display,
			fyuu_rhi::opengl::EGLDisplayDeleter{}
		);

		EGLint major = 0;
		EGLint minor = 0;
		if (!eglInitialize(native_display, &major, &minor)) {
			ThrowEGL("eglInitialize");
		}

#if defined(__ANDROID__)
		if (!eglBindAPI(EGL_OPENGL_ES_API)) {
			ThrowEGL("eglBindAPI(EGL_OPENGL_ES_API)");
		}
#else
		auto display_extensions = eglQueryString(native_display, EGL_EXTENSIONS);

		if ((major < 1 || (major == 1 && minor < 5)) && !HasExtension(display_extensions, "EGL_KHR_create_context")) {
			throw std::runtime_error("EGL 1.5 or EGL_KHR_create_context is required");
		}
		if (!eglBindAPI(EGL_OPENGL_API)) {
			ThrowEGL("eglBindAPI(EGL_OPENGL_API)");
		}
#endif // defined(__ANDROID__)

		auto attributes = std::to_array(config_attributes);
#if defined(__linux__) && !defined(__ANDROID__)
		if (drm_file) {
			RequireEGLDirectDisplay(display_extensions);
			/// The same config must allow offscreen pbuffers and EGLStream surfaces.
			attributes[1] |= EGL_STREAM_BIT_KHR;
		}
#endif
		EGLConfig config = nullptr;
		EGLint config_count = 0;
		if (!eglChooseConfig(native_display, attributes.data(), &config, 1, &config_count)) {
			ThrowEGL("eglChooseConfig");
		}
		if (config_count == 0) {
			throw std::runtime_error("No compatible EGL configuration was found");
		}

		auto native_surface = eglCreatePbufferSurface(native_display, config, surface_attributes);
		if (native_surface == EGL_NO_SURFACE) {
			ThrowEGL("eglCreatePbufferSurface");
		}
		fyuu_rhi::opengl::ManagedEGLSurface surface(
			native_surface,
			fyuu_rhi::opengl::EGLSurfaceDeleter{ native_display }
		);

		auto native_context = eglCreateContext(native_display, config, EGL_NO_CONTEXT, context_attributes);

		if (native_context == EGL_NO_CONTEXT) {
			ThrowEGL("eglCreateContext");
		}

		fyuu_rhi::opengl::ManagedEGLContext context(native_context, fyuu_rhi::opengl::EGLContextDeleter{ native_display });

		if (!eglMakeCurrent(native_display, native_surface, native_surface, native_context)) {
			ThrowEGL("eglMakeCurrent");
		}

		fyuu_rhi::opengl::InitializeOpenGL();
		return fyuu_rhi::opengl::EGL{
		    {std::move(log), std::move(cache), NextInstanceGeneration(),
		     fyuu_rhi::opengl::WindowSystem::EGL},
#if defined(__linux__) && !defined(__ANDROID__)
		    std::move(drm_file),
#endif
		    std::move(display),
		    config,
		    std::move(surface),
		    std::move(context)
		};
	}

} // namespace

namespace fyuu_rhi::opengl {

#if defined(__linux__) && !defined(__ANDROID__)
	void DrmFileDeleter::operator()(int descriptor) const noexcept {
		(void)close(descriptor);
	}

	void EGLPresentationDrawableDeleter::operator()(EGLPresentationDrawable const& drawable) const noexcept {
		if (drawable.surface != EGL_NO_SURFACE) {
			(void)eglDestroySurface(display, drawable.surface);
		}
		if (drawable.stream != EGL_NO_STREAM_KHR) {
			(void)eglDestroyStreamKHR(display, drawable.stream);
		}
		if (drawable.layer != EGL_NO_OUTPUT_LAYER_EXT) {
			(void)eglOutputLayerAttribEXT(display, drawable.layer, EGL_SWAP_INTERVAL_EXT,
			                            drawable.original_swap_interval);
		}
	}
#endif

	void EGLDisplayDeleter::operator()(EGLDisplay display) const noexcept {
		(void)eglTerminate(display);
	}

	void EGLSurfaceDeleter::operator()(EGLSurface surface) const noexcept {
		(void)eglDestroySurface(
			display,
			surface
		);
	}

	void EGLContextDeleter::operator()(EGLContext context) const noexcept {
		if (eglGetCurrentContext() == context) {
			(void)eglMakeCurrent(
				display,
				EGL_NO_SURFACE,
				EGL_NO_SURFACE,
				EGL_NO_CONTEXT
			);
		}
		(void)eglDestroyContext(
			display,
			context
		);
	}

} // namespace fyuu_rhi::opengl

namespace fyuu_rhi {

	template <>
	struct CreateInstance<opengl::EGL> {
		/// @brief Diagnostics handed over to the created instance.
		fyuu_rhi::log::LoggerHandle log_handle;
		/// @brief Cache handed over to the created instance.
		fyuu_rhi::cache::CacheHandle cache_handle;
#if defined(__linux__) && !defined(__ANDROID__)
		std::optional<int> drm_master_fd;
#endif

		opengl::EGL operator()() {
#if defined(__linux__) && !defined(__ANDROID__)
			return CreateEGLInstance(std::move(log_handle), std::move(cache_handle), drm_master_fd);
#else
			return CreateEGLInstance(std::move(log_handle), std::move(cache_handle));
#endif
		}
	};

	template <>
	struct ShareContextOnCurrentThread<opengl::EGL> {
		opengl::EGL const* instance;

		void operator()() const {
			auto& context = CurrentThreadContext(instance);
			if (!eglMakeCurrent(
				instance->display.get(),
				context.surface.get(),
				context.surface.get(),
				context.context.get()
			)) {
				ThrowEGL("eglMakeCurrent");
			}
		}
	};

	template <>
	struct EnumeratePhysicalDevices<opengl::EGL> {
		opengl::EGL const* instance;

		std::vector<PhysicalDevice> operator()() const {
			std::vector<PhysicalDevice> physical_devices;
			physical_devices.emplace_back(
				MakePhysicalDevice(opengl::PhysicalDevice{
				    instance->log.get(), instance->cache.get(), instance
				})
			);
			return physical_devices;
		}
	};

} // namespace fyuu_rhi
#endif // defined(__linux__) || defined(__ANDROID__)
#endif // !defined(__EMSCRIPTEN__)
