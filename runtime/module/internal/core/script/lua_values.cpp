module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <string>

#include <cmath>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>
#include <unordered_set>

#include <variant>

#include <string_view>

#include <span>
#endif

#include <lua.hpp>

module fyuu_engine:lua_values;
#if defined(__cpp_lib_modules)
import std;
#endif
import :script_values;

namespace fyuu_engine::scripting {
	/** @brief Bounds nested input containers and result tables on either side of a module call. */
	constexpr std::size_t s_max_lua_value_depth = 128;
	static_assert(
	    std::numeric_limits<lua_Integer>::is_signed &&
	    std::numeric_limits<lua_Integer>::digits == std::numeric_limits<std::int64_t>::digits
	);
	static_assert(std::is_same_v<lua_Number, double>);

	/** @brief Restores only bridge-owned stack slots, which are never marked with lua_toclose. */
	class LuaStackScope {
		lua_State* m_state;
		int m_top;

	public:
		explicit LuaStackScope(lua_State* state) noexcept :
		    m_state{state}, m_top{lua_gettop(state)} {
		}
		LuaStackScope(LuaStackScope const&) = delete;
		LuaStackScope& operator=(LuaStackScope const&) = delete;
		~LuaStackScope() noexcept {
			lua_settop(m_state, m_top);
		}
	};

	/** @brief Preserves a string error, including embedded zero bytes, and appends a protected traceback.
	 * @note All locals are trivial; Lua allocation failures may leave this callback by longjmp.
	 */
	int TraceLuaError(lua_State* state) {
		if (lua_type(state, 1) == LUA_TSTRING) {
			lua_pushvalue(state, 1);
		} else {
			lua_pushfstring(state, "Lua error object of type %s", luaL_typename(state, 1));
		}
		lua_pushliteral(state, "\n");
		luaL_traceback(state, state, nullptr, 1);
		lua_concat(state, 3);
		return 1;
	}

	/** @brief Protects callback allocation and execution while retaining its results or error on the stack.
	 * @param context Borrows call-scoped data until the protected callback returns.
	 * @note The zero-upvalue functions and light userdata used for setup do not allocate Lua objects.
	 * Removing the handler leaves exactly the callback results, or one error, above the original stack top.
	 */
	int RunProtectedLua(lua_State* state, lua_CFunction Callback, void* context, int results) {
		if (!lua_checkstack(state, 3)) {
			throw std::bad_alloc{};
		}
		lua_pushcfunction(state, TraceLuaError);
		auto const handler = lua_gettop(state);
		lua_pushcfunction(state, Callback);
		lua_pushlightuserdata(state, context);
		auto const status = lua_pcall(state, 1, results, handler);
		lua_remove(state, handler);
		return status;
	}

	/** @brief Translates a completed Lua failure without converting numbers or invoking error metamethods. */
	[[noreturn]] void ThrowLuaFailure(lua_State* state, int status, std::string_view operation) {
		if (status == LUA_ERRMEM) {
			throw std::bad_alloc{};
		}
		std::string message{operation};
		message.append(": ");
		if (lua_type(state, -1) == LUA_TSTRING) {
			std::size_t size = 0;
			auto const* bytes = lua_tolstring(state, -1, &size);
			message.append(bytes, size);
		} else {
			message.append("Lua failed with a non-string error object");
		}
		throw std::runtime_error{message};
	}

