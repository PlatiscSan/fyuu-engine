module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>

#include <vector>

#include <string>

#include <cstdint>
#include <type_traits>

#include <array>
#include <unordered_map>

#include <string_view>

#include <filesystem>

#include <span>

#include <format>
#endif

#include <lua.hpp>

module fyuu_engine:lua;
#if defined(__cpp_lib_modules)
import std;
#endif
import :configuration;
import :script_types;
import :script_values;
import :lua_values;
import :lua_tools;
import :asset_registry;

namespace {
	/** @brief Identifies the Lua asset result metatable in each state registry. */
	constexpr char s_asset_result_tag = 0;

	/** @brief Creates a distinct result retaining the fields and actual Lua function table. */
	int CreateLuaAssetResult(lua_State* state) {
		if (lua_gettop(state) != 2 || lua_isnil(state, 1) || !lua_istable(state, 2)) {
			return luaL_error(state, "fyuu.asset.Asset requires fields and a function table");
		}
		lua_newuserdatauv(state, 0, 2);
		lua_rawgetp(state, LUA_REGISTRYINDEX, &s_asset_result_tag);
		lua_setmetatable(state, 3);
		lua_pushvalue(state, 1);
		lua_setiuservalue(state, 3, 1);
		lua_pushvalue(state, 2);
		lua_setiuservalue(state, 3, 2);
		return 1;
	}

	/** @brief Exposes the result factory through require("fyuu.asset"). */
	int OpenLuaAssetModule(lua_State* state) {
		lua_newtable(state);
		lua_pushcfunction(state, CreateLuaAssetResult);
		lua_setfield(state, -2, "Asset");
		return 1;
	}

	/** @brief Identifies only a result created by the asset module. */
	bool IsLuaAssetResult(lua_State* state, int index) {
		if (lua_type(state, index) != LUA_TUSERDATA || !lua_getmetatable(state, index)) {
			return false;
		}
		lua_rawgetp(state, LUA_REGISTRYINDEX, &s_asset_result_tag);
		auto const matches = lua_rawequal(state, -2, -1) != 0;
		lua_pop(state, 2);
		return matches;
	}

	/** @brief Captures actual package strings without copying globals or module-cache entries. */
	int CaptureLuaPaths(lua_State* state) {
		lua_pushglobaltable(state);
		lua_pushliteral(state, "package");
		lua_rawget(state, -2);
		if (!lua_istable(state, -1)) {
			return luaL_error(state, "Lua prototype package is not a table");
		}
		auto const package = lua_gettop(state);
		lua_pushliteral(state, "path");
		lua_rawget(state, package);
		lua_pushliteral(state, "cpath");
		lua_rawget(state, package);
		if (lua_type(state, -2) != LUA_TSTRING || lua_type(state, -1) != LUA_TSTRING) {
			return luaL_error(
			    state,
			    "Lua prototype package.path and package.cpath must be strings"
			);
		}
		return 2;
	}

	/** @brief Snapshots the two bootstrap strings while restoring the caller's original stack. */
	std::array<std::string, 2> CopyLuaPaths(lua_State* prototype) {
		fyuu_engine::scripting::LuaStackScope stack{prototype};
		auto const status = fyuu_engine::scripting::RunProtectedLua(prototype, CaptureLuaPaths, nullptr, 2);
		if (status != LUA_OK) {
			fyuu_engine::scripting::ThrowLuaFailure(prototype, status, "Lua module search-path snapshot failed");
		}
		std::size_t module_size = 0, native_size = 0;
		auto const* module = lua_tolstring(prototype, -2, &module_size);
		auto const* native = lua_tolstring(prototype, -1, &native_size);
		return {std::string{module, module_size}, std::string{native, native_size}};
	}

	/** @brief Borrows compilation inputs and records parser status and the new registry reference. */
	struct LuaCompilation {
		std::string_view code;
		char const* chunk_name;
		std::string_view module_path;
		std::string_view native_path;
		int chunk = LUA_NOREF;
		int load_status = LUA_OK;
	};
	static_assert(std::is_trivially_destructible_v<LuaCompilation>);

