module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <span>
#endif // !defined(__cpp_lib_modules)
#if !defined(__EMSCRIPTEN__)
#include <tbb/parallel_for_each.h>
#include <tbb/task_group.h>
#endif // !defined(__EMSCRIPTEN__)
#include <slang.h>
#include <slang-com-ptr.h>

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :slang_compiler;

namespace fyuu_rhi::shader {
	/** @brief Slang code generation runs on a fully linked program with per-entry outputs. */
	void CompilePending(slang::IComponentType* linked, std::span<PendingCompile> pending) {
		auto Compile = [linked](PendingCompile& task) {
			task.status = linked->getEntryPointCode(
			    static_cast<SlangInt>(task.entry_index),
			    0,
			    task.code.writeRef(),
			    task.diagnostics.writeRef()
			);
		};
#if !defined(__EMSCRIPTEN__)
		if (pending.size() > 1) {
			/// @brief Cancellation of an enclosing TBB task must not leave empty shader slots.
			tbb::task_group_context context{tbb::task_group_context::isolated};
			tbb::parallel_for_each(pending, Compile, context);
			return;
		}
#endif // !defined(__EMSCRIPTEN__)
		for (auto& task : pending) {
			Compile(task);
		}
	}
} // namespace fyuu_rhi::shader
