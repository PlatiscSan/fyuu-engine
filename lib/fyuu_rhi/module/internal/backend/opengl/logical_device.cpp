module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <functional>

#include <mutex>

#if defined(__linux__) && !defined(__ANDROID__)
#include <variant>
#endif

#include <string_view>

#include <source_location>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <boost/lockfree/queue.hpp>
#include <boost/scope/unique_resource.hpp>
#if defined(_WIN32)
#include <Windows.h>
#endif // defined(_WIN32)
#include <glad/gl.h>
#if defined(_WIN32)
#include <glad/wgl.h>
#else
#include <EGL/egl.h>
#if !defined(__ANDROID__)
#include <GL/glx.h>
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi:opengl_logical_device;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :cache_disk;
import :instance_dispatching;
import :opengl_shared_handle;
import :opengl_instance;

namespace fyuu_rhi::opengl {
	struct BufferStrategy {
		GLuint (*Create)(GladGLContext const& gl, GLsizeiptr size, GLbitfield storage);
	};

	/** @brief Selects texture creation and storage operations for one OpenGL context. */
	struct TextureStrategy {
		GLuint (*Create)(GladGLContext const& gl, GLenum target){};
		GLint (*AllocateStorage)(
		    GladGLContext const& gl,
		    GLuint texture,
		    GLenum target,
		    GLenum format,
		    GLsizei width,
		    GLsizei height,
		    GLsizei depth_or_layers,
		    GLsizei levels,
		    GLsizei samples
		){};
	};

	/** @brief Selects native sampler operations for one OpenGL context. */
	struct SamplerStrategy {
		GLuint (*Create)(GladGLContext const& gl);
		void (*SetAnisotropy)(GladGLContext const& gl, GLuint sampler, GLfloat value);
	};

	/** @brief Stores GL entry points and the operations selected for this context. */
	struct GLDispatcher : GladGLContext {
		BufferStrategy buffer{};
		TextureStrategy texture{};
		SamplerStrategy sampler{};
	};

#if defined(_WIN32)
	struct WGLDeviceDispatcher : GLDispatcher, WGLDispatcher {};

	struct WGLDeviceHeader {
		HWND window;
		HDC dc;
		HPBUFFERARB pbuffer;
		WGLDeviceDispatcher dispatcher;
		cache::DiskCache disk_cache;
		SinkSystem sinks{};
		mutable std::recursive_mutex current_mutex{};

		static void InternalDestroy(WGLDeviceHeader const& header, HGLRC context) noexcept;
	};
#else
	struct EGLDeviceDispatcher : GLDispatcher, EGLDispatcher {};

	struct EGLDeviceHeader {
		EGLDisplay display;
		EGLSurface surface;
		EGLDeviceDispatcher dispatcher;
		cache::DiskCache disk_cache;
		SinkSystem sinks{};
		mutable std::recursive_mutex current_mutex{};

		static void InternalDestroy(EGLDeviceHeader const& header, EGLContext context) noexcept;
	};

#if !defined(__ANDROID__)
	struct GLXDeviceDispatcher : GLDispatcher, GLXDispatcher {};

	struct GLXDeviceHeader {
		Display* display;
		GLXPbuffer pbuffer;
		GLXDeviceDispatcher dispatcher;
		cache::DiskCache disk_cache;
		SinkSystem sinks{};
		mutable std::recursive_mutex current_mutex{};

		static void InternalDestroy(GLXDeviceHeader const& header, GLXContext context) noexcept;
	};
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)

#if defined(_WIN32)
	class WGLDevice final : public OpenGLSharedHandle<HGLRC, WGLDeviceHeader> {
		using Base = OpenGLSharedHandle<HGLRC, WGLDeviceHeader>;

	public:
		using Base::Base;

		void WithCurrent(std::move_only_function<void()>&& Invoke) const;

		[[nodiscard]] SinkSystem& GetSinkSystem();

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

		[[nodiscard]] cache::DiskCache& GetDiskCache();

		[[nodiscard]] WGLDeviceDispatcher const& GetDispatcher() const;
	};
#else
	class EGLDevice final : public OpenGLSharedHandle<EGLContext, EGLDeviceHeader> {
		using Base = OpenGLSharedHandle<EGLContext, EGLDeviceHeader>;

	public:
		using Base::Base;

		void WithCurrent(std::move_only_function<void()>&& Invoke) const;

		[[nodiscard]] SinkSystem& GetSinkSystem();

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

		[[nodiscard]] cache::DiskCache& GetDiskCache();

		[[nodiscard]] EGLDeviceDispatcher const& GetDispatcher() const;
	};

#if !defined(__ANDROID__)
	class GLXDevice final : public OpenGLSharedHandle<GLXContext, GLXDeviceHeader> {
		using Base = OpenGLSharedHandle<GLXContext, GLXDeviceHeader>;

	public:
		using Base::Base;

		void WithCurrent(std::move_only_function<void()>&& Invoke) const;

		[[nodiscard]] SinkSystem& GetSinkSystem();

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

		[[nodiscard]] cache::DiskCache& GetDiskCache();

		[[nodiscard]] GLXDeviceDispatcher const& GetDispatcher() const;
	};

	struct LinuxDevice {
		std::variant<EGLDevice, GLXDevice> native;

		[[nodiscard]] cache::DiskCache& GetDiskCache();

		void WithCurrent(std::move_only_function<void()>&& Invoke) const;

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

		[[nodiscard]] GLDispatcher const& GetDispatcher() const;
	};