	/** @brief Applies exact bootstrap paths, including empty strings, and compiles text without executing it. */
	int CompileLuaChunk(lua_State* state) {
		auto* request = static_cast<LuaCompilation*>(lua_touserdata(state, 1));
		lua_getglobal(state, LUA_LOADLIBNAME);
		lua_pushlstring(state, request->module_path.data(), request->module_path.size());
		lua_setfield(state, -2, "path");
		lua_pushlstring(state, request->native_path.data(), request->native_path.size());
		lua_setfield(state, -2, "cpath");
		lua_pop(state, 1);
		request->load_status = luaL_loadbufferx(
		    state,
		    request->code.empty() ? "" : request->code.data(),
		    request->code.size(),
		    request->chunk_name,
		    "t"
		);
		if (request->load_status != LUA_OK) {
			return lua_error(state);
		}
		request->chunk = luaL_ref(state, LUA_REGISTRYINDEX);
		return 0;
	}

	/** @brief Borrows arguments and selects either the compiled chunk or one exact global name. */
	struct LuaInvocation {
		int chunk;
		std::string_view function_name;
		std::span<fyuu_engine::Value const> arguments;
		int functions = LUA_NOREF;
	};
	static_assert(std::is_trivially_destructible_v<LuaInvocation>);

	/** @brief Pushes validated arguments and executes a function entirely inside the outer protected call.
	 * @note Slot 1 holds the private context. lua_call consumes the target and user arguments,
	 * leaving that context below all results; subtracting one preserves even trailing nil results.
	 */
	int InvokeLuaFunction(lua_State* state) {
		auto const* request = static_cast<LuaInvocation const*>(lua_touserdata(state, 1));
		luaL_checkstack(state, static_cast<int>(request->arguments.size()) + 4, "script arguments");
		if (request->function_name.empty()) {
			lua_rawgeti(state, LUA_REGISTRYINDEX, request->chunk);
		} else {
			if (request->functions == LUA_NOREF) {
				lua_pushglobaltable(state);
			} else {
				lua_rawgeti(state, LUA_REGISTRYINDEX, request->functions);
			}
			lua_pushlstring(state, request->function_name.data(), request->function_name.size());
			lua_rawget(state, -2);
			lua_remove(state, -2);
		}
		if (!lua_isfunction(state, -1)) {
			lua_pushliteral(state, "Lua call target is not a function: ");
			if (request->function_name.empty()) {
				lua_pushliteral(state, "compiled chunk");
			} else {
				lua_pushlstring(
				    state,
				    request->function_name.data(),
				    request->function_name.size()
				);
			}
			lua_concat(state, 2);
			return lua_error(state);
		}
		for (std::size_t index = 0; index < request->arguments.size(); ++index) {
			fyuu_engine::scripting::PushLuaValue(state, request->arguments[index]);
		}
		lua_call(state, static_cast<int>(request->arguments.size()), LUA_MULTRET);
		return lua_gettop(state) - 1;
	}

	/** @brief Restores call stacks on every exit and copies results only after Lua execution has completed. */
	std::vector<fyuu_engine::Value> InvokeLuaModule(
	    lua_State* state,
	    LuaInvocation& request,
	    fyuu_engine::AssetPackageData const* asset_package
	) {
		fyuu_engine::scripting::LuaStackScope stack{state};
		fyuu_engine::scripting::LuaToolExecutionScope execution{state, asset_package};
		auto const original_top = lua_gettop(state);
		auto const status = fyuu_engine::scripting::RunProtectedLua(state, InvokeLuaFunction, &request, LUA_MULTRET);
		if (status != LUA_OK) {
			fyuu_engine::scripting::ThrowLuaFailure(state, status, "Lua execution failed");
		}
		auto const result_top = lua_gettop(state);
		std::vector<fyuu_engine::Value> results;
		results.reserve(static_cast<std::size_t>(result_top - original_top));
		for (int index = original_top + 1; index <= result_top; ++index) {
			results.push_back(fyuu_engine::scripting::ReadLuaValue(state, index));
		}
		return results;
	}

	/** @brief Carries the initializer and resulting registry table through a protected callback. */
	struct LuaFunctionTable {
		int chunk;
		int functions = LUA_NOREF;
	};

