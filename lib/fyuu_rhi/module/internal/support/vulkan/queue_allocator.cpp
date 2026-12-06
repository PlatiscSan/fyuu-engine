module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>
#include <deque>
#include <vector>
#include <algorithm>
#include <functional>
#include <cmath>
#include <limits>

#include <cstdint>
#include <tuple>
#include <mutex>

#include <optional>

#include <compare>
#include <ranges>
#include <span>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#undef None
#endif // !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:vulkan_queue_allocator;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)

namespace fyuu_rhi::vulkan {

	enum class CommandQueueType : std::uint8_t {
		None = 0u,
		Graphics = 1u << 0u,
		Compute = 1u << 1u,
		Copy = 1u << 2u,
	};

	constexpr CommandQueueType operator|(CommandQueueType lhs, CommandQueueType rhs) noexcept {
		return static_cast<CommandQueueType>(static_cast<std::uint8_t>(lhs) | static_cast<std::uint8_t>(rhs));
	}

	constexpr CommandQueueType operator&(CommandQueueType lhs, CommandQueueType rhs) noexcept {
		return static_cast<CommandQueueType>(static_cast<std::uint8_t>(lhs) & static_cast<std::uint8_t>(rhs));
	}

	constexpr CommandQueueType& operator|=(CommandQueueType& lhs, CommandQueueType rhs) noexcept {
		return lhs = lhs | rhs;
	}

	constexpr CommandQueueType& operator&=(CommandQueueType& lhs, CommandQueueType rhs) noexcept {
		return lhs = lhs & rhs;
	}

	/// Describes every queue created from one physical-device queue family.
	struct CommandQueueInfo {
		CommandQueueType capabilities;
		std::uint32_t family;
		std::uint32_t count;
	};

	/// Identifies one immutable queue slot created with the logical device.
	struct QueueIdentifier {
		std::uint32_t family;
		std::uint32_t index;

		std::strong_ordering operator<=>(QueueIdentifier const&) const noexcept = default;
	};

	/// Supplies one VkDeviceQueueCreateInfo without exposing allocator state.
	/// priorities remains valid while the QueueAllocator state remains alive.
	struct QueueCreatePlan {
		std::uint32_t family;
		std::span<float const> priorities;
	};

	/// Contains graph analysis produced by Scheduler. QueueAllocator consumes the
	/// complete request array and alone decides the physical queue assignment.
	struct QueueRequest {
		CommandQueueType required_capabilities;
		/// Normalized urgency in [0, 1].
		float priority;
		/// Relative work estimate comparable with other batches in this graph.
		std::uint64_t estimated_work;
		/// Soft affinity used to avoid unnecessary family ownership transfers.
		std::optional<std::uint32_t> preferred_family;
		/// Hard family restriction; empty means every compatible family is legal.
		std::span<std::uint32_t const> allowed_families;
		/// Predecessor indices in this same request array.
		std::span<std::size_t const> dependencies;
	};

}

namespace std {
	/// Packs the family/index pair for unordered containers.
	template <>
	struct hash<fyuu_rhi::vulkan::QueueIdentifier> {
		std::size_t operator()(fyuu_rhi::vulkan::QueueIdentifier const& identifier) const noexcept {
			return(static_cast<std::size_t>(identifier.family) << 32u) | static_cast<std::size_t>(identifier.index);
		}
	};
}

namespace {

	using namespace fyuu_rhi::vulkan;

	struct QueueFamilyState {
		CommandQueueInfo info;
		std::vector<float> priorities;
	};

	struct QueueState {
		QueueIdentifier identifier;
		CommandQueueType capabilities;
		float priority;
		/// Work assigned during phase 1 but not submitted successfully.
		std::uint64_t reserved_work = 0u;
		/// Submitted work whose GPU completion has not yet been retired.
		std::uint64_t submitted_work = 0u;
		/// Serializes externally synchronized host operations on this physical
		/// queue across every scheduler sharing the logical device.
		std::mutex submission_mutex;
	};

	struct QueueAllocatorState {
		std::vector<QueueFamilyState> families;
		std::vector<QueueCreatePlan> create_plans;
		/// QueueState contains a mutex and therefore has a stable, non-moving
		/// address in deque storage after logical-device creation.
		std::deque<QueueState> queues;
		/// Serializes whole-graph selection, reservation and load accounting.
		std::mutex mutex;
	};