#endif // !defined(__ANDROID__)
#endif // defined(_WIN32)

	/** @brief Device context headers own the pools without a separate native handle. */
	enum class DummyHandle : bool { Empty, Valid };

#if defined(_WIN32)
	struct LogicalDeviceHeader {
		struct PooledContext final {
			HGLRC context;
			HPBUFFERARB pbuffer;
			HDC dc;
			WGLDeviceDispatcher const* dispatcher;
			GLuint vertex_array;
			GLuint read_framebuffer;
			GLuint draw_framebuffer;

			void WithCurrent(std::move_only_function<void()>&& Invoke) const;
		};

		WGLDevice device;
		mutable boost::lockfree::queue<PooledContext> shared_contexts{0};

		~LogicalDeviceHeader() noexcept;

		static void InternalDestroy(LogicalDeviceHeader const&, DummyHandle) noexcept;
	};

	class LogicalDevice final : public OpenGLSharedHandle<DummyHandle, LogicalDeviceHeader> {
		using Base = OpenGLSharedHandle<DummyHandle, LogicalDeviceHeader>;

	public:
		using Base::Base;

		using SharedContext = boost::scope::unique_resource<
		    LogicalDeviceHeader::PooledContext,
		    std::move_only_function<void(LogicalDeviceHeader::PooledContext const&) noexcept>>;

		/** @brief Bind for the callback and restore the previous binding even if the lease is moved. */
		void WithSharedContext(std::move_only_function<void(SharedContext&&)>&& Invoke) const;

		[[nodiscard]] WGLDevice GetDevice() const;
	};

#else
	struct EGLLogicalDeviceHeader {
		struct PooledContext final {
			EGLContext context;
			EGLDisplay display;
			GLuint vertex_array;
			GLuint read_framebuffer;
			GLuint draw_framebuffer;

			void WithCurrent(std::move_only_function<void()>&& Invoke) const;
		};

		EGLDevice device;
		mutable boost::lockfree::queue<PooledContext> shared_contexts{0};

		~EGLLogicalDeviceHeader() noexcept;

		static void InternalDestroy(EGLLogicalDeviceHeader const&, DummyHandle) noexcept;
	};

	class EGLLogicalDevice final : public OpenGLSharedHandle<DummyHandle, EGLLogicalDeviceHeader> {
		using Base = OpenGLSharedHandle<DummyHandle, EGLLogicalDeviceHeader>;

	public:
		using Base::Base;

		using SharedContext = boost::scope::unique_resource<
		    EGLLogicalDeviceHeader::PooledContext,
		    std::move_only_function<void(EGLLogicalDeviceHeader::PooledContext const&) noexcept>>;

		/** @brief Bind for the callback and restore the previous binding even if the lease is moved. */
		void WithSharedContext(std::move_only_function<void(SharedContext&&)>&& Invoke) const;

		[[nodiscard]] EGLDevice GetDevice() const;
	};

#if defined(__ANDROID__)
	using LogicalDevice = EGLLogicalDevice;
#else
	struct GLXLogicalDeviceHeader {
		struct PooledContext final {
			GLXContext context;
			Display* display;
			GLXDrawable drawable;
			GLXDeviceDispatcher const* dispatcher;
			GLuint vertex_array;
			GLuint read_framebuffer;
			GLuint draw_framebuffer;

			void WithCurrent(std::move_only_function<void()>&& Invoke) const;
		};

		GLXDevice device;
		mutable boost::lockfree::queue<PooledContext> shared_contexts{0};

		~GLXLogicalDeviceHeader() noexcept;

		static void InternalDestroy(GLXLogicalDeviceHeader const&, DummyHandle) noexcept;
	};

	class GLXLogicalDevice final : public OpenGLSharedHandle<DummyHandle, GLXLogicalDeviceHeader> {
		using Base = OpenGLSharedHandle<DummyHandle, GLXLogicalDeviceHeader>;

	public:
		using Base::Base;

		using SharedContext = boost::scope::unique_resource<
		    GLXLogicalDeviceHeader::PooledContext,
		    std::move_only_function<void(GLXLogicalDeviceHeader::PooledContext const&) noexcept>>;

		/** @brief Bind for the callback and restore the previous binding even if the lease is moved. */
		void WithSharedContext(std::move_only_function<void(SharedContext&&)>&& Invoke) const;

		[[nodiscard]] GLXDevice GetDevice() const;
	};

	struct LogicalDevice {
		std::variant<EGLLogicalDevice, GLXLogicalDevice> native;

		struct SharedContext {
			std::variant<EGLLogicalDevice::SharedContext, GLXLogicalDevice::SharedContext> native;

			void WithCurrent(std::move_only_function<void()>&& Invoke) const;
		};

		/** @brief Bind for the callback and restore the previous binding even if the lease is moved. */
		void WithSharedContext(std::move_only_function<void(SharedContext&&)>&& Invoke) const;

		[[nodiscard]] LinuxDevice GetDevice() const;
	};
#endif // defined(__ANDROID__)
#endif // defined(_WIN32)
} // namespace fyuu_rhi::opengl

namespace fyuu_rhi {
	template <> struct RebindSinks<opengl::LogicalDevice> {
		opengl::LogicalDevice& native;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	template <> struct CreateLogicalDevice<opengl::PhysicalDevice> {
		opengl::PhysicalDevice const& physical_device;

		[[nodiscard]] opengl::LogicalDevice operator()(
		    std::span<log::Sink* const> sinks = {}
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
