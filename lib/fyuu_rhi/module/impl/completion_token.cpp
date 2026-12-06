module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <deque>

#include <condition_variable>
#include <mutex>

#include <variant>

#include <stop_token>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import plastic;
import :completion_token_dispatch;
import :completion_token_factory;
import :execution;
import :webgpu_completion_token;
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
import :metal_completion_token;
#endif // defined(__APPLE__)
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
import :d3d12_completion_token;
import :opengl_instance_wgl;
#endif // defined(_WIN32)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
import :opengl_completion_token;
import :vulkan_completion_token;
#endif // !defined(__APPLE__)

namespace fyuu_rhi::execution {

	CompletionToken::CompletionToken() noexcept = default;
	CompletionToken::CompletionToken(ImplementationStorage&& impl) noexcept :
	    m_impl(std::move(impl)) {
	}
	CompletionToken::CompletionToken(CompletionToken&& other) noexcept = default;
	CompletionToken& CompletionToken::operator=(CompletionToken&& other) noexcept = default;
	CompletionToken::~CompletionToken() noexcept = default;

	bool CompletionToken::Poll() noexcept {
		if (!m_impl) {
			return true;
		}
		return std::visit(
		    []<class NativeCompletionToken>(NativeCompletionToken& native) noexcept {
			    return PollCompletionToken<NativeCompletionToken>{&native}();
		    },
		    m_impl->native
		);
	}

	std::exception_ptr CompletionToken::Error() noexcept {
		if (!m_impl) {
			return {};
		}
		return std::visit(
		    []<class NativeCompletionToken>(NativeCompletionToken& native) noexcept {
			    return GetCompletionTokenError<NativeCompletionToken>{&native}();
		    },
		    m_impl->native
		);
	}

	bool CompletionToken::IsStopped() noexcept {
		if (!m_impl) {
			return false;
		}
		return std::visit(
		    []<class NativeCompletionToken>(NativeCompletionToken& native) noexcept {
			    return IsCompletionTokenStopped<NativeCompletionToken>{&native}();
		    },
		    m_impl->native
		);
	}

	bool CompletionToken::Wait(std::stop_token stop_token) noexcept {
		if (!m_impl) {
			return true;
		}
		return std::visit(
		    [stop_token]<class NativeCompletionToken>(NativeCompletionToken& native) noexcept {
			    return WaitCompletionToken<NativeCompletionToken>{&native}(stop_token);
		    },
		    m_impl->native
		);
	}

	namespace details {

#if defined(__EMSCRIPTEN__)
		namespace {
			/** @brief Browser-thread queue; owns operations until their terminal delivery. */
			struct BrowserCompletionDriver {
				std::deque<CompletionTask> tasks;
				bool scheduled = false;
				bool delivering = false;
				bool shutting_down = false;
			};

			BrowserCompletionDriver& BrowserDriver() {
				static BrowserCompletionDriver driver;
				return driver;
			}

			/** @brief Poll CPU completion state from a timer, never from the GPU callback.
			 * @note Never suspend this callback: another frame may need Asyncify for Map.
			 * FIFO delivery matches the native driver and bounds each turn to 32 tasks.
			 */
			void PumpBrowserCompletions(void*) {
				auto& driver = BrowserDriver();
				driver.scheduled = false;
				driver.delivering = true;
				for (
				    std::size_t delivered = 0u; delivered < 32u && !driver.tasks.empty();
				    ++delivered
				) {
					if (!driver.tasks.front().TryInvoke()) {
						break;
					}
					driver.tasks.pop_front();
				}
				driver.delivering = false;
				if (!driver.tasks.empty() && !driver.scheduled) {
					driver.scheduled = true;
					emscripten_async_call(PumpBrowserCompletions, nullptr, 1);
				}
			}
		} // namespace

		void EnqueueCompletionTask(CompletionTask&& task) {
			auto& driver = BrowserDriver();
			/** @note Reentrant submissions during draining remain queued: synchronous
			 * waiting here would suspend the driver callback and contend with shutdown.
			 */
			if (driver.shutting_down && !driver.delivering) {
				task(std::stop_token{});
				return;
			}
			driver.tasks.emplace_back(std::move(task));
			if (!driver.scheduled && !driver.delivering) {
				driver.scheduled = true;
				emscripten_async_call(PumpBrowserCompletions, nullptr, 0);
			}
		}

		void ShutdownCompletionDriver() {
			auto& driver = BrowserDriver();
			if (driver.delivering) {
				throw std::logic_error("Cannot drain browser completions from a receiver callback");
			}
			driver.shutting_down = true;
			while (!driver.tasks.empty()) {
				emscripten_sleep(1u);
			}
		}
#else
		namespace {