	/** @brief Captures exactly one table of named callbacks returned by a runtime module. */
	int LoadLuaFunctionTable(lua_State* state) {
		auto* request = static_cast<LuaFunctionTable*>(lua_touserdata(state, 1));
		lua_rawgeti(state, LUA_REGISTRYINDEX, request->chunk);
		lua_call(state, 0, LUA_MULTRET);
		if (lua_gettop(state) != 2 || !lua_istable(state, 2)) {
			return luaL_error(state, "Lua runtime script must return one function table");
		}
		lua_pushnil(state);
		while (lua_next(state, 2)) {
			std::size_t length = 0u;
			if (lua_type(state, -2) != LUA_TSTRING || !lua_tolstring(state, -2, &length) ||
			    length == 0u || !lua_isfunction(state, -1)) {
				return luaL_error(state, "Lua runtime function table requires nonempty names and function values");
			}
			lua_pop(state, 1);
		}
		request->functions = luaL_ref(state, LUA_REGISTRYINDEX);
		luaL_unref(state, LUA_REGISTRYINDEX, request->chunk);
		return 0;
	}

	/** @brief Retains the position of a token in the source already accepted by Lua. */
	struct LuaToken {
		std::string_view text;
		std::size_t offset;
		int line;
	};

	/** @brief Skips a Lua long string or comment if the current bytes open one. */
	std::size_t LuaLongRegionEnd(std::string_view source, std::size_t start) {
		if (start >= source.size() || source[start] != '[') {
			return start;
		}
		auto open = start + 1u;
		while (open < source.size() && source[open] == '=') {
			++open;
		}
		if (open == source.size() || source[open] != '[') {
			return start;
		}
		std::string close(open - start + 1u, '=');
		close.front() = ']';
		close.back() = ']';
		auto const end = source.find(close, open + 1u);
		return end == source.npos ? source.size() : end + close.size();
	}

	/** @brief Scans source positions while keeping keywords inside comments and strings opaque. */
	std::vector<LuaToken> ScanLuaTokens(std::string_view source) {
		std::vector<LuaToken> tokens;
		int line = 1;
		auto const IsWord = [](char byte) {
			return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
			       (byte >= '0' && byte <= '9') || byte == '_';
		};
		for (std::size_t offset = 0; offset < source.size();) {
			auto const start = offset;
			auto const byte = source[offset];
			bool emit = true;
			if (source.substr(offset).starts_with("--")) {
				offset += 2u;
				auto const end = LuaLongRegionEnd(source, offset);
				offset = end != offset ? end : source.find_first_of("\r\n", offset);
				if (offset == source.npos) {
					offset = source.size();
				}
				emit = false;
			} else if (byte == '\'' || byte == '"') {
				++offset;
				while (offset < source.size()) {
					auto const current = source[offset++];
					if (current == byte) {
						break;
					}
					if (current == '\\' && offset < source.size()) {
						++offset;
					}
				}
			} else if (IsWord(byte)) {
				do {
					++offset;
				} while (offset < source.size() && IsWord(source[offset]));
			} else {
				auto const end = LuaLongRegionEnd(source, offset);
				offset = end != offset ? end : offset + 1u;
				if (byte == '\r' || byte == '\n') {
					if (offset < source.size() && ((byte == '\r' && source[offset] == '\n') ||
					    (byte == '\n' && source[offset] == '\r'))) {
						++offset;
					}
				}
				emit = byte != ' ' && byte != '\t' && byte != '\r' && byte != '\n' &&
				       byte != '\v' && byte != '\f';
			}
			if (emit) {
				tokens.push_back({source.substr(start, offset - start), start, line});
			}
			for (auto index = start; index < offset; ++index) {
				if (source[index] == '\r' || source[index] == '\n') {
					++line;
					if (index + 1u < offset && ((source[index] == '\r' && source[index + 1u] == '\n') ||
					    (source[index] == '\n' && source[index + 1u] == '\r'))) {
						++index;
					}
				}
			}
		}
		return tokens;
	}

