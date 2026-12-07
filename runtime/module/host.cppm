/** @file host.cppm
 * \~english
 * @brief Application template for owning a Runtime and polling host events.
 * \~chinese
 * @brief 持有 Runtime 并轮询宿主事件的应用模板。
 * \~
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

	/**
	 * \~english
	 * @brief A callable that processes host events and returns whether execution should continue.
	 * \~chinese
	 * @brief 处理宿主事件并返回应用是否继续运行的可调用对象。
	 * \~
	 */
	template <class EventPump>
	concept EventPumpConcept = requires(EventPump& pump) {
		{ pump() } -> std::same_as<bool>;
	};

	/**
	 * \~english
	 * @brief Owns the Runtime and stop state for an application-controlled event loop.
	 * @tparam MainWindow Type of the window owned by the application.
	 * @tparam EventPump Callable that processes events for the application's window.
	 * \~chinese
	 * @brief 为应用自行运行的事件循环持有 Runtime 和停止状态。
	 * @tparam MainWindow 由应用持有的窗口类型。
	 * @tparam EventPump 处理应用窗口事件的可调用对象。
	 * \~
	 */
	template <class MainWindow, EventPumpConcept EventPump> class Application {
	private:
		MainWindow& m_window;
		bool m_stop_requested = false;

		EventPump Pump;
		Runtime m_runtime;

	public:
		/**
		 * \~english
		 * @brief Initializes the Runtime and stores the event pump.
		 * @param window The application's window, which outlives this object.
		 * @param Pump_ Event pump to copy.
		 * @param runtime_desc Configuration for the owned Runtime.
		 * \~chinese
		 * @brief 初始化 Runtime 并保存事件回调。
		 * @param window 应用窗口，必须比此对象存活得更久。
		 * @param Pump_ 要复制的事件回调。
		 * @param runtime_desc 用于初始化 Runtime 的配置。
		 * \~
		 */
		Application(
		    MainWindow& window,
		    EventPump const& Pump_,
		    RuntimeDescriptor const& runtime_desc
		) : m_window(window), Pump(Pump_), m_runtime(runtime_desc) {
		}

		/**
		 * \~english
		 * @brief Accesses the runtime owned by this application.
		 * \~chinese
		 * @brief 访问此应用对象持有的 Runtime。
		 * \~
		 */
		Runtime& GetRuntime() noexcept {
			return m_runtime;
		}

		/**
		 * \~english
		 * @brief Returns whether the event pump or application has requested a stop.
		 * \~chinese
		 * @brief 查询事件回调或应用是否已请求停止。
		 * \~
		 */
		bool StopRequested() const noexcept {
			return m_stop_requested;
		}

		/**
		 * \~english
		 * @brief Requests a stop and prevents further event-pump calls.
		 * \~chinese
		 * @brief 请求停止，并禁止继续调用事件回调。
		 * \~
		 */
		void RequestStop() noexcept {
			m_stop_requested = true;
		}

		/**
		 * \~english
		 * @brief Calls the event pump once if a stop has yet to be requested.
		 * @return Whether the application should continue.
		 * \~chinese
		 * @brief 尚未请求停止时调用一次事件回调。
		 * @return 应用是否应继续运行。
		 * \~
		 */
		bool PumpEvents() {
			if (!m_stop_requested && !Pump()) {
				RequestStop();
			}
			return !m_stop_requested;
		}
	};

} // namespace fyuu_engine::host
