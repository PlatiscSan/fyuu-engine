module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <utility>

#include <tuple>
#include <type_traits>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#endif // defined(__APPLE__)

module fyuu_rhi:metal_shared_handle;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

extern "C" {
void FyuuMetalAttachHeader(
    void* object,
    void const* key,
    std::size_t size,
    std::size_t alignment,
    void* source,
    void (*Construct)(void*, void*),
    void (*Destroy)(void*) noexcept
);
void* FyuuMetalGetHeader(void* object, void const* key) noexcept;
}

namespace fyuu_rhi::metal {
	struct NoHeader {};
	struct NoChild {};

	/** @brief One enumeration registration shared by copies of a physical device. */
	using InstanceRegistration = NS::SharedPtr<NS::Object>;

	/**
	 * @brief Shares a Metal object and the data attached to it across handle copies.
	 * The native object keeps its header alive. Keeping a reference back to that same
	 * object in the header would create a cycle. Each handle also holds its children,
	 * such as the compute and transfer queues of a logical device.
	 */
	template <class Handle, class Header, class Child> class SharedHandle {
		static inline char s_header_key;
		NS::SharedPtr<Handle> m_handle;
		[[no_unique_address]] Child m_child{};

		/** @brief Forward each borrowed argument once into the final header storage. */
		template <class... Args, std::size_t... I>
		static void ConstructHeaderAt(
		    void* storage,
		    std::tuple<Args...>&& args,
		    std::index_sequence<I...>
		) {
			std::construct_at(static_cast<Header*>(storage), std::get<I>(std::move(args))...);
		}

		/** @brief The synchronous bridge consumes the arguments before the constructor returns. */
		template <class... Args> static void ConstructHeader(void* storage, void* source) {
			ConstructHeaderAt(
			    storage,
			    std::move(*static_cast<std::tuple<Args&&...>*>(source)),
			    std::index_sequence_for<Args...>{}
			);
		}

		static void DestroyHeader(void* storage) noexcept {
			std::destroy_at(static_cast<Header*>(storage));
		}

	protected:
		/** @pre The handle is nonempty. */
		[[nodiscard]] Header& GetHeader() noexcept {
			return *static_cast<Header*>(FyuuMetalGetHeader(m_handle.get(), &s_header_key));
		}

		/** @pre The handle is nonempty. */
		[[nodiscard]] Header const& GetHeader() const noexcept {
			return *static_cast<Header const*>(FyuuMetalGetHeader(m_handle.get(), &s_header_key));
		}

		[[nodiscard]] Child GetChild() const noexcept {
			return m_child;
		}

	public:
		SharedHandle() = default;
		SharedHandle(SharedHandle const&) = default;
		SharedHandle(SharedHandle&&) noexcept = default;

		/** @brief Release the old child while its native handle is still held. */
		SharedHandle& operator=(SharedHandle const& other) {
			if (this != &other) {
				m_child = other.m_child;
				m_handle = other.m_handle;
			}
			return *this;
		}

		SharedHandle& operator=(SharedHandle&& other) noexcept {
			if (this != &other) {
				m_child = std::move(other.m_child);
				m_handle = std::move(other.m_handle);
			}
			return *this;
		}

		template <class... Args>
		explicit SharedHandle(NS::SharedPtr<Handle>&& handle, Child&& child, Args&&... args) :
		    m_handle(std::move(handle)), m_child(std::move(child)) {
			if constexpr (std::is_same_v<Header, NoHeader>) {
				static_assert(sizeof...(Args) == 0);
				return;
			}
			auto arguments = std::forward_as_tuple(std::forward<Args>(args)...);
			FyuuMetalAttachHeader(
			    m_handle.get(),
			    &s_header_key,
			    sizeof(Header),
			    alignof(Header),
			    std::addressof(arguments),
			    ConstructHeader<Args...>,
			    DestroyHeader
			);
		}

		[[nodiscard]] explicit operator bool() const noexcept {
			return static_cast<bool>(m_handle);
		}

		[[nodiscard]] NS::SharedPtr<Handle> Get() const noexcept {
			return m_handle;
		}

		[[nodiscard]] Handle* operator->() const noexcept {
			return m_handle.get();
		}
	};

	/** @brief Views without a native object keep their own metadata beside the source. */
	template <class Header, class Child> struct SharedHandle<void, Header, Child> {
		Header header;
		[[no_unique_address]] Child child{};
	};
} // namespace fyuu_rhi::metal
#endif // defined(__APPLE__)