	std::uint64_t NormalizedWork(std::uint64_t work) noexcept {
		return std::max(work, std::uint64_t{ 1u });
	}

	std::uint8_t CapabilityCount(CommandQueueType capabilities) noexcept {
		auto value = static_cast<std::uint8_t>(capabilities);
		std::uint8_t result = 0u;
		while (value != 0u) {
			result += value & 1u;
			value >>= 1u;
		}
		return result;
	}

	float NativePriority(std::uint32_t index, std::uint32_t count) noexcept {
		if (count == 1u) {
			return 1.0f;
		}
		return 1.0f - static_cast<float>(index) / static_cast<float>(count - 1u);
	}

	bool ContainsFamily(std::span<std::uint32_t const> families, std::uint32_t family) noexcept {
		return families.empty() || std::ranges::find(families, family) != families.end();
	}

	bool SupportsCapabilities(QueueState const& queue, CommandQueueType required) noexcept {
		return (queue.capabilities & required) == required;
	}

	void ValidateRequest(QueueRequest const& request, std::size_t index, std::size_t request_count) {
		if (request.required_capabilities == CommandQueueType::None &&
			request.allowed_families.empty()) {
			throw std::invalid_argument(
				"A capability-free Vulkan queue request requires allowed families"
			);
		}
		if (!std::isfinite(request.priority) || request.priority < 0.0f || request.priority > 1.0f) {
			throw std::invalid_argument("Vulkan queue request priority is outside [0, 1]");
		}
		for (std::size_t dependency : request.dependencies) {
			if (dependency >= request_count || dependency == index) {
				throw std::invalid_argument("Vulkan queue request contains an invalid dependency");
			}
		}
	}

}

namespace fyuu_rhi::vulkan {

	class ManagedQueue;
	class QueueWorkToken;
	class QueueReservationSession;

	/** @brief Builds the device queue plan and atomically reserves a complete graph's queue loads. */
	class QueueAllocator {
	private:
		std::shared_ptr<QueueAllocatorState> m_state;

	public:
		explicit QueueAllocator(std::span<CommandQueueInfo const> queue_families)
		    : m_state([queue_families] {
			    auto allocator = std::make_shared<QueueAllocatorState>();
				allocator->families.reserve(queue_families.size());
				std::size_t queue_count = 0u;
				for (auto const& queue_family : queue_families) {
					if (queue_family.count == 0u) {
						throw std::invalid_argument("Vulkan queue family must expose at least one queue");
					}
					if (queue_family.count >
						std::numeric_limits<std::size_t>::max() - queue_count) {
						throw std::length_error("Vulkan queue count overflow");
					}
					queue_count += queue_family.count;
					QueueFamilyState family;
					family.info = queue_family;
					family.priorities.reserve(queue_family.count);
					for (std::uint32_t index = 0u; index < queue_family.count; ++index) {
						family.priorities.emplace_back(NativePriority(index, queue_family.count));
					}
					allocator->families.emplace_back(std::move(family));
				}

				/// Spans are built only after family storage is complete and never moves.
				allocator->create_plans.reserve(allocator->families.size());
				for (auto const& family : allocator->families) {
					allocator->create_plans.emplace_back(family.info.family, family.priorities);
					for (std::uint32_t index = 0u; index < family.info.count; ++index) {
						allocator->queues.emplace_back(
							QueueIdentifier(family.info.family, index),
							family.info.capabilities,
							family.priorities[index]
						);
					}
				}
			    return allocator;
		    }()) {
		}

		std::span<QueueCreatePlan const> GetCreatePlans() const noexcept {
			return m_state->create_plans;
		}

		/// Assigns every request under one allocator lock. All temporary storage
		/// and SharedQueue objects are prepared before the no-throw state commit,
		/// so an exception never leaves a partially reserved graph.
		QueueReservationSession Reserve(
			vk::SharedDevice const& device,
			std::shared_ptr<vk::detail::DispatchLoaderDynamic> const& dispatcher,
			std::span<QueueRequest const> requests
		);

