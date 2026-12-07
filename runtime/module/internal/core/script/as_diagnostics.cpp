module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>

#include <string>

#include <string_view>
#endif
#include <angelscript.h>

module fyuu_engine:as_diagnostics;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::scripting {
	/** @brief Captures execution state, exception location and every stack frame before the context is released. */
	[[noreturn]] void ThrowAngelScriptExecutionFailure(
	    asIScriptContext* context,
	    std::string_view operation,
	    int status
	) {
		auto message = std::string{"AngelScript "} + std::string{operation} +
		    " failed with SDK status " + std::to_string(status) + ", context state " +
		    std::to_string(context->GetState());
		if (context->GetState() == asEXECUTION_EXCEPTION) {
			message += "\nexception: ";
			auto const* reason = context->GetExceptionString();
			message += reason ? reason : "<no exception text>";
			if (auto* function = context->GetExceptionFunction()) {
				message += "\nfunction: ";
				auto const* declaration = function->GetDeclaration(true, true, false);
				message += declaration ? declaration : "<unknown function>";
			}
			int column = 0;
			char const* source = nullptr;
			auto const line = context->GetExceptionLineNumber(&column, &source);
			message += "\nlocation: ";
			message += source ? source : "<unknown source>";
			message += ':' + std::to_string(line) + ':' + std::to_string(column);
		}
		message += "\ncall stack:";
		for (asUINT frame = 0; frame < context->GetCallstackSize(); ++frame) {
			message += "\n  ";
			if (auto* function = context->GetFunction(frame)) {
				auto const* declaration = function->GetDeclaration(true, true, false);
				message += declaration ? declaration : "<unknown function>";
			} else {
				message += "<unknown function>";
			}
			int column = 0;
			char const* source = nullptr;
			auto const line = context->GetLineNumber(frame, &column, &source);
			message += " at ";
			message += source ? source : "<unknown source>";
			message += ':' + std::to_string(line) + ':' + std::to_string(column);
		}
		throw std::runtime_error{message};
	}

} // namespace fyuu_engine::scripting
