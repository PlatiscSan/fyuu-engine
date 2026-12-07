module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <utility>

#include <mutex>
#endif
#include <angelscript.h>

module fyuu_engine:script_execution;
#if defined(__cpp_lib_modules)
import std;
#endif
import :asset_registry;

namespace fyuu_engine::scripting {
	/** @brief Borrows the active synchronous call's Runtime lock and optional asset package.
	 * @note The engine, lock and group domain remain valid through context and input destruction.
	 * Nested script callbacks execute synchronously on this thread and share the same domain.
	 */
	struct ScriptToolExecution {
		asIScriptEngine* engine;
		std::unique_lock<std::mutex>* compiler_lock;
		AssetPackageData const* asset_package;
	};
} // namespace fyuu_engine::scripting

namespace {
	/** @brief Borrows stack-owned execution state only within its matching dynamic scope. */
	thread_local fyuu_engine::scripting::ScriptToolExecution* s_current_execution = nullptr;
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Restores the previous call domain after all synchronous callbacks and SDK cleanup finish. */
	class ScriptToolExecutionScope {
	private:
		ScriptToolExecution* m_previous;

	public:
		explicit ScriptToolExecutionScope(ScriptToolExecution* execution) noexcept :
		    m_previous{std::exchange(s_current_execution, execution)} {
		}
		ScriptToolExecutionScope(ScriptToolExecutionScope const&) = delete;
		ScriptToolExecutionScope& operator=(ScriptToolExecutionScope const&) = delete;
		~ScriptToolExecutionScope() noexcept {
			s_current_execution = m_previous;
		}
	};

	/** @brief Borrows the current engine's synchronous tool domain; cross-Runtime access is rejected. */
	ScriptToolExecution* CurrentScriptToolExecution(asIScriptEngine* engine) {
		if (!s_current_execution || s_current_execution->engine != engine ||
		    !s_current_execution->compiler_lock) {
			throw std::logic_error{"Native tools require an active call in their owning Runtime"};
		}
		return s_current_execution;
	}
} // namespace fyuu_engine::scripting
