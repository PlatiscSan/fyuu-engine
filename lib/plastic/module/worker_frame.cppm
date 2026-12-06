module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <atomic>
#include <exception>

#include <stop_token>
#include <thread>

#include <condition_variable>
#include <mutex>
#include <type_traits>
#include <utility>
#include <variant>
#endif // !defined(__cpp_lib_modules)

export module plastic:worker_frame;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

export namespace plastic {

	/**
	 * @brief Owns a worker thread and a state constructed on that thread's stack.
	 * @note The atomic pointer is touched only while publishing the frame.
	 * RunFunc must keep running until stop is requested and must not throw.
	 * StopFunc runs on the thread requesting stop and must wake a blocked RunFunc.
	 */
	template <class State, class RunFunc, class StopFunc> class WorkerFrame {
	private:
		struct Frame {
			std::variant<State, std::exception_ptr> value{
			    std::in_place_index<1>,
			    std::exception_ptr{}
			};
		};

		static_assert(
		    std::is_invocable_v<RunFunc&, State&, std::stop_token>,
		    "WorkerFrame RunFunc must be invocable as (State&, std::stop_token)"
		);
		static_assert(
		    std::is_nothrow_invocable_v<StopFunc&, State&>,
		    "WorkerFrame StopFunc must be noexcept-invocable as (State&)"
		);

		std::atomic<Frame*> m_state{nullptr};
		std::jthread m_thread;

	public:
		/**
		 * @brief Constructs the state on the worker stack, publishes it, and starts RunFunc.
		 * @param arg_Run Callable executed against the worker-stack state.
		 * @param arg_Stop Callable that wakes a blocked Run during destruction.
		 * @param arg_Initialize Initializes the worker-stack state before it is published.
		 */
		template <class InitializeFunc>
		explicit WorkerFrame(
		    RunFunc const& arg_Run,
		    StopFunc const& arg_Stop,
		    InitializeFunc const& arg_Initialize
		) :
		    m_thread{[this, Run = arg_Run, Stop = arg_Stop, Initialize = arg_Initialize](
		                 std::stop_token token
		             ) mutable {
			    Frame frame;
			    try {
				    auto& state = frame.value.template emplace<State>();
				    Initialize(state);
			    } catch (...) {
				    frame.value.template emplace<std::exception_ptr>(std::current_exception());
				    m_state.store(&frame, std::memory_order::release);
				    m_state.notify_one();
				    /**
				     * @brief Keeps the failed construction frame alive until WorkerFrame is destroyed.
				     * @note The owner constructor must read the published error after the handshake.
				     * The predicate is always false, so only a stop request ends this park; the owning
				     * jthread joins after the constructor has observed and rethrown the error.
				     */
				    std::mutex mutex;
				    std::condition_variable_any condition;
				    std::unique_lock lock{mutex};
				    condition.wait(lock, token, []() {
					    return false;
				    });
				    return;
			    }

			    auto& state = std::get<State>(frame.value);
			    std::atomic_bool stop_completed = false;
			    std::stop_callback on_stop(token, [&Stop, &state, &stop_completed]() noexcept {
				    Stop(state);
				    stop_completed.store(true, std::memory_order::release);
				    stop_completed.notify_one();
			    });
			    m_state.store(&frame, std::memory_order::release);
			    m_state.notify_one();
			    Run(state, token);
			    /// @brief Run can observe stop before its callback is called.
			    stop_completed.wait(false, std::memory_order::acquire);
		    }} {
			m_state.wait(nullptr, std::memory_order::acquire);
			auto* frame = m_state.load(std::memory_order::acquire);
			if (auto* error = std::get_if<std::exception_ptr>(&frame->value)) {
				std::rethrow_exception(*error);
			}
		}

		WorkerFrame(WorkerFrame const&) = delete;
		WorkerFrame& operator=(WorkerFrame const&) = delete;

		/** @brief Moves the running worker by transferring its frame pointer and thread handle. */
		WorkerFrame(WorkerFrame&& other) noexcept :
		    m_state{other.m_state.exchange(nullptr, std::memory_order::acq_rel)},
		    m_thread{std::move(other.m_thread)} {
		}

		/** @brief Stops the current worker and takes ownership of the source worker. */
		WorkerFrame& operator=(WorkerFrame&& other) noexcept {
			if (this != &other) {
				if (m_thread.joinable()) {
					m_thread.request_stop();
					m_thread.join();
				}
				m_state.store(nullptr, std::memory_order::release);
				m_state.store(
				    other.m_state.exchange(nullptr, std::memory_order::acq_rel),
				    std::memory_order::release
				);
				m_thread = std::move(other.m_thread);
			}
			return *this;
		}

		/** @brief Requests stop, wakes the worker through StopFunc, and joins it. */
		~WorkerFrame() noexcept {
			if (m_thread.joinable()) {
				m_thread.request_stop();
				m_thread.join();
			}
			m_state.store(nullptr, std::memory_order::release);
		}

		/** @brief Returns the worker's live stack state, or null after it exits. */
		State* Get() const noexcept {
			auto* frame = m_state.load(std::memory_order::acquire);
			return frame ? std::get_if<State>(&frame->value) : nullptr;
		}

		/** @brief Reports whether the worker state is still alive. */
		explicit operator bool() const noexcept {
			return Get() != nullptr;
		}
	};

	/** @brief Deduces callable types while constructing a WorkerFrame. */
	template <class State, class RunFunc, class StopFunc, class InitializeFunc>
	auto MakeWorkerFrame(RunFunc&& Run, StopFunc&& Stop, InitializeFunc const& Initialize) {
		return WorkerFrame<State, std::decay_t<RunFunc>, std::decay_t<StopFunc>>{
		    std::forward<RunFunc>(Run),
		    std::forward<StopFunc>(Stop),
		    Initialize
		};
	}

} // namespace plastic
