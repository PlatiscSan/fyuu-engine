/** @file host.cppm
 * @brief Application template for owning a Runtime and polling host events.
 */
module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <concepts>
#endif
export module fyuu_engine:host;
import :configuration;
import :runtime;
#if defined(__cpp_lib_modules)
import std;
#endif

export namespace fyuu_engine::host {

	/** @brief A callable that processes host events and returns whether execution should continue. */
	template <class EventPump>
	concept EventPumpConcept = requires(EventPump& pump) {
		{ pump() } -> std::same_as<bool>;
	};

	/** @brief Owns the Runtime and stop state for an application-controlled event loop.
	 * @tparam MainWindow Type of the window owned by the application.
	 * @tparam EventPump Callable that processes events for the application's window.
	 */
	template <class MainWindow, EventPumpConcept EventPump> class Application {
	private:
		MainWindow& m_window;
		bool m_stop_requested = false;

		EventPump Pump;
		Runtime m_runtime;

	public:
		/** @brief Initializes the Runtime and stores the event pump.
		 * @param window The application's window, which outlives this object.
		 * @param Pump_ Event pump to copy.
		 * @param runtime_desc Configuration for the owned Runtime.
		 */
		Application(
		    MainWindow& window,
		    EventPump const& Pump_,
		    RuntimeDescriptor const& runtime_desc
		) : m_window(window), Pump(Pump_), m_runtime(runtime_desc) {
		}

		/** @brief Accesses the runtime owned by this application. */
		Runtime& GetRuntime() noexcept {
			return m_runtime;
		}

		/** @brief Returns whether the event pump or application has requested a stop. */
		bool StopRequested() const noexcept {
			return m_stop_requested;
		}

		/** @brief Requests a stop and prevents further event-pump calls. */
		void RequestStop() noexcept {
			m_stop_requested = true;
		}

		/** @brief Calls the event pump once if a stop has yet to be requested.
		 * @return Whether the application should continue.
		 */
		bool PumpEvents() {
			if (!m_stop_requested && !Pump()) {
				RequestStop();
			}
			return !m_stop_requested;
		}
	};

} // namespace fyuu_engine::host