		bool Supports(CommandQueueType capabilities) const noexcept {
			if (capabilities == CommandQueueType::None) {
				return false;
			}
			return std::ranges::any_of(
				m_state->queues,
				[capabilities](QueueState const& queue) {
					return SupportsCapabilities(queue, capabilities);
				}
			);
		}
	};

	/** @brief Retains one selected physical queue and validates its load-accounting transitions. */
	class ManagedQueue final {
	private:
		std::shared_ptr<QueueAllocatorState> m_state;
		std::size_t m_slot;
		vk::SharedQueue m_impl;

		/**
		 * @brief Allows only whole-graph reservation to create the selected queue owners.
		 * @note Reserve holds the allocator lock, validates queue selection and commits load
		 * only after all native handles and session storage exist; public adoption cannot
		 * establish that correspondence between a physical slot and its shared queue.
		 */
		friend QueueReservationSession QueueAllocator::Reserve(
		    vk::SharedDevice const&,
		    std::shared_ptr<vk::detail::DispatchLoaderDynamic> const&,
		    std::span<QueueRequest const>
		);

		ManagedQueue(
			std::shared_ptr<QueueAllocatorState> const& state_,
			std::size_t slot_,
			vk::SharedQueue&& impl_
		) noexcept
			: m_state(state_),
			m_slot(slot_),
			m_impl(std::move(impl_)) {
		}

	public:
		ManagedQueue(ManagedQueue const&) = delete;
		ManagedQueue& operator=(ManagedQueue const&) = delete;

		ManagedQueue(ManagedQueue&& other) noexcept
			: m_state(std::move(other.m_state)),
			m_slot(std::exchange(other.m_slot, 0u)),
			m_impl(std::move(other.m_impl)) {
		}

		ManagedQueue& operator=(ManagedQueue&& other) noexcept {
			if (this != &other) {
				m_state = std::move(other.m_state);
				m_slot = std::exchange(other.m_slot, 0u);
				m_impl = std::move(other.m_impl);
			}
			return *this;
		}

		QueueIdentifier GetIdentifier() const noexcept {
			return m_state->queues[m_slot].identifier;
		}

		vk::SharedQueue GetNativeQueue() const noexcept {
			return m_impl;
		}

		/// Every vkQueueSubmit*, vkQueuePresentKHR and vkQueueWaitIdle call on
		/// this physical queue must hold the returned device-level mutex.
		std::mutex& GetSubmissionMutex() const noexcept {
			return m_state->queues[m_slot].submission_mutex;
		}

		/// Reports whether the given surface can be presented from this queue's
		/// family (VkGetPhysicalDeviceSurfaceSupportKHR).
		bool SupportsPresent(
			vk::SharedPhysicalDevice const& physical_device,
			vk::SharedSurfaceKHR const& surface,
			std::shared_ptr<vk::detail::DispatchLoaderDynamic> const& dispatcher
		) const {
			return physical_device->getSurfaceSupportKHR(m_state->queues[m_slot].identifier.family, *surface, *dispatcher) != 0u;
		}

		/** @brief Releases unsubmitted reserved work while preserving the queue's accounting bounds. */
		void CancelReservedWork(std::uint64_t work) const noexcept {
			if (!m_state) {
				std::terminate();
			}
			std::unique_lock<std::mutex> lock(m_state->mutex);
			auto& queue = m_state->queues[m_slot];
			if (work == 0u || work > queue.reserved_work) {
				std::terminate();
			}
			queue.reserved_work -= work;
		}

		/** @brief Converts a validated reservation to submitted load after successful native submission. */
		QueueWorkToken CommitReservedWork(std::uint64_t work) const;

	};

	/** @brief Retires submitted load once the owning completion point is no longer in flight. */
	class QueueWorkToken final {
	private:
		std::shared_ptr<QueueAllocatorState> m_state;
		std::size_t m_slot;
		std::uint64_t m_work;

		/**
		 * @brief Allows only the checked reserved-to-submitted transition to create a retirement owner.
		 * @note CommitReservedWork updates both counters under the allocator lock before
		 * constructing this token; public construction could retire work never submitted.
		 */
		friend QueueWorkToken ManagedQueue::CommitReservedWork(std::uint64_t work) const;

		QueueWorkToken(
			std::shared_ptr<QueueAllocatorState> const& state_,
			std::size_t slot_,
			std::uint64_t work_
		) noexcept
			: m_state(state_),
			m_slot(slot_),
			m_work(work_) {
		}