	/** @brief Rejects ambiguous or unrepresentable C++ data before any Lua allocation can occur. */
	void ValidateLuaValue(fyuu_engine::Value const& value, std::size_t depth) {
		if (value.GetType() == fyuu_engine::Value::Type::Invalid) {
			throw std::invalid_argument{"Script value has no active alternative"};
		}
		if (auto const* number = value.GetIf<double>()) {
			if (!std::isfinite(*number)) {
				throw std::invalid_argument{"Script numbers must be finite"};
			}
		}
		if (auto const* table =
		        value.GetIf<std::vector<fyuu_engine::ScriptTableEntry>>()) {
			if (depth >= s_max_lua_value_depth) {
				throw std::length_error{"Script table nesting exceeds 128 levels"};
			}
			if (table->size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
				throw std::length_error{"Script table exceeds Lua's entry-count range"};
			}
			std::unordered_set<std::int64_t> integer_keys;
			std::unordered_set<std::string_view> string_keys;
			for (auto const& entry : *table) {
				if (entry.value.GetType() == fyuu_engine::Value::Type::Null) {
					throw std::invalid_argument{"Script table fields must not contain nil"};
				}
				if (auto const* integer = std::get_if<std::int64_t>(&entry.key)) {
					if (!integer_keys.insert(*integer).second) {
						throw std::invalid_argument{
						    "Script table contains a duplicate integer key"
						};
					}
				} else if (auto const* text = std::get_if<std::string>(&entry.key)) {
					if (!string_keys.insert(*text).second) {
						throw std::invalid_argument{"Script table contains a duplicate string key"};
					}
				} else {
					throw std::invalid_argument{"Script table key has no active alternative"};
				}
				ValidateLuaValue(entry.value, depth + 1);
			}
		} else if (auto const* array =
		               value.GetIf<std::vector<fyuu_engine::Value>>()) {
			if (depth >= s_max_lua_value_depth) {
				throw std::length_error{"Script array nesting exceeds 128 levels"};
			}
			if (array->size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
				throw std::length_error{"Script array exceeds Lua's entry-count range"};
			}
			for (auto const& element : *array) {
				if (element.GetType() == fyuu_engine::Value::Type::Null) {
					throw std::invalid_argument{"Script array elements must not contain nil"};
				}
				ValidateLuaValue(element, depth + 1);
			}
		}
	}

	/** @brief Validates argument count and every input tree without retaining argument copies. */
	void ValidateLuaArguments(std::span<fyuu_engine::Value const> arguments) {
		if (arguments.size() > static_cast<std::size_t>(std::numeric_limits<int>::max() - 4)) {
			throw std::length_error{"Too many Lua arguments"};
		}
		for (auto const& argument : arguments) {
			ValidateLuaValue(argument, 0);
		}
	}

	/** @brief Copies an already validated input tree using only trivial locals in the protected callback.
	 * @note No C++ allocation, owning temporary, or throwing variant access occurs on this path.
	 */
	void PushLuaValue(lua_State* state, fyuu_engine::Value const& value) {
		luaL_checkstack(state, 3, "script value nesting");
		using Type = fyuu_engine::Value::Type;
		switch (value.GetType()) {
			case Type::Null:
				lua_pushnil(state);
				break;
			case Type::Boolean:
				lua_pushboolean(state, *value.GetIf<bool>());
				break;
			case Type::Integer:
				lua_pushinteger(state, *value.GetIf<std::int64_t>());
				break;
			case Type::Number:
				lua_pushnumber(state, *value.GetIf<double>());
				break;
			case Type::String: {
				auto const* text = value.GetIf<std::string>();
				lua_pushlstring(state, text->data(), text->size());
				break;
			}
			case Type::Table: {
				auto const* table =
				    value.GetIf<std::vector<fyuu_engine::ScriptTableEntry>>();
				lua_createtable(state, 0, static_cast<int>(table->size()));
				auto const target = lua_gettop(state);
				for (std::size_t index = 0; index < table->size(); ++index) {
					auto const& entry = (*table)[index];
					if (auto const* integer = std::get_if<std::int64_t>(&entry.key)) {
						lua_pushinteger(state, *integer);
					} else {
						auto const* text = std::get_if<std::string>(&entry.key);
						lua_pushlstring(state, text->data(), text->size());
					}
					PushLuaValue(state, entry.value);
					lua_rawset(state, target);
				}
				break;
			}
			case Type::Array: {
				auto const* array = value.GetIf<std::vector<fyuu_engine::Value>>();
				lua_createtable(state, static_cast<int>(array->size()), 0);
				auto const target = lua_gettop(state);
				for (std::size_t index = 0; index < array->size(); ++index) {
					PushLuaValue(state, (*array)[index]);
					lua_rawseti(state, target, static_cast<lua_Integer>(index) + 1);
				}
				break;
			}
			default:
				luaL_error(state, "Invalid script value alternative");
				break;
		}
	}

