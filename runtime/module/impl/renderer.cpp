module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <type_traits>

#include <array>

#include <atomic>

#include <variant>

#endif
#include <boost/intrusive_ptr.hpp>
#include <boost/scope/scope_exit.hpp>

module fyuu_engine;
#if defined(__cpp_lib_modules)
import std;
#endif
import :render_outputs;
import :render_cache;
import fyuu_rhi;

namespace fyuu_engine {
	bool IsRenderBackendBuiltIn(RenderBackend backend) noexcept {
		auto const built_in = fyuu_rhi::EnumerateBackends();
		if (backend == fyuu_rhi::Backend::Unknown) {
			return !built_in.empty();
		}
		return std::ranges::contains(built_in, backend);
	}

	/** @brief Owns stable slots; page links never change after publication.
	 * @note Only the thread that changes a slot to Claimed may access its scheduler.
	 * Pages remain live during every borrow/return, eliminating node reclamation and ABA hazards.
	 */
	struct Renderer::SchedulerPage {
		enum State : unsigned char { Empty, Ready, Claimed };
		struct Slot {
			std::atomic_uchar state{Empty};
			fyuu_rhi::execution::CommandScheduler scheduler;
		};
		std::array<Slot, 8> slots;
		SchedulerPage* next = nullptr;
		static_assert(std::atomic_uchar::is_always_lock_free);
		static_assert(std::is_nothrow_move_constructible_v<fyuu_rhi::execution::CommandScheduler>);
		static_assert(std::is_nothrow_move_assignable_v<fyuu_rhi::execution::CommandScheduler>);
	};

	Renderer::Renderer(
	    RenderBackend backend,
	    std::shared_ptr<rendering::GeometryCache> const& geometry
	) : m_backend{backend}, m_geometry{geometry} {
	}

	Renderer::Renderer(Renderer&& other) noexcept :
	    m_backend{std::exchange(other.m_backend, fyuu_rhi::Backend::Unknown)},
	    m_geometry{std::move(other.m_geometry)},
	    m_schedulers{other.m_schedulers.exchange(nullptr, std::memory_order_relaxed)},
	    m_outputs{other.m_outputs.exchange(nullptr, std::memory_order_relaxed)} {
	}

	Renderer& Renderer::operator=(Renderer&& other) noexcept {
		if (this != &other) {
			Renderer previous{std::move(other)};
			std::swap(m_backend, previous.m_backend);
			std::swap(m_geometry, previous.m_geometry);
			auto* outputs = previous.m_outputs.exchange(nullptr, std::memory_order_relaxed);
			previous.m_outputs.store(
			    m_outputs.exchange(outputs, std::memory_order_relaxed),
			    std::memory_order_relaxed
			);
			auto* incoming = previous.m_schedulers.exchange(nullptr, std::memory_order_relaxed);
			previous.m_schedulers.store(
			    m_schedulers.exchange(incoming, std::memory_order_relaxed),
			    std::memory_order_relaxed
			);
		}
		return *this;
	}

	Renderer::~Renderer() noexcept {
		RetireOutputs();
		auto* node = m_schedulers.load(std::memory_order_relaxed);
		while (node) {
			auto* next = node->next;
			delete node;
			node = next;
		}
	}

	void Renderer::RetireOutputs() noexcept {
		auto* pages = m_outputs.exchange(nullptr, std::memory_order_relaxed);
		for (auto* page = pages; page; page = page->next) {
			for (auto& slot : page->slots) {
				if (slot.Acquire(slot.id.load(std::memory_order_acquire))) {
					slot.gate.fetch_or(rendering::Closed, std::memory_order_acq_rel);
					slot.Release();
				}
			}
		}
		while (pages) {
			for (auto& slot : pages->slots) {
				auto gate = slot.gate.load(std::memory_order_acquire);
				while (gate != rendering::Closed) {
					slot.gate.wait(gate, std::memory_order_acquire);
					gate = slot.gate.load(std::memory_order_acquire);
				}
			}
			auto* next = pages->next;
			boost::intrusive_ptr<rendering::OutputPage> retired{pages, false};
			pages = next;
		}
	}

	RenderBackend Renderer::GetBackend() const {
		if (!m_geometry) {
			throw std::logic_error{"Renderer is empty after ownership transfer"};
		}
		return m_backend;
	}

	PhysicalDeviceInfo Renderer::GetDeviceInfo() const {
		if (!m_geometry) {
			throw std::logic_error{"Renderer is empty after ownership transfer"};
		}
		return m_geometry->m_physical_device.GetInfo();
	}

	fyuu_rhi::execution::CommandScheduler Renderer::TakeScheduler() {
		for (auto* page = m_schedulers.load(std::memory_order_acquire); page; page = page->next) {
			for (auto& slot : page->slots) {
				auto expected = static_cast<unsigned char>(SchedulerPage::Ready);
				if (slot.state.compare_exchange_strong(
				        expected,
				        SchedulerPage::Claimed,
				        std::memory_order_acquire,
				        std::memory_order_relaxed
				    )) {
					auto scheduler = std::move(slot.scheduler);
					slot.state.store(SchedulerPage::Empty, std::memory_order_release);
					return scheduler;
				}
			}
		}
		return m_geometry->m_device.CreateScheduler();
	}

	void Renderer::ReturnScheduler(fyuu_rhi::execution::CommandScheduler&& scheduler) noexcept {
		SchedulerPage* candidate = nullptr;
		boost::scope::scope_exit Cleanup{[&]() noexcept {
			delete candidate;
		}};
		try {
			for (;;) {
				auto* head = m_schedulers.load(std::memory_order_acquire);
				for (auto* page = head; page; page = page->next) {
					for (auto& slot : page->slots) {
						auto expected = static_cast<unsigned char>(SchedulerPage::Empty);
						if (slot.state.compare_exchange_strong(
						        expected,
						        SchedulerPage::Claimed,
						        std::memory_order_acquire,
						        std::memory_order_relaxed
						    )) {
							slot.scheduler = std::move(scheduler);
							slot.state.store(SchedulerPage::Ready, std::memory_order_release);
							return;
						}
					}
				}
				if (!candidate) {
					/** @brief A page must outlive every concurrent scan; individual borrows cannot own this storage. */
					candidate = new SchedulerPage{};
					candidate->slots[0].state.store(
					    SchedulerPage::Claimed,
					    std::memory_order_relaxed
					);
				}
				candidate->next = head;
				if (m_schedulers.compare_exchange_strong(
				        head,
				        candidate,
				        std::memory_order_release,
				        std::memory_order_acquire
				    )) {
					auto* published = std::exchange(candidate, nullptr);
					published->slots[0].scheduler = std::move(scheduler);
					published->slots[0].state.store(
					    SchedulerPage::Ready,
					    std::memory_order_release
					);
					return;
				}
				/** @brief A competing publication may provide vacant slots; rescan before publishing another page. */
			}
		} catch (std::bad_alloc const&) {
		}
	}
} // namespace fyuu_engine
