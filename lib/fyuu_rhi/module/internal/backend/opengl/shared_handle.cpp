module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <utility>

#include <atomic>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:opengl_shared_handle;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

namespace fyuu_rhi::opengl {
	/** @brief Shares a native GL handle and keeps its header alive through destruction. */
	template <class Handle, class Header, class Destroy = Header> class OpenGLSharedHandle {
		struct Control {
			std::atomic_size_t references{1};
			Header header;
		};

		Control* m_control{};
		Handle m_handle{};

	protected:
		/** @pre The handle is nonempty. */
		[[nodiscard]] Header& GetHeader() noexcept {
			return m_control->header;
		}

		/** @pre The handle is nonempty. */
		[[nodiscard]] Header const& GetHeader() const noexcept {
			return m_control->header;
		}

	public:
		OpenGLSharedHandle() noexcept = default;

		/** @brief Ownership transfers only after successful construction. */
		template <class... Args>
		explicit OpenGLSharedHandle(Handle handle, Args&&... args) :
		    m_control(
		        static_cast<bool>(handle) ? new Control{.header = {std::forward<Args>(args)...}} :
		                                    nullptr
		    ),
		    m_handle(handle) {
		}

		OpenGLSharedHandle(OpenGLSharedHandle const& other) noexcept :
		    m_control(other.m_control), m_handle(other.m_handle) {
			if (m_control) {
				m_control->references.fetch_add(1, std::memory_order_relaxed);
			}
		}

		OpenGLSharedHandle(OpenGLSharedHandle&& other) noexcept :
		    m_control(std::exchange(other.m_control, nullptr)),
		    m_handle(std::exchange(other.m_handle, Handle{})) {
		}

		void Reset() noexcept {
			if (m_control && m_control->references.fetch_sub(1, std::memory_order::acq_rel) == 1) {
				Destroy::InternalDestroy(m_control->header, m_handle);
				delete m_control;
			}
			m_control = nullptr;
			m_handle = Handle{};
		}

		~OpenGLSharedHandle() noexcept {
			Reset();
		}

		[[nodiscard]] Handle Get() const noexcept {
			return m_handle;
		}

		[[nodiscard]] explicit operator bool() const noexcept {
			return static_cast<bool>(m_handle);
		}

		[[nodiscard]] Handle operator*() const noexcept {
			return m_handle;
		}

		[[nodiscard]] Handle const* operator->() const noexcept {
			return std::addressof(m_handle);
		}

		OpenGLSharedHandle& operator=(OpenGLSharedHandle const& other) noexcept {
			if (this != &other) {
				Reset();
				m_control = other.m_control;
				m_handle = other.m_handle;
				if (m_control) {
					m_control->references.fetch_add(1, std::memory_order_relaxed);
				}
			}
			return *this;
		}

		OpenGLSharedHandle& operator=(OpenGLSharedHandle&& other) noexcept {
			if (this != &other) {
				Reset();
				m_control = std::exchange(other.m_control, nullptr);
				m_handle = std::exchange(other.m_handle, Handle{});
			}
			return *this;
		}
	};
} // namespace fyuu_rhi::opengl
