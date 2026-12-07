module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <cstdint>

#include <atomic>
#endif
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
module fyuu_engine;
import :render_outputs;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	RenderOutputDeleter::RenderOutputDeleter() noexcept = default;
	RenderOutputDeleter::RenderOutputDeleter(rendering::OutputPage* page, std::size_t slot) noexcept :
	    m_page{page}, m_slot{slot} {
	}
	RenderOutputDeleter::RenderOutputDeleter(RenderOutputDeleter&& other) noexcept :
	    m_page{std::move(other.m_page)}, m_slot{other.m_slot} {
	}
	RenderOutputDeleter& RenderOutputDeleter::operator=(RenderOutputDeleter&& other) noexcept {
		if (this != &other) {
			m_page = std::move(other.m_page);
			m_slot = other.m_slot;
		}
		return *this;
	}
	RenderOutputDeleter::~RenderOutputDeleter() noexcept {
	}
	void RenderOutputDeleter::operator()(std::uint64_t id) const noexcept {
		if (m_page) {
			auto& slot = m_page->slots[m_slot];
			if (slot.Acquire(id)) {
				slot.gate.fetch_or(rendering::Closed, std::memory_order_acq_rel);
				slot.Release();
			}
		}
	}
} // namespace fyuu_engine
