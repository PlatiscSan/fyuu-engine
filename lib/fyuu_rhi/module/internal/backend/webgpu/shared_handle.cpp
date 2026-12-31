module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <utility>

#include <type_traits>

#include <variant>

#include <concepts>
#endif // !defined(__cpp_lib_modules)
#include <boost/smart_ptr/intrusive_ptr.hpp>
#include <boost/smart_ptr/intrusive_ref_counter.hpp>

module fyuu_rhi:webgpu_shared_handle;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

namespace fyuu_rhi::webgpu {
	/** @brief Keeps the header alive until the last owner releases the native handle. */
	template <class Handle, class Header>
	struct WebGPUHandleData final : boost::intrusive_ref_counter<WebGPUHandleData<Handle, Header>> {
		Header header;
		Handle handle;

		/** @brief Register callbacks only after the header reaches its final address. */
		template <class Factory, class... Args>
		WebGPUHandleData(Factory&& Create, Args&&... args) :
		    header{std::forward<Args>(args)...}, handle(std::forward<Factory>(Create)(header)) {
		}
	};

	/** @brief Shares a native WebGPU handle and its header through one intrusive reference. */
	template <class Handle, class Header>
	class WebGPUHandle : private boost::intrusive_ptr<WebGPUHandleData<Handle, Header>> {
		using Base = boost::intrusive_ptr<WebGPUHandleData<Handle, Header>>;

	protected:
		/** @pre The handle is nonempty. */
		[[nodiscard]] Header& GetHeader() noexcept {
			return Base::get()->header;
		}

		/** @pre The handle is nonempty. */
		[[nodiscard]] Header const& GetHeader() const noexcept {
			return Base::get()->header;
		}

	public:
		using Base::operator bool;

		WebGPUHandle() noexcept = default;

		template <class Factory, class... Args>
		    requires std::is_invocable_r_v<Handle, Factory, Header&>
		explicit WebGPUHandle(Factory&& Create, Args&&... args) :
		    Base(new WebGPUHandleData<Handle, Header>{
		        std::forward<Factory>(Create),
		        std::forward<Args>(args)...
		    }) {
		}

		/** @pre The handle is nonempty. */
		[[nodiscard]] Handle const& Get() const noexcept {
			return Base::get()->handle;
		}

		[[nodiscard]] Handle const& operator*() const noexcept {
			return Get();
		}

		[[nodiscard]] Handle const* operator->() const noexcept {
			return std::addressof(Get());
		}
	};

	/**
	 * @brief Stores copyable metadata inline alongside the native WebGPU handle.
	 * @note Each copy owns its header. The factory must not retain its address.
	 */
	template <class Handle, class Header>
	    requires std::copyable<Header>
	class WebGPUHandle<Handle, Header> {
#if defined(_MSC_VER)
		[[msvc::no_unique_address]]
#else
		[[no_unique_address]]
#endif
		Header m_header{};
		Handle m_handle{};

	protected:
		[[nodiscard]] Header& GetHeader() noexcept {
			return m_header;
		}

		[[nodiscard]] Header const& GetHeader() const noexcept {
			return m_header;
		}

	public:
		WebGPUHandle() = default;

		explicit WebGPUHandle(Handle&& handle, Header&& header) :
		    m_header(std::move(header)), m_handle(std::move(handle)) {
		}

		template <class Factory, class... Args>
		    requires std::is_invocable_r_v<Handle, Factory, Header&>
		explicit WebGPUHandle(Factory&& Create, Args&&... args) :
		    m_header{std::forward<Args>(args)...},
		    m_handle(std::forward<Factory>(Create)(m_header)) {
		}

		[[nodiscard]] explicit operator bool() const noexcept {
			if constexpr (requires { static_cast<bool>(m_handle); }) {
				return static_cast<bool>(m_handle);
			} else {
				return !m_handle.valueless_by_exception() && std::visit(
				    [](auto const& value) noexcept {
					    if constexpr (requires { value.buffer; }) {
						    return static_cast<bool>(value.buffer);
					    } else if constexpr (requires { value.handle; }) {
						    return static_cast<bool>(value.handle);
					    } else {
						    return static_cast<bool>(value);
					    }
				    },
				    m_handle
				);
			}
		}

		[[nodiscard]] Handle const& Get() const noexcept {
			return m_handle;
		}

		[[nodiscard]] Handle const& operator*() const noexcept {
			return m_handle;
		}

		[[nodiscard]] Handle const* operator->() const noexcept {
			return std::addressof(m_handle);
		}
	};
} // namespace fyuu_rhi::webgpu
