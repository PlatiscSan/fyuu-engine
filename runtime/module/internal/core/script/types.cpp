module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <vector>

#include <string>

#include <string_view>
#endif

module fyuu_engine:script_types;
import :script_values;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	/** @brief A named source section borrowed only until compilation returns. */
	struct ScriptSource {
		std::string_view source_name; ///< Nonempty diagnostic name without null characters.
		std::string_view code;        ///< Source bytes; Lua accepts text chunks only.
	};

	/** @brief Associates an AngelScript export name with its reflected declaration. */
	struct AssetFunctionExport {
		std::string name;
		std::string declaration;
	};

	/** @brief Owns runtime definitions and AngelScript's export names. */
	struct AssetFunctionDefinitions {
		std::string source;
		std::vector<AssetFunctionExport> exports;
	};

	/** @brief Owns asset fields and the runtime functions returned by creation. */
	struct AssetScriptResult {
		Value fields;
		AssetFunctionDefinitions functions;
	};
} // namespace fyuu_engine
