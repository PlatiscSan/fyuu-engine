module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <concepts>
#endif
export module fyuu_host;
#if defined(__cpp_lib_modules)
import std;
#endif
export import fyuu_engine;

export namespace fyuu_engine::host {

	template <class EventPump>
	concept EventPumpConcept = requires(EventPump& pump) {
		{ pump() } -> std::same_as<bool>;
	};

	template <class MainWindow, EventPumpConcept EventPump> class Application {
	private:
		MainWindow& m_window;
		bool m_stop_requested = false;

		EventPump Pump;
		Runtime m_runtime;

	public:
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

		bool StopRequested() const noexcept {
			return m_stop_requested;
		}

		void RequestStop() noexcept {
			m_stop_requested = true;
		}

		/** @brief Pumps platform events until the event source or application requests a stop. */
		bool PumpEvents() {
			if (!m_stop_requested && !Pump()) {
				RequestStop();
			}
			return !m_stop_requested;
		}
	};

} // namespace fyuu_engine::host
