module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>

#include <mutex>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <slang.h>
#include <slang-com-ptr.h>

module fyuu_rhi:slang_session;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

namespace fyuu_rhi {
	/**
	 * @brief Lazily creates one Slang global session per compiling thread across backends.
	 * @note Keep front-end work on the owning thread. Join concurrent code generation
	 *       on fully linked components before releasing them or leaving the thread.
	 */
	[[nodiscard]] slang::IGlobalSession* GetThreadSlangSession() {
		static thread_local std::once_flag s_once;
		static thread_local Slang::ComPtr<slang::IGlobalSession> s_global;
		std::call_once(s_once, [] {
			auto const result = slang::createGlobalSession(s_global.writeRef());
			if (SLANG_FAILED(result)) {
				throw std::runtime_error(std::format("Slang initialization failed ({})", result));
			}
		});
		return s_global.get();
	}
} // namespace fyuu_rhi