	/** @brief Reads a result without allocating Lua objects or executing Lua code.
	 * @note The caller reserves the full depth's stack space first. Raw iteration keeps keys
	 * unchanged, the module is externally synchronized, and no metamethods or Lua allocations
	 * can invalidate lua_next's key. C++ allocations unwind normally outside lua_pcall.
	 */
	fyuu_engine::Value ReadLuaValueTree(
	    lua_State* state,
	    int index,
	    std::span<void const*> ancestors,
	    std::size_t depth
	) {
		auto const absolute = lua_absindex(state, index);
		switch (lua_type(state, absolute)) {
			case LUA_TNIL:
				return {};
			case LUA_TBOOLEAN:
				return {lua_toboolean(state, absolute) != 0};
			case LUA_TNUMBER:
				if (lua_isinteger(state, absolute)) {
					return {static_cast<std::int64_t>(lua_tointeger(state, absolute))};
				} else {
					auto const number = lua_tonumber(state, absolute);
					if (!std::isfinite(number)) {
						throw std::invalid_argument{"Lua result numbers must be finite"};
					}
					return {number};
				}
			case LUA_TSTRING: {
				std::size_t size = 0;
				auto const* bytes = lua_tolstring(state, absolute, &size);
				return {std::string{bytes, size}};
			}
			case LUA_TTABLE: {
				if (depth >= s_max_lua_value_depth) {
					throw std::length_error{"Lua result table nesting exceeds 128 levels"};
				}
				if (lua_getmetatable(state, absolute)) {
					lua_pop(state, 1);
					throw std::invalid_argument{"Lua result tables must not have metatables"};
				}
				auto const* identity = lua_topointer(state, absolute);
				for (std::size_t ancestor = 0; ancestor < depth; ++ancestor) {
					if (ancestors[ancestor] == identity) {
						throw std::invalid_argument{"Lua result table contains a cycle"};
					}
				}
				ancestors[depth] = identity;
				std::vector<fyuu_engine::ScriptTableEntry> entries;
				lua_pushnil(state);
				while (lua_next(state, absolute) != 0) {
					std::variant<std::int64_t, std::string> key;
					if (lua_type(state, -2) == LUA_TSTRING) {
						std::size_t size = 0;
						auto const* bytes = lua_tolstring(state, -2, &size);
						key = std::string{bytes, size};
					} else if (lua_isinteger(state, -2)) {
						key = static_cast<std::int64_t>(lua_tointeger(state, -2));
					} else {
						throw std::invalid_argument{
						    "Lua result table keys must be integers or strings"
						};
					}
					auto value = ReadLuaValueTree(state, -1, ancestors, depth + 1);
					entries.push_back({std::move(key), std::move(value)});
					lua_pop(state, 1);
				}
				return {std::move(entries)};
			}
			default:
				throw std::invalid_argument{"Lua results must contain only ordinary script values"};
		}
	}


	/** @brief Copies one ordinary value while restoring raw iteration slots on every exit. */
	Value ReadLuaValue(lua_State* state, int index) {
		LuaStackScope stack{state};
		if (!lua_checkstack(state, static_cast<int>(s_max_lua_value_depth * 2 + 4))) {
			throw std::bad_alloc{};
		}
		std::array<void const*, s_max_lua_value_depth> ancestors{};
		return ReadLuaValueTree(state, index, ancestors, 0);
	}
} // namespace fyuu_engine::scripting
