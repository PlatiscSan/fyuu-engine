module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <utility>

#include <deque>

#include <functional>

#include <condition_variable>
#include <mutex>
#include <thread>
#endif

module fyuu_engine:resource_tasks;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	/** @brief Runs admitted resource creations in order on a lazily started Runtime worker.
	 * @note Runtime retires this worker before releasing its scripting backends.
	 */
	class ResourceTasks {
	private:
		std::mutex m_mutex;
		std::condition_variable m_available;
		std::deque<std::function<void()>> m_tasks;
		bool m_stopping = false;
		std::thread m_worker;

		void Run() {
			for (;;) {
				std::function<void()> Task;
				{
					std::unique_lock lock{m_mutex};
					m_available.wait(lock, [this] {
						return m_stopping || !m_tasks.empty();
					});
					if (m_tasks.empty()) {
						return;
					}
					Task = std::move(m_tasks.front());
					m_tasks.pop_front();
				}
				Task();
			}
		}

	public:
		~ResourceTasks() {
			if (m_worker.joinable()) {
				{
					std::lock_guard lock{m_mutex};
					m_stopping = true;
				}
				m_available.notify_one();
				m_worker.join();
			}
		}

		/** @brief Queues a task while the owning Runtime is alive. */
		void Submit(std::function<void()>&& Task) {
			std::lock_guard lock{m_mutex};
			if (!m_worker.joinable()) {
				m_worker = std::thread{[this] { Run(); }};
			}
			m_tasks.push_back(std::move(Task));
			m_available.notify_one();
		}
	};
} // namespace fyuu_engine