		void Retire() noexcept {
			auto allocator = std::move(m_state);
			if (!allocator) {
				return;
			}
			/** @brief Keep the allocator alive until the lock has released its mutex. */
			std::unique_lock<std::mutex> lock(allocator->mutex);
			allocator->queues[m_slot].submitted_work -= m_work;
		}

	public:
		QueueWorkToken(QueueWorkToken const&) = delete;
		QueueWorkToken& operator=(QueueWorkToken const&) = delete;

		QueueWorkToken(QueueWorkToken&& other) noexcept
			: m_state(std::move(other.m_state)),
			m_slot(std::exchange(other.m_slot, 0u)),
			m_work(std::exchange(other.m_work, 0u)) {
		}

		QueueWorkToken& operator=(QueueWorkToken&& other) noexcept {
			if (this != &other) {
				Retire();
				m_state = std::move(other.m_state);
				m_slot = std::exchange(other.m_slot, 0u);
				m_work = std::exchange(other.m_work, 0u);
			}
			return *this;
		}

		~QueueWorkToken() noexcept {
			Retire();
		}

		QueueIdentifier GetQueue() const noexcept {
			return m_state->queues[m_slot].identifier;
		}
	};

	/** @note The return type must be complete here; construction remains private to this checked transition. */
	inline QueueWorkToken ManagedQueue::CommitReservedWork(std::uint64_t work) const {
		if (!m_state) {
			throw std::logic_error("Vulkan queue is not active");
		}
		std::unique_lock<std::mutex> lock(m_state->mutex);
		auto& queue = m_state->queues[m_slot];
		if (work == 0u || work > queue.reserved_work ||
		    work > std::numeric_limits<std::uint64_t>::max() - queue.submitted_work) {
			throw std::logic_error("Vulkan queue reservation is not available for submission");
		}
		queue.reserved_work -= work;
		queue.submitted_work += work;
		return QueueWorkToken(m_state, m_slot, work);
	}

	/** @brief Associates one batch with its queue and reserved work estimate. */
	struct QueueAssignment {
		std::size_t queue;
		std::uint64_t work;
	};

	/** @brief Owns selected queues and rolls back each batch that was never committed. */
	class QueueReservationSession final {
	private:
		std::shared_ptr<QueueAllocatorState> m_state;
		std::vector<ManagedQueue> m_queues;
		std::vector<QueueAssignment> m_assignments;
		std::vector<bool> m_committed;

		/**
		 * @brief Allows only whole-graph reservation to create the selected queue owners.
		 * @note Reserve holds the allocator lock, validates queue selection and commits load
		 * only after all native handles and session storage exist; public adoption cannot
		 * establish that correspondence between a physical slot and its shared queue.
		 */
		friend QueueReservationSession QueueAllocator::Reserve(
		    vk::SharedDevice const&,
		    std::shared_ptr<vk::detail::DispatchLoaderDynamic> const&,
		    std::span<QueueRequest const>
		);

		QueueReservationSession(
			std::shared_ptr<QueueAllocatorState> const& state_,
			std::vector<ManagedQueue>&& queues_,
			std::vector<QueueAssignment>&& assignments_,
			std::vector<bool>&& committed_
		) noexcept
			: m_state(state_),
			m_queues(std::move(queues_)),
			m_assignments(std::move(assignments_)),
			m_committed(std::move(committed_)) {
		}

		void Rollback() noexcept {
			auto allocator = std::move(m_state);
			if (!allocator) {
				return;
			}
			for (std::size_t index = 0u; index < m_assignments.size(); ++index) {
				if (!m_committed[index]) {
					auto const& assignment = m_assignments[index];
					m_queues[assignment.queue].CancelReservedWork(assignment.work);
				}
			}
		}

	public:
		QueueReservationSession(QueueReservationSession const&) = delete;
		QueueReservationSession& operator=(QueueReservationSession const&) = delete;

		QueueReservationSession(QueueReservationSession&& other) noexcept
			: m_state(std::move(other.m_state)),
			m_queues(std::move(other.m_queues)),
			m_assignments(std::move(other.m_assignments)),
			m_committed(std::move(other.m_committed)) {
		}

