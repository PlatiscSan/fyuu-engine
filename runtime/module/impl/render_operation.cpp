module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <stdexcept>
#include <utility>

#include <atomic>

#include <coroutine>
#endif
#include <boost/scope/unique_resource.hpp>
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
module fyuu_engine;
import :render_submission;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	RenderOperation::RenderOperation() noexcept = default;
	RenderOperation::RenderOperation(rendering::Completion* completion) noexcept : m_completion{completion} {
	}
	RenderOperation::RenderOperation(RenderOperation&& other) noexcept :
	    m_completion{std::move(other.m_completion)} {
	}
	RenderOperation& RenderOperation::operator=(RenderOperation&& other) noexcept {
		if (this != &other) {
			m_completion = std::move(other.m_completion);
		}
		return *this;
	}
	RenderOperation::~RenderOperation() noexcept {
	}
	bool RenderOperation::await_ready() const noexcept {
		return !m_completion ||
		    m_completion->continuation.load(std::memory_order_acquire) == &rendering::Completed;
	}
	bool RenderOperation::await_suspend(std::coroutine_handle<> Continuation) {
		if (!m_completion) {
			return false;
		}
		void* expected = nullptr;
		if (m_completion->continuation.compare_exchange_strong(
		        expected, Continuation.address(), std::memory_order_acq_rel, std::memory_order_acquire
		    )) {
			return true;
		}
		if (expected == &rendering::Completed) {
			return false;
		}
		throw std::logic_error{"A pending render operation already has a suspended coroutine"};
	}
	RenderResult RenderOperation::await_resume() const {
		if (m_completion &&
		    m_completion->continuation.load(std::memory_order_acquire) != &rendering::Completed) {
			throw std::logic_error{"Render operation has not completed"};
		}
		if (m_completion && m_completion->error) {
			std::rethrow_exception(m_completion->error);
		}
		return m_completion ? m_completion->result : RenderResult{};
	}
} // namespace fyuu_engine
