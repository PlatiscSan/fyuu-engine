module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstdlib>
#include <stdexcept>
#include <utility>

#include <string>

#include <atomic>

#include <string_view>
#endif // !defined(__cpp_lib_modules)
module fyuu_rhi:context;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :instance;
import :cache;
import :log;
import :memory_pressure;
import :slang;

namespace fyuu_rhi {
	/// @brief Starts the process-wide diagnostics one instance asked for.
	void BindContext(InstanceDescriptor const&, log::Logger* log) {
		shader::RefreshSlang(log);
		details::StartProcessMemorySummaries(log);
	}

} // namespace fyuu_rhi
