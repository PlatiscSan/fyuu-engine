module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>

#include <atomic>

#include <optional>

#endif
#include <boost/intrusive_ptr.hpp>
#include <boost/smart_ptr/intrusive_ref_counter.hpp>
module fyuu_engine:render_outputs;
import :renderer;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	/** @brief Exclusive per-submission attachment storage; the receiver returns moved RHI objects. */
	struct Frame {
		std::atomic_bool busy{false};
		fyuu_rhi::Resource color;
		fyuu_rhi::Resource depth;
		fyuu_rhi::View color_view;
		fyuu_rhi::View depth_view;
		std::array<fyuu_rhi::Pipeline, 2> pipelines;
	};
	/** @brief Fixed output configuration and its bounded, address-stable frame pool. */
	struct Output {
		RenderOutputDescriptor descriptor;
		std::vector<Frame> frames;
	};
	inline constexpr std::uint64_t Closed = std::uint64_t{1} << 63;
	inline constexpr std::uint64_t Reserved = std::numeric_limits<std::uint64_t>::max();
	/** @brief Combines an admission bit and active leases so retirement cannot race with resource use. */
	struct OutputSlot {
		std::atomic_uint64_t gate{Closed};
		std::atomic_uint64_t id{0};
		std::optional<Output> output;
		static_assert(std::atomic_uint64_t::is_always_lock_free);
		/** @brief Releases one lease and reclaims a retired output after its last user exits. */
		void Release() noexcept {
			auto state = gate.load(std::memory_order_relaxed);
			for (;;) {
				auto const reclaim = state == Closed + 1;
				auto const desired = reclaim ? Reserved : state - 1;
				if (gate.compare_exchange_weak(
				        state, desired, std::memory_order_acq_rel, std::memory_order_relaxed
				    )) {
					if (reclaim) {
						output.reset();
						id.store(0, std::memory_order_relaxed);
						gate.store(Closed, std::memory_order_release);
						gate.notify_all();
					}
					return;
				}
			}
		}
		/** @brief Acquires a lease if this slot still contains the requested output ID. */
		bool Acquire(std::uint64_t requested_id) noexcept {
			if (requested_id == 0 || id.load(std::memory_order_acquire) != requested_id) {
				return false;
			}
			auto state = gate.load(std::memory_order_acquire);
			while ((state & Closed) == 0 && state < Closed - 1) {
				if (gate.compare_exchange_weak(
				        state, state + 1, std::memory_order_acquire, std::memory_order_relaxed
				    )) {
					if (id.load(std::memory_order_acquire) == requested_id) {
						return true;
					}
					Release();
					break;
				}
			}
			return false;
		}
	};
	/** @brief Published pages remain stable until Renderer destruction has drained all leases.
	 * @note Default-initialize pages; aggregate initialization by callers cannot access the reference counter's protected destructor.
	 */
	struct OutputPage : boost::intrusive_ref_counter<OutputPage, boost::thread_safe_counter> {
		struct Acquisition {
			OutputPage* page;
			OutputSlot* slot;
		};
		std::array<OutputSlot, 8> slots;
		OutputPage* next = nullptr;
		/** @brief Acquires a live output ID from this page chain and returns its owning page and lease slot. */
		Acquisition Acquire(std::uint64_t id) noexcept {
			for (auto* page = this; page; page = page->next) {
				for (auto& slot : page->slots) {
					if (slot.Acquire(id)) {
						return {page, &slot};
					}
				}
			}
			return {nullptr, nullptr};
		}
	};
	/** @brief Owns one output lease and frame claim through graph construction and completion. */
	class Ticket {
	public:
		boost::intrusive_ptr<OutputPage> m_page;
		OutputSlot* m_slot = nullptr;
		Frame* m_frame = nullptr;
		std::size_t m_color = 0;
		std::size_t m_depth = 0;
		std::size_t m_color_view = 0;
		std::size_t m_depth_view = 0;
		std::array<std::optional<std::size_t>, 2> m_pipelines;
		Ticket(OutputPage* owner, OutputSlot* value) noexcept :
		    m_page{owner}, m_slot{value} {
		}
		Ticket(Ticket const&) = delete;
		Ticket& operator=(Ticket const&) = delete;
		Ticket(Ticket&& other) noexcept :
		    m_page{std::move(other.m_page)}, m_slot{std::exchange(other.m_slot, nullptr)},
		    m_frame{std::exchange(other.m_frame, nullptr)}, m_color{other.m_color}, m_depth{other.m_depth},
		    m_color_view{other.m_color_view}, m_depth_view{other.m_depth_view},
		    m_pipelines{std::move(other.m_pipelines)} {
		}
		/** @brief Makes returned attachments reusable before releasing the output lifetime lease. */
		~Ticket() noexcept {
			if (m_frame) {
				m_frame->busy.store(false, std::memory_order_release);
			}
			if (m_slot) {
				m_slot->Release();
			}
		}
	};
} // namespace fyuu_engine::rendering
