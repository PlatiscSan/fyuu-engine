module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>

#include <vector>

#include <algorithm>

#include <string>

#include <fstream>
#include <ios>

#include <type_traits>

#include <array>

#include <mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <span>
#endif

module fyuu_engine:script_runtime;
#if defined(__cpp_lib_modules)
import std;
#endif
import :configuration;
import :runtime_impl;
import :script_types;
import :script_values;
import :lua;
import :angelscript;
import :asset_registry;

namespace fyuu_engine::scripting {
	/** @brief Owns compiled code directly in its selected backend representation.
	 * @note This is internal execution state, not a public script object. Its Runtime must outlive it.
	 * Serialize access and destruction on the same value. Initialize AngelScript import providers
	 * before invoking importers, and destroy the importers before their providers.
	 */
	using CompiledScript = std::variant<LuaScriptModule, AngelScriptModuleData>;

	/** @brief Compiles borrowed sections with one selected, initialized Runtime backend.
	 * @param runtime Borrows the selected backend owners and compiler mutexes until the compiled script is destroyed.
	 * @param module_name Nonempty identity without null bytes; live AngelScript module names must be unique.
	 * @param sources One Lua text source, or one or more named AngelScript sections.
	 * @param language Exactly one enabled language, not an initialization bitmask.
	 * @throws std::invalid_argument If the Runtime, language or source inputs are invalid.
	 * @throws std::logic_error If the requested backend is disabled.
	 * @throws std::runtime_error If compilation fails, preserving source diagnostics.
	 * @note Compilation does not execute the chunk or initialize AngelScript globals.
	 */
	CompiledScript CompileScript(
	    RuntimeImplementation* runtime,
	    std::string_view module_name,
	    std::span<ScriptSource const> sources,
	    ScriptLanguage language
	) {
		if (!runtime) {
			throw std::invalid_argument{"Script compilation requires a Runtime"};
		}
		switch (language) {
			case ScriptLanguage::Lua: {
				if (!runtime->lua) {
					throw std::logic_error{"The Lua backend is disabled for this Runtime"};
				}
				std::lock_guard lock{runtime->lua_mutex};
				return CompileLuaScript(runtime->lua.get(), module_name, sources);
			}
			case ScriptLanguage::AngelScript: {
				if (!runtime->angelscript) {
					throw std::logic_error{"The AngelScript backend is disabled for this Runtime"};
				}
				return CompileAngelScript(
				    runtime->angelscript.get(),
				    &runtime->angelscript_mutex,
				    module_name,
				    sources
				);
			}
			default:
				throw std::invalid_argument{
				    "Script compilation requires exactly one supported language"
				};
		}
	}

