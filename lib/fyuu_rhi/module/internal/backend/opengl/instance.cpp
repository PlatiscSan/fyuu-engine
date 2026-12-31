module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <vector>

#include <functional>

#include <system_error>

#include <shared_mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <Windows.h>
#endif // defined(_WIN32)
#include <glad/gl.h>
#if defined(_WIN32)
#include <glad/wgl.h>
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#if !defined(__ANDROID__)
#include <GL/glx.h>
#include <GL/glxext.h>
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi:opengl_instance;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :opengl_shared_handle;
import :core;
import :instance;
import :instance_dispatching;

namespace fyuu_rhi::opengl {

#if !defined(_WIN32)
	extern std::error_category const& s_egl_error_category;
#if !defined(__ANDROID__)
	extern std::error_category const& s_glx_error_category;
#endif // !defined(__ANDROID__)
#endif // !defined(_WIN32)

	/** @brief Routes OpenGL diagnostics to the currently bound sinks. */
	class SinkSystem {
		mutable std::shared_mutex m_mutex;
		std::vector<log::Sink*> m_sinks;

	public:
		void Unbind() noexcept;

		/** @brief Validate before replacing the borrowed sinks for one source. */
		void Rebind(std::span<log::Sink* const> sinks);

		/** @brief Keep the registration alive until all synchronous callbacks return. */
		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;
	};

#if !defined(NDEBUG)
	void BindDebugOutput(GladGLContext const& gl, SinkSystem const* sinks);
#endif

#if defined(_WIN32)
	inline constexpr TCHAR s_class_name[] = TEXT("FyuuRHI.OpenGL");

	struct WGLDispatcher {
		PFNWGLGETEXTENSIONSSTRINGARBPROC GetExtensionsStringARB{};
		PFNWGLGETEXTENSIONSSTRINGEXTPROC GetExtensionsStringEXT{};
		PFNWGLCHOOSEPIXELFORMATARBPROC ChoosePixelFormatARB{};
		PFNWGLCREATECONTEXTATTRIBSARBPROC CreateContextAttribsARB{};
		PFNWGLCREATEPBUFFERARBPROC CreatePbufferARB{};
		PFNWGLGETPBUFFERDCARBPROC GetPbufferDCARB{};
		PFNWGLRELEASEPBUFFERDCARBPROC ReleasePbufferDCARB{};
		PFNWGLDESTROYPBUFFERARBPROC DestroyPbufferARB{};
		PFNWGLSWAPINTERVALEXTPROC SwapIntervalEXT{};
		PFNWGLENUMGPUSNVPROC EnumGpusNV{};
		PFNWGLCREATEAFFINITYDCNVPROC CreateAffinityDCNV{};
		PFNWGLDELETEDCNVPROC DeleteDCNV{};
		PFNWGLGETGPUIDSAMDPROC GetGPUIDsAMD{};
		PFNWGLCREATEASSOCIATEDCONTEXTAMDPROC CreateAssociatedContextAMD{};
		PFNWGLCREATEASSOCIATEDCONTEXTATTRIBSAMDPROC CreateAssociatedContextAttribsAMD{};
		PFNWGLGETCURRENTASSOCIATEDCONTEXTAMDPROC GetCurrentAssociatedContextAMD{};
		PFNWGLMAKEASSOCIATEDCONTEXTCURRENTAMDPROC MakeAssociatedContextCurrentAMD{};
		PFNWGLDELETEASSOCIATEDCONTEXTAMDPROC DeleteAssociatedContextAMD{};
	};

	struct WGLInstanceHeader {
		std::filesystem::path cache_directory;
		HDC dc;
		WGLDispatcher dispatcher;
		mutable SinkSystem sinks{};

		static void InternalDestroy(WGLInstanceHeader const& header, HWND window) noexcept;
	};
#else
	struct EGLDispatcher {
		decltype(&eglGetDisplay) GetDisplay{};
		PFNEGLQUERYDEVICESEXTPROC QueryDevicesEXT{};
		PFNEGLQUERYDEVICESTRINGEXTPROC QueryDeviceStringEXT{};
		PFNEGLGETPLATFORMDISPLAYEXTPROC GetPlatformDisplayEXT{};
		PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC CreatePlatformWindowSurfaceEXT{};
		PFNEGLSWAPBUFFERSWITHDAMAGEKHRPROC SwapBuffersWithDamageKHR{};
	};

	struct EGLInstanceHeader {
		std::filesystem::path cache_directory;
		EGLDispatcher dispatcher;
		mutable SinkSystem sinks{};

