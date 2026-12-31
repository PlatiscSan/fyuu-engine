module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <cstdint>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:resource_dispatching;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :resource_validation;

namespace fyuu_rhi {
	template <class NativeResource> struct GetBottomLevelAddress {
		NativeResource const& resource;

		[[nodiscard]] std::uintptr_t operator()() const {
			throw std::logic_error("The resource has no BLAS address");
		}
	};

	template <class NativeResource> struct CreateBufferView {
		struct DummyBufferView : DummyView {};
		NativeResource const& resource;

		[[nodiscard]] DummyBufferView operator()(
		    std::size_t,
		    std::size_t,
		    ResourceFlags const&
		) const {
			return {};
		}
	};

	template <class NativeResource> struct CreateTextureView {
		struct DummyTextureView : DummyView {};
		NativeResource const& resource;

		[[nodiscard]] DummyTextureView operator()(
		    std::size_t,
		    std::size_t,
		    std::size_t,
		    std::size_t,
		    ResourceFlags const&
		) const {
			return {};
		}
	};

	/** @brief Owns a mapping until destruction or transfer to the public map scope. */
	class ResourceMapping {
	public:
		void* m_context = nullptr;
		std::span<std::byte> m_data;
		std::size_t m_offset = 0;
		void (*Unmap)(void*, ResourceDataRange, bool) noexcept = nullptr;
		bool m_writable = false;

		ResourceMapping() noexcept = default;
		ResourceMapping(
		    void* context,
		    std::span<std::byte> data,
		    std::size_t offset,
		    bool writable,
		    void (*UnmapCallback)(void*, ResourceDataRange, bool) noexcept
		) noexcept :
		    m_context(context), m_data(data), m_offset(offset), Unmap(UnmapCallback),
		    m_writable(writable) {
		}

		ResourceMapping(ResourceMapping const&) = delete;
		ResourceMapping& operator=(ResourceMapping const&) = delete;

		~ResourceMapping() noexcept {
			if (Unmap) {
				Unmap(m_context, {m_offset, m_data.size()}, m_writable);
			}
		}
	};

	template <class NativeResource> struct MapResource {
		NativeResource& resource;

		[[nodiscard]] ResourceMapping operator()(ResourceDataRange) const noexcept {
			return {};
		}
	};
} // namespace fyuu_rhi