			/**
			 * @brief Completion driver state, owned by the stack frame of RunCompletionDriver.
			 *
			 * One driver thread serves the process. It runs each task's native wait and then that
			 * task's receiver, so there is no worker pool and nothing to size: the delivering side
			 * is deliberately serial, and the state lives on the driver's own frame under
			 * a WorkerFrame owner.
			 */
			struct DriverState {
				std::mutex mutex;
				/// Stop-token-aware, so WorkerFrame teardown wakes the driver without a
				/// polling timer and without a separate stop_source.
				std::condition_variable_any condition;
				std::deque<CompletionTask> tasks;
				/// Notified by the driver once every queued task has been delivered.
				std::condition_variable drained_condition;
				bool shutting_down = false;
				bool drained = false;
			};

			void RunCompletionDriver(DriverState& state, std::stop_token stop) {
				for (;;) {
					CompletionTask task;
					{
						std::unique_lock lock(state.mutex);
						state.condition.wait(lock, stop, [&state]() {
							return !state.tasks.empty() || state.shutting_down;
						});
						if (state.tasks.empty()) {
							// Only reachable while shutting down or once this thread's own stop was
							// requested, with nothing left to deliver.
							break;
						}
						task = std::move(state.tasks.front());
						state.tasks.pop_front();
					}
					// Blocks in the backend's native wait and then delivers exactly one terminal
					// signal; a requested stop makes the task report cancellation instead.
					task(stop);
				}

				{
					std::unique_lock lock(state.mutex);
					state.drained = true;
					state.drained_condition.notify_all();
					// Park until this thread is torn down at process exit, rather than returning.
					// Holding the frame keeps the published state valid for the rest of the
					// process, so a submitter arriving after shutdown locks a live object instead
					// of a dangling pointer. The stop-aware wait costs nothing while parked and is
					// what lets the WorkerFrame destructor join this thread at exit.
					//
					// The stop request must not be raised on the explicit shutdown path: once it
					// is, every stop-aware wait below returns immediately and this park would
					// become a no-op, destroying the state under the shutdown caller.
					state.condition.wait(lock, stop, []() {
						return false;
					});
				}
			}

			/** @brief Wakes a parked driver so WorkerFrame can join it. */
			void StopCompletionDriver(DriverState& state) noexcept {
				{
					std::lock_guard lock{state.mutex};
					state.shutting_down = true;
				}
				state.condition.notify_all();
			}

			/// Returns the driver's state, starting the driver on first use; null once stopped.
			DriverState* AcquireDriver() {
				// Construct the worker on first use, after the backend instance that submitted
				// the first task. Function-local static destruction therefore joins the worker
				// before those backend instances are destroyed at process exit.
				static auto s_driver = plastic::MakeWorkerFrame<DriverState>(
				    [](DriverState& state, std::stop_token stop) {
#if defined(_WIN32)
				        opengl::WGLThreadContextScope context;
#endif // defined(_WIN32)
				        RunCompletionDriver(state, stop);
				    },
				    [](DriverState& state) noexcept {
				        StopCompletionDriver(state);
				    },
				    [](DriverState&) {
				    }
				);
				return s_driver.Get();
			}

		} // namespace

		void EnqueueCompletionTask(CompletionTask&& task) {
			DriverState* driver = AcquireDriver();
			static std::stop_source s_stop_source;
			static std::once_flag s_stop_source_once;
			std::call_once(s_stop_source_once, []() {
				std::atexit([]() {
					s_stop_source.request_stop();
				});
			});

			if (!driver) {
				// The driver has stopped, so deliver on this thread rather than leave the
				// operation without a terminal signal. A default stop token never reports a stop,
				// so this waits for the real result instead of a cancellation.
				task(s_stop_source.get_token());
				return;
			}
			{
				std::unique_lock lock(driver->mutex);
				if (driver->shutting_down) {
					task(s_stop_source.get_token());
					return;
				}
				driver->tasks.emplace_back(std::move(task));
			}
			driver->condition.notify_one();
		}

		void ShutdownCompletionDriver() {
			DriverState* driver = AcquireDriver();
			if (!driver) {
				return;
			}
			{
				std::unique_lock lock(driver->mutex);
				if (driver->shutting_down) {
					return;
				}
				driver->shutting_down = true;
			}
			driver->condition.notify_all();
			// The driver keeps running the queue, so every operation still in flight reaches a
			// terminal state here. Its work is already submitted, so this waits for the real
			// result rather than reporting a cancellation the GPU cannot honour.
			std::unique_lock lock(driver->mutex);
			driver->drained_condition.wait(lock, [driver]() {
				return driver->drained;
			});
		}

#endif // defined(__EMSCRIPTEN__)
	} // namespace details

} // namespace fyuu_rhi::execution