	/** @brief Recovers one function's parameter list and body from its VM definition location. */
	std::string_view LuaFunctionBody(
	    std::string_view source,
	    std::span<LuaToken const> tokens,
	    lua_Debug const& definition,
	    std::string_view export_name
	) {
		std::string_view body;
		std::string_view named_body;
		std::size_t matches = 0u;
		std::size_t named_matches = 0u;
		for (std::size_t index = 0; index < tokens.size(); ++index) {
			if (tokens[index].text != "function" || tokens[index].line > definition.linedefined) {
				continue;
			}
			auto parameters = index + 1u;
			while (parameters < tokens.size() && tokens[parameters].text != "(") {
				++parameters;
			}
			if (parameters == tokens.size() || (tokens[index].line != definition.linedefined &&
			    tokens[parameters].line != definition.linedefined)) {
				continue;
			}
			if (parameters > index + 2u && tokens[parameters - 2u].text == ":") {
				continue;
			}
			int depth = 1;
			for (auto end = parameters + 1u; end < tokens.size() &&
			     tokens[end].line <= definition.lastlinedefined; ++end) {
				auto const word = tokens[end].text;
				if (word == "function" || word == "if" || word == "do" || word == "repeat") {
					++depth;
				} else if (word == "end" || word == "until") {
					--depth;
					if (depth == 0) {
						if (word == "end" && tokens[end].line == definition.lastlinedefined) {
							auto const start = tokens[parameters].offset;
							body = source.substr(start, tokens[end].offset + 3u - start);
							++matches;
							if (tokens[parameters - 1u].text == export_name ||
							    (index >= 2u && tokens[index - 1u].text == "=" &&
							     tokens[index - 2u].text == export_name)) {
								named_body = body;
								++named_matches;
							}
						}
						break;
					}
				}
			}
		}
		if (matches == 1u) {
			return body;
		}
		if (named_matches == 1u) {
			return named_body;
		}
		throw std::invalid_argument{"Cannot identify the source of Lua runtime function " + std::string{export_name}};
	}

	/** @brief Quotes arbitrary Lua string bytes as a text-only literal. */
	std::string LuaQuotedString(std::string_view text) {
		constexpr std::string_view hex{"0123456789abcdef"};
		std::string quoted{"\""};
		for (unsigned char byte : text) {
			quoted += "\\x";
			quoted.push_back(hex[byte >> 4u]);
			quoted.push_back(hex[byte & 15u]);
		}
		quoted.push_back('"');
		return quoted;
	}

	/** @brief Encodes a captured primitive without reusing creation code. */
	std::string LuaCaptureLiteral(lua_State* state) {
		switch (lua_type(state, -1)) {
			case LUA_TNIL: return "nil";
			case LUA_TBOOLEAN: return lua_toboolean(state, -1) != 0 ? "true" : "false";
			case LUA_TNUMBER: {
				if (lua_isinteger(state, -1)) {
					return std::format("0x{:x}", static_cast<std::uint64_t>(lua_tointeger(state, -1)));
				}
				auto literal = std::format("{:#.17g}", lua_tonumber(state, -1));
				if (literal.find_first_not_of("-+.0123456789eE") != literal.npos) {
					throw std::invalid_argument{"Lua runtime function captures a nonfinite number"};
				}
				return literal;
			}
			case LUA_TSTRING: {
				std::size_t size = 0u;
				auto const* value = lua_tolstring(state, -1, &size);
				return LuaQuotedString({value, size});
			}
			default:
				throw std::invalid_argument{"Lua runtime function captures must be primitive values"};
		}
	}

	/** @brief Compiles the actual returned functions back to portable text and preserves shared capture cells. */
	std::string ReadLuaAssetFunctions(
	    lua_State* state,
	    int table,
	    fyuu_engine::ScriptSource const& source
	) {
		fyuu_engine::scripting::LuaStackScope stack{state};
		if (!lua_istable(state, table)) {
			throw std::invalid_argument{"Lua asset functions must be a table"};
		}
		if (!lua_checkstack(state, 6)) {
			throw std::bad_alloc{};
		}
		if (lua_getmetatable(state, table)) {
			throw std::invalid_argument{"Lua asset function table must not have a metatable"};
		}
		auto const tokens = ScanLuaTokens(source.code);
		auto const source_name = std::string{"@"}.append(source.source_name);
		struct Capture {
			std::string key;
			int index;
		};
		std::unordered_map<void const*, Capture> captures;
		std::string entries{"{\n"};
		std::string joins;
		lua_pushnil(state);
		while (lua_next(state, table)) {
			if (lua_type(state, -2) != LUA_TSTRING || !lua_isfunction(state, -1) || lua_iscfunction(state, -1)) {
				throw std::invalid_argument{"Lua asset function table requires names and Lua functions"};
			}
			std::size_t length = 0u;
			auto const* bytes = lua_tolstring(state, -2, &length);
			if (length == 0u) {
				throw std::invalid_argument{"Lua asset function names must not be empty"};
			}
			std::string_view const name{bytes, length};
			auto const key = LuaQuotedString(name);
			int const function = lua_gettop(state);
			lua_Debug info{};
			lua_pushvalue(state, function);
			if (!lua_getinfo(state, ">S", &info) || !info.source ||
			    std::string_view{info.source, info.srclen} != source_name ||
			    info.linedefined <= 0) {
				throw std::invalid_argument{"Lua runtime functions must be defined in the asset script"};
			}
			auto const body = LuaFunctionBody(source.code, tokens, info, name);
			entries.append("[").append(key).append("] = (function()\n");
			for (int index = 1; auto const* variable = lua_getupvalue(state, function, index); ++index) {
				if (std::string_view{variable} == "_ENV") {
					lua_pushglobaltable(state);
					if (!lua_rawequal(state, -1, -2)) {
						throw std::invalid_argument{"Lua runtime functions require the standard script environment"};
					}
					lua_pop(state, 2);
					continue;
				}
				entries.append("local ").append(variable).append(" = ").append(LuaCaptureLiteral(state)).push_back('\n');
				auto const [owner, inserted] = captures.try_emplace(lua_upvalueid(state, function, index),
				    Capture{key, index});
				if (!inserted) {
					joins += std::format("debug.upvaluejoin(exports[{}], {}, exports[{}], {})\n",
					    key, index, owner->second.key, owner->second.index);
				}
				lua_pop(state, 1);
			}
			entries.append("return function").append(body).append("\nend)(),\n");
			lua_pop(state, 1);
		}
		if (entries.size() == 2u) {
			return {};
		}
		entries.push_back('}');
		if (joins.empty()) {
			return "return " + entries;
		}
		return "return (function(exports)\n" + joins + "return exports\nend)(" + entries + ")";
	}