		QueueReservationSession& operator=(QueueReservationSession&& other) noexcept {
			if (this != &other) {
				Rollback();
				m_queues = std::move(other.m_queues);
				m_assignments = std::move(other.m_assignments);
				m_committed = std::move(other.m_committed);
				m_state = std::move(other.m_state);
			}
			return *this;
		}

		~QueueReservationSession() noexcept {
			Rollback();
		}

		std::size_t GetAssignmentCount() const noexcept {
			return m_assignments.size();
		}

		QueueAssignment const& GetAssignment(
			std::size_t batch
		) const noexcept {
			return m_assignments[batch];
		}

		ManagedQueue& GetQueue(this auto&& self, std::size_t batch) noexcept {
			return self.m_queues[self.m_assignments[batch].queue];
		}

		/// Converts one batch from reserved load to submitted load. Call only
		/// after the native queue submission succeeds.
		QueueWorkToken Commit(std::size_t batch) {
			if (!m_state || batch >= m_assignments.size() || m_committed[batch]) {
				throw std::logic_error("Vulkan queue assignment is not active");
			}
			auto const& assignment = m_assignments[batch];
			auto token = m_queues[assignment.queue].CommitReservedWork(assignment.work);
			m_committed[batch] = true;
			return token;
		}
	};

	/** @note Queue and session types must be complete before their private creation functions are called. */
	QueueReservationSession QueueAllocator::Reserve(
			vk::SharedDevice const& device,
			std::shared_ptr<vk::detail::DispatchLoaderDynamic> const& dispatcher,
			std::span<QueueRequest const> requests
		) {
		for (std::size_t index = 0u; index < requests.size(); ++index) {
			ValidateRequest(requests[index], index, requests.size());
		}

		std::vector<std::vector<std::size_t>> successors(requests.size());
		std::vector<std::size_t> indegrees(requests.size(), 0u);
		for (std::size_t index = 0u; index < requests.size(); ++index) {
			for (std::size_t dependency : requests[index].dependencies) {
				successors[dependency].emplace_back(index);
				++indegrees[index];
			}
		}

		std::vector<std::size_t> selected_slots(requests.size());
		std::vector<bool> request_assigned(requests.size(), false);
		std::vector<bool> slot_selected(m_state->queues.size(), false);
		std::vector<std::uint64_t> projected_work(m_state->queues.size(), 0u);
		std::unique_lock<std::mutex> lock(m_state->mutex);

		auto IsCandidate = [&](std::size_t slot, QueueRequest const& request) {
			auto const& queue = m_state->queues[slot];
			return SupportsCapabilities(queue, request.required_capabilities) && ContainsFamily(request.allowed_families, queue.identifier.family);
			};

		/// A request's candidate count is invariant during the whole graph:
		/// IsCandidate reads only request and queue capabilities/families, none of
		/// which the loop below mutates. Precomputing the counts removes the
		/// per-request recount the selection loop used to repeat. The zero check
		/// stays inside the loop so only ready requests fail here; a request blocked
		/// behind a throwing dependency is never probed.
		std::vector<std::size_t> candidate_counts(requests.size());
		for (std::size_t index = 0u; index < requests.size(); ++index) {
			for (std::size_t slot = 0u; slot < m_state->queues.size(); ++slot) {
				candidate_counts[index] += IsCandidate(slot, requests[index]) ? 1u : 0u;
			}
		}

		/// True when lhs is the more constrained ready request: fewer candidate
		/// queues, then higher priority, then more estimated work, then earlier index.
		auto IsMoreConstrained = [&](std::size_t lhs, std::size_t rhs) {
			auto left_count = candidate_counts[lhs];
			auto right_count = candidate_counts[rhs];
			if (left_count != right_count) {
				return left_count < right_count;
			}
			auto const& left = requests[lhs];
			auto const& right = requests[rhs];
			if (left.priority != right.priority) {
				return left.priority > right.priority;
			}
			if (left.estimated_work != right.estimated_work) {
				return left.estimated_work > right.estimated_work;
			}
			return lhs < rhs;
		};

		for (std::size_t assigned_count = 0u; assigned_count < requests.size(); ++assigned_count) {
			/// Pick the most constrained ready request.
			std::optional<std::size_t> selected_request;
			for (std::size_t request_index = 0u;
				request_index < requests.size();
				++request_index) {
				if (request_assigned[request_index] || indegrees[request_index] != 0u) {
					continue;
				}
				if (candidate_counts[request_index] == 0u) {
					throw std::runtime_error(
						"No Vulkan queue satisfies a graph request"
					);
				}
				if (!selected_request || IsMoreConstrained(request_index, *selected_request)) {
					selected_request = request_index;
				}
			}
			if (!selected_request) {
				throw std::invalid_argument("Vulkan queue request dependencies contain a cycle");
			}

			auto request_index = *selected_request;
			auto const& request = requests[request_index];

			/// Smaller tuple = better queue for this request. The champion slot's own
			/// state never changes while scanning, so a running best score replaces
			/// the previous per-candidate recomputation of the champion's score.
			auto Score = [&](std::size_t slot) {
				auto const& queue = m_state->queues[slot];
				auto cross_queue_dependencies = std::ranges::count_if(
					request.dependencies,
					[&](std::size_t dependency) {
						return selected_slots[dependency] != slot;
					}
				);
				return std::tuple(
					request.preferred_family && queue.identifier.family != *request.preferred_family,
					CapabilityCount(queue.capabilities) - CapabilityCount(request.required_capabilities),
					std::abs(queue.priority - request.priority),
					queue.reserved_work + queue.submitted_work + projected_work[slot],
					cross_queue_dependencies,
					!slot_selected[slot],
					queue.identifier.family,
					queue.identifier.index
				);
				};

			std::optional<std::size_t> selected_slot;
			std::optional<decltype(Score(0u))> best_score;
			for (std::size_t slot = 0u; slot < m_state->queues.size(); ++slot) {
				if (!IsCandidate(slot, request)) {
					continue;
				}
				auto score = Score(slot);
				if (!best_score || score < *best_score) {
					selected_slot = slot;
					best_score = score;
				}
			}

			selected_slots[request_index] = *selected_slot;
			slot_selected[*selected_slot] = true;
			auto work = NormalizedWork(request.estimated_work);
			auto const& queue = m_state->queues[*selected_slot];
			if (work > std::numeric_limits<std::uint64_t>::max() -
				queue.reserved_work -
				queue.submitted_work -
				projected_work[*selected_slot]) {
				throw std::overflow_error("Vulkan queue work estimate overflow");
			}
			projected_work[*selected_slot] += work;
			request_assigned[request_index] = true;
			for (std::size_t successor : successors[request_index]) {
				--indegrees[successor];
			}
		}

		std::vector<std::size_t> slot_to_managed(
			m_state->queues.size(),
			std::numeric_limits<std::size_t>::max()
		);
		std::vector<ManagedQueue> managed_queues;
		managed_queues.reserve(std::ranges::count(slot_selected, true));
		for (std::size_t slot = 0u; slot < m_state->queues.size(); ++slot) {
			if (!slot_selected[slot]) {
				continue;
			}
			auto identifier = m_state->queues[slot].identifier;
			vk::Queue native_queue = device->getQueue(
				identifier.family,
				identifier.index,
				*dispatcher
			);
			slot_to_managed[slot] = managed_queues.size();
			managed_queues.push_back(
				ManagedQueue(
					m_state,
					slot,
					vk::SharedQueue(native_queue, device)
				)
			);
		}

		std::vector<QueueAssignment> assignments;
		assignments.reserve(requests.size());
		for (std::size_t index = 0u; index < requests.size(); ++index) {
			assignments.emplace_back(
				slot_to_managed[selected_slots[index]],
				NormalizedWork(requests[index].estimated_work)
			);
		}
		std::vector<bool> committed(requests.size(), false);
		QueueReservationSession result(
			m_state,
			std::move(managed_queues),
			std::move(assignments),
			std::move(committed)
		);

		/// This is the only allocator-state mutation in Reserve. Everything that
		/// can allocate or query Vulkan has already completed successfully.
		for (std::size_t index = 0u; index < requests.size(); ++index) {
			auto slot = selected_slots[index];
			auto work = NormalizedWork(requests[index].estimated_work);
			m_state->queues[slot].reserved_work += work;
		}
		return result;

	}

}
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