		static void InternalDestroy(EGLInstanceHeader const& header, EGLDisplay display) noexcept;
	};
#if !defined(__ANDROID__)
	struct GLXDispatcher {
		decltype(&glXQueryVersion) QueryVersion{};
		PFNGLXCREATECONTEXTATTRIBSARBPROC CreateContextAttribsARB{};
		PFNGLXSWAPINTERVALEXTPROC SwapIntervalEXT{};
		PFNGLXQUERYRENDERERINTEGERMESAPROC QueryRendererIntegerMESA{};
		PFNGLXQUERYRENDERERSTRINGMESAPROC QueryRendererStringMESA{};
		PFNGLXGETGPUIDSAMDPROC GetGPUIDsAMD{};
		PFNGLXCREATEASSOCIATEDCONTEXTAMDPROC CreateAssociatedContextAMD{};
		PFNGLXCREATEASSOCIATEDCONTEXTATTRIBSAMDPROC CreateAssociatedContextAttribsAMD{};
		PFNGLXGETCURRENTASSOCIATEDCONTEXTAMDPROC GetCurrentAssociatedContextAMD{};
		PFNGLXMAKEASSOCIATEDCONTEXTCURRENTAMDPROC MakeAssociatedContextCurrentAMD{};
		PFNGLXDELETEASSOCIATEDCONTEXTAMDPROC DeleteAssociatedContextAMD{};
	};

	struct GLXInstanceHeader {
		std::filesystem::path cache_directory;
		GLXDispatcher dispatcher;
		mutable SinkSystem sinks{};

		static void InternalDestroy(GLXInstanceHeader const& header, Display* display) noexcept;
	};
#endif
#endif

#if defined(_WIN32)
	class WGLInstance final : public OpenGLSharedHandle<HWND, WGLInstanceHeader> {
		using Base = OpenGLSharedHandle<HWND, WGLInstanceHeader>;

	public:
		using Base::Base;

		[[nodiscard]] WGLDispatcher const& GetDispatcher() const noexcept;

		[[nodiscard]] HDC GetDeviceContext() const noexcept;

		[[nodiscard]] std::filesystem::path const& GetCacheDirectory() const noexcept;

		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;