	/** @brief Opens Lua libraries and applies pre-encoded UTF-8 templates within a protected call.
	 * @note The userdata borrows the factory's two UTF-8 buffers only until lua_pcall returns.
	 * Encoding is completed outside this callback so Lua errors cannot skip C++ string destruction.
	 */
	int InitializeLuaState(lua_State* state) {
		auto const& module_path = *static_cast<std::u8string const*>(lua_touserdata(state, 1));
		auto const& native_path = *static_cast<std::u8string const*>(lua_touserdata(state, 2));
		luaL_openlibs(state);
		fyuu_engine::scripting::RegisterLuaTools(state);
		lua_newtable(state);
		lua_pushliteral(state, "fyuu.asset.Asset");
		lua_setfield(state, -2, "__metatable");
		lua_rawsetp(state, LUA_REGISTRYINDEX, &s_asset_result_tag);
		luaL_getsubtable(state, LUA_REGISTRYINDEX, LUA_PRELOAD_TABLE);
		lua_pushcfunction(state, OpenLuaAssetModule);
		lua_setfield(state, -2, "fyuu.asset");
		lua_pop(state, 1);
		if (!module_path.empty() || !native_path.empty()) {
			lua_getglobal(state, LUA_LOADLIBNAME);
			if (!module_path.empty()) {
				/** @brief Lua accepts char bytes; this view preserves UTF-8 without another string copy. */
				lua_pushlstring(
				    state,
				    reinterpret_cast<char const*>(module_path.data()),
				    module_path.size()
				);
				lua_setfield(state, -2, "path");
			}
			if (!native_path.empty()) {
				lua_pushlstring(
				    state,
				    reinterpret_cast<char const*>(native_path.data()),
				    native_path.size()
				);
				lua_setfield(state, -2, "cpath");
			}
			lua_pop(state, 1);
		}
		return 0;
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Closes the opaque state allocated by Lua's required state-creation API. */
	struct LuaStateDeleter {
		void operator()(lua_State* state) const noexcept {
			lua_close(state);
		}
	};

	/** @brief Sole RAII owner of a third-party Lua state; no additional heap wrapper is allocated. */
	using LuaState = std::unique_ptr<lua_State, LuaStateDeleter>;

	/** @brief Owns one isolated Lua module and its compiled chunk; closing the state releases the registry. */
	struct LuaScriptModule {
		LuaState state;
		int chunk = LUA_NOREF;
		int functions = LUA_NOREF;
	};

	/** @brief Creates a Lua state with standard libraries and filesystem search templates.
	 * @param options Borrowed configuration; null or empty paths preserve Lua's path and cpath defaults.
	 * @return The exclusive state owner, with an empty Lua stack.
	 * @throws std::invalid_argument If a configured search path contains a null character.
	 * @throws std::bad_alloc If Lua cannot allocate its state or libraries.
	 * @throws std::runtime_error If standard library initialization fails.
	 */
	LuaState CreateLuaState(ScriptOptions const* options) {
		if (options) {
			auto const& module_path = options->lua_module_search_path.native();
			auto const& native_path = options->lua_native_module_search_path.native();
			if (module_path.find(fs::path::value_type{}) != module_path.npos) {
				throw std::invalid_argument{"Lua module search path contains a null character"};
			}
			if (native_path.find(fs::path::value_type{}) != native_path.npos) {
				throw std::invalid_argument{
				    "Lua native module search path contains a null character"
				};
			}
		}
		std::u8string module_path =
		    options ? options->lua_module_search_path.u8string() : std::u8string{};
		std::u8string native_path =
		    options ? options->lua_native_module_search_path.u8string() : std::u8string{};
		LuaState state{luaL_newstate()};
		if (!state) {
			throw std::bad_alloc{};
		}
		lua_pushcfunction(state.get(), InitializeLuaState);
		lua_pushlightuserdata(state.get(), &module_path);
		lua_pushlightuserdata(state.get(), &native_path);
		auto const status = lua_pcall(state.get(), 2, 0, 0);
		if (status == LUA_ERRMEM) {
			throw std::bad_alloc{};
		}
		if (status != LUA_OK) {
			std::size_t length = 0;
			auto const* message = lua_type(state.get(), -1) == LUA_TSTRING ?
			    lua_tolstring(state.get(), -1, &length) :
			    nullptr;
			throw std::runtime_error{
			    message ? std::string{"Lua initialization failed: "}.append(message, length) :
			              "Lua initialization failed with a non-string error"
			};
		}
		return state;
	}

	/** @brief Compiles exactly one Lua text source in an independent state without running its chunk.
	 * @param prototype Borrowed initialized Runtime state; the caller holds its Runtime Lua lock.
	 * @param module_name Nonempty diagnostic name without embedded zero bytes.
	 * @param sources One borrowed text source with a nonempty diagnostic name and no zero bytes in that name.
	 * @return The exclusive state owner and compiled registry reference.
	 * @throws std::invalid_argument If the prototype, source count, or diagnostic names are invalid.
	 * @throws std::bad_alloc If Lua or C++ allocation fails.
	 * @throws std::runtime_error If bootstrap copying or text compilation fails, with Lua diagnostics.
	 */
	LuaScriptModule CompileLuaScript(
	    lua_State* prototype,
	    std::string_view module_name,
	    std::span<ScriptSource const> sources
	) {
		if (!prototype) {
			throw std::invalid_argument{"Lua prototype state is null"};
		}
		if (sources.size() != 1) {
			throw std::invalid_argument{"Lua modules require exactly one text source"};
		}
		if (module_name.empty() || module_name.find('\0') != module_name.npos) {
			throw std::invalid_argument{
			    "Lua module name must be nonempty and contain no zero bytes"
			};
		}
		auto const source_name = sources[0].source_name;
		if (source_name.empty() || source_name.find('\0') != source_name.npos) {
			throw std::invalid_argument{
			    "Lua source name must be nonempty and contain no zero bytes"
			};
		}
		auto paths = CopyLuaPaths(prototype);
		std::string chunk_name{"@"};
		chunk_name.append(source_name);
		LuaScriptModule module{CreateLuaState(nullptr)};
		LuaStackScope stack{module.state.get()};
		LuaCompilation request{sources[0].code, chunk_name.c_str(), paths[0], paths[1]};
		auto const status = RunProtectedLua(module.state.get(), CompileLuaChunk, &request, 0);
		if (request.load_status == LUA_ERRMEM) {
			throw std::bad_alloc{};
		}
		if (status != LUA_OK) {
			ThrowLuaFailure(
			    module.state.get(),
			    status,
			    std::string{"Lua compilation failed for module '"}.append(module_name).append("'")
			);
		}
		module.chunk = request.chunk;
		return module;
	}

	/** @brief Executes the stored chunk again and preserves every return position, including nil.
	 * @note The caller serializes all access to this module. Input tables and arrays share a 128-level limit.
	 * Arrays use consecutive 1-based keys and reject nil elements; result tables always use table entries.
	 * @throws std::logic_error If the module has no compiled state or chunk.
	 * @throws std::invalid_argument If a value is unsupported, cyclic, nonfinite, or contains duplicate/nil fields.
	 * @throws std::length_error If argument counts, container sizes, or nesting exceed the supported bounds.
	 * @throws std::bad_alloc If Lua or C++ allocation fails.
	 * @throws std::runtime_error If the chunk fails, retaining source diagnostics and a Lua traceback.
	 */
	std::vector<Value> ExecuteLuaScript(
	    LuaScriptModule& module,
	    std::span<Value const> arguments,
	    AssetPackageData const* asset_package = nullptr
	) {
		if (!module.state || module.chunk < 0) {
			throw std::logic_error{"Lua module has no compiled chunk"};
		}
		ValidateLuaArguments(arguments);
		LuaInvocation request{module.chunk, {}, arguments};
		return InvokeLuaModule(module.state.get(), request, asset_package);
	}

	/** @brief Runs creation once and reads either fields or a typed Lua asset result. */
	AssetScriptResult ExecuteLuaAsset(
	    LuaScriptModule& module,
	    ScriptSource const& source,
	    std::span<Value const> arguments,
	    AssetPackageData const* package
	) {
		ValidateLuaArguments(arguments);
		auto* state = module.state.get();
		LuaStackScope stack{state};
		LuaToolExecutionScope execution{state, package};
		auto const original_top = lua_gettop(state);
		LuaInvocation request{module.chunk, {}, arguments};
		auto const status = RunProtectedLua(state, InvokeLuaFunction, &request, LUA_MULTRET);
		if (status != LUA_OK) {
			ThrowLuaFailure(state, status, "Lua asset creation failed");
		}
		auto const result = original_top + 1;
		if (lua_gettop(state) != result) {
			throw std::invalid_argument{"Lua asset script must return one value or fyuu.asset.Asset"};
		}
		if (!lua_checkstack(state, 4)) {
			throw std::bad_alloc{};
		}
		if (!IsLuaAssetResult(state, result)) {
			return {.fields = ReadLuaValue(state, result), .functions = {}};
		}
		lua_getiuservalue(state, result, 1);
		lua_getiuservalue(state, result, 2);
		return {
		    .fields = ReadLuaValue(state, result + 1),
		    .functions = {.source = ReadLuaAssetFunctions(state, result + 2, source)}
		};
	}

	/** @brief Initializes a separately compiled runtime module and stores its exported callbacks. */
	void BindLuaRuntimeFunctions(LuaScriptModule& module, AssetPackageData const* asset_package) {
		if (!module.state || module.chunk < 0) {
			throw std::logic_error{"Lua runtime function table is unavailable"};
		}
		auto* state = module.state.get();
		LuaStackScope stack{state};
		LuaToolExecutionScope execution{state, asset_package};
		LuaFunctionTable request{module.chunk};
		auto const status = RunProtectedLua(state, LoadLuaFunctionTable, &request, 0);
		module.chunk = LUA_NOREF;
		if (status != LUA_OK) {
			ThrowLuaFailure(state, status, "Lua runtime function initialization failed");
		}
		module.functions = request.functions;
	}

	/** @brief Calls one exact name in the runtime function table or the module's global table.
	 * @note The caller serializes module access; names are binary keys and dots are not interpreted.
	 * ExecuteLuaScript must first run any chunk statements that define the requested function.
	 * @throws std::logic_error If the module has no compiled state or chunk.
	 * @throws std::invalid_argument If the name is empty or arguments/results violate the ordinary-value contract.
	 * @throws std::length_error If argument counts, container sizes, or nesting exceed the supported bounds.
	 * @throws std::bad_alloc If Lua or C++ allocation fails.
	 * @throws std::runtime_error If the global is not a function or its call fails, with Lua diagnostics.
	 */
	std::vector<Value> InvokeLuaScript(
	    LuaScriptModule& module,
	    std::string_view function_name,
	    std::span<Value const> arguments,
	    AssetPackageData const* asset_package = nullptr
	) {
		if (!module.state || (module.chunk < 0 && module.functions < 0)) {
			throw std::logic_error{"Lua module has no callable code"};
		}
		if (function_name.empty()) {
			throw std::invalid_argument{"Lua function name must not be empty"};
		}
		ValidateLuaArguments(arguments);
		LuaInvocation request{module.chunk, function_name, arguments, module.functions};
		return InvokeLuaModule(module.state.get(), request, asset_package);
	}
} // namespace fyuu_engine::scripting