	/** @brief Reads a source file through its native path and compiles it without executing it.
	 * @throws std::invalid_argument If the path is empty or contains a null character.
	 * @throws std::runtime_error If reading or compilation fails, with the UTF-8 source path.
	 */
	CompiledScript LoadScript(
	    RuntimeImplementation* runtime,
	    std::string_view module_name,
	    fs::path const& file_path,
	    ScriptLanguage language
	) {
		if (file_path.empty() ||
		    file_path.native().find(fs::path::value_type{}) != fs::path::string_type::npos) {
			throw std::invalid_argument{
			    "Script file path must be nonempty and contain no null characters"
			};
		}
		auto const path_utf8 = file_path.generic_u8string();
		std::string const source_name{
		    reinterpret_cast<char const*>(path_utf8.data()),
		    path_utf8.size()
		};
		std::ifstream input{file_path, std::ios::binary};
		if (!input) {
			throw std::runtime_error{"Cannot open script file: " + source_name};
		}
		std::string code;
		std::array<char, 4096u> buffer;
		while (
		    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size())) ||
		    input.gcount() != 0
		) {
			code.append(buffer.data(), static_cast<std::size_t>(input.gcount()));
		}
		if (input.bad() || !input.eof()) {
			throw std::runtime_error{"Cannot read script file: " + source_name};
		}
		std::array const sources{ScriptSource{source_name, code}};
		return CompileScript(runtime, module_name, sources, language);
	}

	/** @brief Runs a Lua chunk with varargs or the AngelScript entry with matching arguments.
	 * @return All owned Lua results, or one owned AngelScript result.
	 * @note Repeated calls rerun the entry in its existing globals. The caller serializes this script's use.
	 */
	std::vector<Value> ExecuteScript(
	    CompiledScript& script,
	    std::span<Value const> arguments = {},
	    AssetPackageData const* asset_package = nullptr
	) {
		return std::visit(
		    [arguments, asset_package](auto& backend) -> std::vector<Value> {
			    using Backend = std::remove_cvref_t<decltype(backend)>;
			    if constexpr (std::is_same_v<Backend, LuaScriptModule>) {
				    return ExecuteLuaScript(backend, arguments, asset_package);
			    } else {
				    return InvokeAngelScript(backend, std::nullopt, arguments, asset_package);
			    }
		    },
		    script
		);
	}

	/** @brief Reads the fields and actual function exports returned by the creation entry. */
	AssetScriptResult ExecuteAssetScript(
	    CompiledScript& script,
	    ScriptSource const& source,
	    std::span<Value const> arguments,
	    AssetPackageData const* package
	) {
		return std::visit(
		    [&](auto& backend) -> AssetScriptResult {
			    using Backend = std::remove_cvref_t<decltype(backend)>;
			    if constexpr (std::is_same_v<Backend, LuaScriptModule>) {
				    return ExecuteLuaAsset(backend, source, arguments, package);
			    } else {
				    return ExecuteAngelScriptAsset(backend, source, arguments, package);
			    }
		    },
		    script
		);
	}

	/** @brief Invokes a Lua global function name or an AngelScript full function declaration.
	 * @return All owned Lua results, or zero/one independently owned AngelScript value.
	 * @note Lua global functions are available after their defining chunk statements run;
	 * dotted paths and expressions are not evaluated. AngelScript binds imports and initializes
	 * globals before its first invocation. Calls are synchronous and externally serialized per script.
	 */
	std::vector<Value> InvokeScript(
	    CompiledScript& script,
	    std::string_view function,
	    std::span<Value const> arguments = {},
	    AssetPackageData const* asset_package = nullptr
	) {
		return std::visit(
		    [function, arguments, asset_package](auto& backend) -> std::vector<Value> {
			    using Backend = std::remove_cvref_t<decltype(backend)>;
			    if constexpr (std::is_same_v<Backend, LuaScriptModule>) {
				    return InvokeLuaScript(backend, function, arguments, asset_package);
			    } else {
				    return InvokeAngelScript(backend, function, arguments, asset_package);
			    }
		    },
		    script
		);
	}

	/** @brief Owns the packaged runtime source and the callable functions compiled from it. */
	struct RuntimeFunctions {
		AssetFunctionDefinitions definitions;
		CompiledScript code;

		/** @brief Reports the language used to rebuild this function table. */
		ScriptLanguage Language() const noexcept {
			return std::holds_alternative<LuaScriptModule>(code) ?
			    ScriptLanguage::Lua : ScriptLanguage::AngelScript;
		}

		/** @brief Initializes the runtime table on first use and calls the selected function. */
		std::vector<Value> Invoke(
		    std::string_view function,
		    std::span<Value const> arguments,
		    AssetPackageData const* package
		) {
			if (function.empty()) {
				throw std::invalid_argument{"Asset runtime function name must not be empty"};
			}
			if (auto* lua = std::get_if<LuaScriptModule>(&code)) {
				if (lua->functions < 0) {
					BindLuaRuntimeFunctions(*lua, package);
				}
				return InvokeLuaScript(*lua, function, arguments, package);
			}
			auto const found = std::ranges::lower_bound(
			    definitions.exports, function, {}, &AssetFunctionExport::name
			);
			if (found == definitions.exports.end() || found->name != function) {
				throw std::out_of_range{"Unknown AngelScript asset function: " + std::string{function}};
			}
			return InvokeAngelScript(std::get<AngelScriptModuleData>(code), found->declaration, arguments, package);
		}
	};
} // namespace fyuu_engine::scripting