		/** @brief Reports a failed WGL operation and throws its HRESULT as a system error. */
		[[noreturn]] void LogAndThrow(
		    HRESULT result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Reports a failed OpenGL operation with its native error code. */
		[[noreturn]] void LogAndThrow(
		    GLenum result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		[[nodiscard]] SinkSystem& GetSinkSystem() const noexcept;
	};
#else
	class EGLInstance final : public OpenGLSharedHandle<EGLDisplay, EGLInstanceHeader> {
		using Base = OpenGLSharedHandle<EGLDisplay, EGLInstanceHeader>;

	public:
		using Base::Base;

		[[nodiscard]] EGLDispatcher const& GetDispatcher() const noexcept;

		[[nodiscard]] std::filesystem::path const& GetCacheDirectory() const noexcept;

		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;

		/** @brief Reports a failed OpenGL operation with its native error code. */
		[[noreturn]] void LogAndThrow(
		    GLenum result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Reports a failed EGL operation with its native error code. */
		[[noreturn]] void LogAndThrow(
		    EGLint result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		[[nodiscard]] SinkSystem& GetSinkSystem() const noexcept;
	};

#if !defined(__ANDROID__)
	class GLXInstance final : public OpenGLSharedHandle<Display*, GLXInstanceHeader> {
		using Base = OpenGLSharedHandle<Display*, GLXInstanceHeader>;

	public:
		using Base::Base;

		[[nodiscard]] GLXDispatcher const& GetDispatcher() const noexcept;

		[[nodiscard]] std::filesystem::path const& GetCacheDirectory() const noexcept;

		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;

		/** @brief Reports a failed OpenGL operation with its native error code. */
		[[noreturn]] void LogAndThrow(
		    GLenum result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Reports a failed GLX operation with its native error code. */
		[[noreturn]] void LogAndThrow(
		    unsigned char result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		[[nodiscard]] SinkSystem& GetSinkSystem() const noexcept;
	};

	struct LinuxInstance {
		std::variant<EGLInstance, GLXInstance> native;

		[[nodiscard]] std::filesystem::path const& GetCacheDirectory() const;

		void WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) const noexcept;

		/** @brief Reports a failed OpenGL operation with its native error code. */
		[[noreturn]] void LogAndThrow(
		    GLenum result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		[[nodiscard]] SinkSystem& GetSinkSystem() const;
	};
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)

#if defined(_WIN32)
	using Instance = WGLInstance;
#elif defined(__ANDROID__)
	using Instance = EGLInstance;
#else
	using Instance = LinuxInstance;
#endif

#if defined(_WIN32)
	struct WGLContextHeader {
		WGLInstance instance;
		HDC dc;
		HPBUFFERARB pbuffer;
		GladGLContext gl{};
		mutable SinkSystem sinks{};

		static void InternalDestroy(WGLContextHeader const& header, HGLRC context) noexcept;
	};

	class WGLContext final : public OpenGLSharedHandle<HGLRC, WGLContextHeader> {
		using Base = OpenGLSharedHandle<HGLRC, WGLContextHeader>;
#else
	struct EGLContextHeader {
		EGLInstance instance;
		EGLDisplay display;
		EGLSurface surface;
		GladGLContext gl{};
		mutable SinkSystem sinks{};

		static void InternalDestroy(EGLContextHeader const& header, EGLContext context) noexcept;
	};

	class SharedEGLContext final : public OpenGLSharedHandle<EGLContext, EGLContextHeader> {
		using Base = OpenGLSharedHandle<EGLContext, EGLContextHeader>;
#endif

	public:
		using Base::Base;

		[[nodiscard]] auto GetInstance() const -> decltype(GetHeader().instance);

		[[nodiscard]] SinkSystem& GetSinkSystem() const noexcept;

		[[nodiscard]] GladGLContext& GetDispatcher() noexcept;

		void WithCurrent(std::move_only_function<void()>&& Invoke) const;
	};

#if defined(__linux__) && !defined(__ANDROID__)
	struct GLXContextHeader {
		GLXInstance instance;
		GLXPbuffer pbuffer;
		GladGLContext gl{};
		mutable SinkSystem sinks{};

		static void InternalDestroy(GLXContextHeader const& header, GLXContext context) noexcept;
	};

	class SharedGLXContext final : public OpenGLSharedHandle<GLXContext, GLXContextHeader> {
		using Base = OpenGLSharedHandle<GLXContext, GLXContextHeader>;

	public:
		using Base::Base;

		[[nodiscard]] GLXInstance GetInstance() const;

		[[nodiscard]] SinkSystem& GetSinkSystem() const noexcept;

		[[nodiscard]] GladGLContext& GetDispatcher() noexcept;

		void WithCurrent(std::move_only_function<void()>&& Invoke) const;
	};

	struct SharedContext {
		std::variant<SharedEGLContext, SharedGLXContext> native;

		[[nodiscard]] LinuxInstance GetInstance() const;

		[[nodiscard]] SinkSystem& GetSinkSystem() const;

		void WithCurrent(std::move_only_function<void()>&& Invoke) const;

		[[nodiscard]] GladGLContext& GetDispatcher();
	};
#endif

#if defined(_WIN32)
	struct WGLPhysicalDevice {
		WGLContext context;
		std::variant<std::monostate, HGPUNV, UINT> native;
	};

	using PhysicalDevice = WGLPhysicalDevice;
#elif defined(__ANDROID__)
	struct EGLPhysicalDevice {
		SharedEGLContext context;
		EGLDeviceEXT native{EGL_NO_DEVICE_EXT};
	};

	using PhysicalDevice = EGLPhysicalDevice;
#else
	struct LinuxPhysicalDevice {
		SharedContext context;
		std::variant<std::monostate, EGLDeviceEXT, unsigned int, int>
		    native; ///< AMD GPU ID or X screen.
	};

	using PhysicalDevice = LinuxPhysicalDevice;
#endif

	[[nodiscard]] Instance CreateInstance(InstanceDescriptor const& descriptor);
} // namespace fyuu_rhi::opengl

namespace fyuu_rhi {
	template <> struct EnumeratePhysicalDevices<opengl::Instance> {
		opengl::Instance const& instance;

		[[nodiscard]] std::vector<opengl::PhysicalDevice> operator()() const;
	};

	template <> struct RebindSinks<opengl::Instance> {
		opengl::Instance& instance;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	template <> struct GetInfo<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const& physical_device;

		[[nodiscard]] details::PhysicalDeviceInfo operator()() const;
	};

	template <> struct GetCapabilities<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const& physical_device;

		[[nodiscard]] details::PhysicalDeviceCapabilities operator()() const;
	};

	template <> struct GetMeshShaderLimits<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const& physical_device;

		[[nodiscard]] std::optional<details::MeshShaderLimits> operator()() const;
	};
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
