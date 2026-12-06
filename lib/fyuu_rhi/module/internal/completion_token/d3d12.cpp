module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <utility>
#include <vector>

#include <limits>

#include <mutex>

#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <d3d12.h>
#include <wrl.h>
#endif // defined(_WIN32)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_completion_token;
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :completion_token_dispatch;
import :d3d12_data;
import :d3d12_utility;
import :memory_pressure;

namespace {
	constexpr std::uint64_t FailedFence = (std::numeric_limits<std::uint64_t>::max)();

	/** @brief Keeps one working set while pressure controls only spare capacity.
	 * @note Saturation prevents overflow when combining the two bounded budgets.
	 */
	constexpr std::size_t CommandListRetentionLimit(
		std::size_t demand,
		std::size_t spare
	) noexcept {
		auto maximum = (std::numeric_limits<std::size_t>::max)();
		return spare > maximum - demand ? maximum : demand + spare;
	}

	static_assert(CommandListRetentionLimit(1u, 0u) == 1u);
	static_assert(CommandListRetentionLimit(3u, 0u) == 3u);
	static_assert(CommandListRetentionLimit(3u, 3u) == 6u);
	static_assert(CommandListRetentionLimit(0u, 0u) == 0u);
	static_assert(
		CommandListRetentionLimit((std::numeric_limits<std::size_t>::max)(), 1u) ==
		(std::numeric_limits<std::size_t>::max)()
	);
}

namespace fyuu_rhi::d3d12 {
	QueueContext::ManagedCommandList&
	QueueContext::ManagedCommandList::operator=(
		ManagedCommandList&& other
	) noexcept {
		if (this == &other) {
			return *this;
		}
		/// Retain the overwritten work until the existing destructor can retire it safely.
		ManagedCommandList previous(std::move(*this));
		m_owner = std::move(other.m_owner);
		m_impl = std::move(other.m_impl);
		m_descriptors = std::move(other.m_descriptors);
		m_fence_value = std::exchange(other.m_fence_value, 0u);
		m_is_open = std::exchange(other.m_is_open, false);
		m_retention_demand = std::exchange(other.m_retention_demand, 0u);
		return *this;
	}

	QueueContext::ManagedCommandList::~ManagedCommandList() noexcept {
		try {
			if (!m_owner || !m_impl) {
				return;
			}
			if (
				m_fence_value != 0u &&
				m_owner->fence->GetCompletedValue() < m_fence_value
			) {
				WaitForFence(
					m_owner->fence,
					m_fence_value
				);
			}
			if (m_is_open) {
				(void)m_impl->Close();
			}
			/// @brief Pressure trims spare lists, never the next graph's working set.
			/// A zero idle budget formerly destroyed every single-batch allocator.
			auto limit = CommandListRetentionLimit(
				m_retention_demand,
				details::IdleRetentionLimit(m_retention_demand)
			);
			std::unique_lock<std::mutex> lock(m_owner->command_lists_mutex);
			while (m_owner->command_lists.size() > limit) {
				m_owner->command_lists.pop_back();
			}
			if (m_owner->command_lists.size() < limit) {
				m_owner->command_lists.emplace_back(std::move(m_impl));
			}
		}
		catch (...) {
		}
	}

}

namespace fyuu_rhi::execution {
	template <>
	struct PollCompletionToken<d3d12::CompletionToken> {
		d3d12::CompletionToken* token;

		bool operator()() const noexcept {
			for (auto& commands : token->command_lists) {
				if (
					!commands.m_impl ||
					!commands.m_owner ||
					commands.m_fence_value == 0u
				) {
					continue;
				}
				auto completed = commands.m_owner->fence->GetCompletedValue();
				if (completed == FailedFence) {
					// Detection happened here; the tracker names the reason and dumps the
					// DRED data the debug settings captured. DRED detects nothing by
					// itself, so this order is what the D3D12 documentation prescribes.
					commands.m_owner->ReportRemoval();
					try {
						auto device = d3d12::GetLogicalDevice(commands.m_owner->impl);
						d3d12::ThrowIfFailed(device->GetDeviceRemovedReason());
					}
					catch (...) {
						if (!token->exception) {
							token->exception = std::current_exception();
						}
					}
					commands.m_owner.reset();
					return true;
				}
				if (completed < commands.m_fence_value) {
					return false;
				}
			}
			return true;
		}
	};

	template <>
	struct GetCompletionTokenError<d3d12::CompletionToken> {
		d3d12::CompletionToken* token;

		std::exception_ptr operator()() const noexcept {
			return token->exception;
		}
	};

	template <>
	struct IsCompletionTokenStopped<d3d12::CompletionToken> {
		d3d12::CompletionToken* token;

		bool operator()() const noexcept {
			return token->is_cancelled;
		}
	};

	template <>
	struct WaitCompletionToken<d3d12::CompletionToken> {
		d3d12::CompletionToken* token;

		/// Longest one fence wait blocks. It only bounds how promptly a stop request is
		/// noticed; a fence that reaches its value sooner releases the wait immediately.
		static constexpr std::uint32_t WaitTimeoutMilliseconds = 50u;

		bool operator()(std::stop_token stop_token) const noexcept {
			// The loop lives here rather than at the call site so that this returns false
			// only for a stop request: a bounded wait that merely elapsed must never be
			// reported as incomplete, because the caller reads false as "abandon, do not
			// hand the bindings to the receiver".
			for (;;) {
				if (PollCompletionToken<d3d12::CompletionToken>{ token }()) {
					return true;
				}
				if (stop_token.stop_requested()) {
					return false;
				}
				// One token can span several queues, so a single reached fence is not enough
				// to report completion: block on the first entry Poll() still considers
				// outstanding and let the next iteration re-decide. Poll() skips the same
				// entries skipped here, so at least one wait always happens and this cannot
				// spin.
				for (auto const& commands : token->command_lists) {
					if (
						!commands.m_impl ||
						!commands.m_owner ||
						commands.m_fence_value == 0u
					) {
						continue;
					}
					if (commands.m_owner->fence->GetCompletedValue() >= commands.m_fence_value) {
						continue;
					}
					try {
						// Unlike the destructor path this must never wait forever, so the
						// event timeout is finite.
						(void)fyuu_rhi::d3d12::WaitForFenceFor(
							commands.m_owner->fence,
							commands.m_fence_value,
							WaitTimeoutMilliseconds
						);
					}
					catch (...) {
						// SetEventOnCompletion fails once the device is gone; Poll() below
						// records the removal reason and reports terminal.
					}
					break;
				}
			}
		}
	};
}
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__)
