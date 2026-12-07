module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <functional>

#include <string>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>

#include <variant>

#include <string_view>

#include <span>
#endif

#include <lua.hpp>

module fyuu_engine:lua_tools;
#if defined(__cpp_lib_modules)
import std;
#endif
import :script_values;
import :lua_values;
import :asset_registry;
import :script_image;
import :script_animation;
import :script_model;
import :script_shader;

namespace fyuu_engine::scripting {
	class LuaToolExecutionScope;
}

namespace {
	thread_local fyuu_engine::scripting::LuaToolExecutionScope* s_current_lua_execution = nullptr;

	/** @brief Identifies a VM across its main thread and synchronously resumed coroutines. */
	lua_State* LuaMainThread(lua_State* state) {
		if (!lua_checkstack(state, 1)) {
			throw std::bad_alloc{};
		}
		lua_rawgeti(state, LUA_REGISTRYINDEX, LUA_RIDX_MAINTHREAD);
		auto* main_thread = lua_tothread(state, -1);
		lua_pop(state, 1);
		return main_thread;
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Borrows one resource domain only until the synchronous invocation and its callbacks finish. */
	class LuaToolExecutionScope {
		lua_State* m_main_thread;
		AssetPackageData const* m_asset_package;
		LuaToolExecutionScope* m_previous;

	public:
		LuaToolExecutionScope(lua_State* state, AssetPackageData const* asset_package) :
		    m_main_thread{LuaMainThread(state)}, m_asset_package{asset_package},
		    m_previous{std::exchange(s_current_lua_execution, this)} {
		}
		LuaToolExecutionScope(LuaToolExecutionScope const&) = delete;
		LuaToolExecutionScope& operator=(LuaToolExecutionScope const&) = delete;
		~LuaToolExecutionScope() noexcept {
			s_current_lua_execution = m_previous;
		}

		/** @brief Reads within this invocation, rejecting a callback from any other VM. */
		std::string ReadSource(
		    lua_State* state,
		    std::string_view path
		) const {
			if (LuaMainThread(state) != m_main_thread) {
				throw std::logic_error{"Source reads require this VM's active invocation"};
			}
			try {
				if (!m_asset_package) {
					throw std::logic_error{"Source reads require this invocation's asset package"};
				}
				return m_asset_package->ReadSource(path);
			} catch (std::exception const& error) {
				if (path.find('\0') != path.npos) {
					throw;
				}
				throw std::runtime_error{
				    "relative file '" + std::string{path} + "': " + error.what()
				};
			}
		}
	};
} // namespace fyuu_engine::scripting

namespace {
	/** @brief Retains one owned result and selects the language-specific return positions. */
	struct LuaToolResult {
		fyuu_engine::Value value;
		std::span<std::string_view const> fields;
	};

	enum class LuaTool {
		ReadSource,
		DecodeImage,
		ResizeImage,
		PrepareSkeleton,
		PrepareClip,
		PrepareSkinning,
		DecodeModel,
		PrepareShader
	};

	/** @brief Associates each native entry with its require module and exact arity. */
	struct LuaToolBinding {
		char const* module;
		char const* name;
		char const* diagnostic;
		LuaTool operation;
		int minimum_arguments;
		int maximum_arguments;
	};
	constexpr std::array s_tools{
	    LuaToolBinding{"source", "Read", "fyuu.source.Read", LuaTool::ReadSource, 1, 1},
	    LuaToolBinding{"image", "Decode", "fyuu.image.Decode", LuaTool::DecodeImage, 1, 1},
	    LuaToolBinding{"image", "Resize", "fyuu.image.Resize", LuaTool::ResizeImage, 6, 6},
	    LuaToolBinding{
	        "animation",
	        "PrepareSkeleton",
	        "fyuu.animation.PrepareSkeleton",
	        LuaTool::PrepareSkeleton,
	        1,
	        1
	    },
	    LuaToolBinding{
	        "animation",
	        "PrepareClip",
	        "fyuu.animation.PrepareClip",
	        LuaTool::PrepareClip,
	        2,
	        2
	    },
	    LuaToolBinding{
	        "animation",
	        "PrepareSkinning",
	        "fyuu.animation.PrepareSkinning",
	        LuaTool::PrepareSkinning,
	        2,
	        2
	    },
	    LuaToolBinding{"model", "Decode", "fyuu.model.Decode", LuaTool::DecodeModel, 3, 3},
	    LuaToolBinding{"shader", "Prepare", "fyuu.shader.Prepare", LuaTool::PrepareShader, 2, 3}
	};
	constexpr std::array<std::string_view, 3> s_image_fields{"pixels", "width", "height"};
	constexpr std::array<std::string_view, 2> s_skinning_fields{"joint_indices", "joint_weights"};
	constexpr std::array<std::string_view, 3> s_transform_fields{"position", "rotation", "scale"};

	/** @brief Borrows exact binary string bytes without number-to-string coercion. */
	std::string_view StringArgument(lua_State* state, int index) {
		if (lua_type(state, index) != LUA_TSTRING) {
			throw std::invalid_argument{"A required argument must be a string"};
		}
		std::size_t size = 0;
		auto const* bytes = lua_tolstring(state, index, &size);
		return {bytes, size};
	}

	/** @brief Requires the Lua integer subtype instead of truncating a floating-point value. */
	std::int64_t IntegerArgument(lua_State* state, int index) {
		if (!lua_isinteger(state, index)) {
			throw std::invalid_argument{"A required argument must be an integer"};
		}
		return lua_tointeger(state, index);
	}

	/** @brief Accepts finite Lua numbers without converting strings or booleans. */
	double NumberArgument(lua_State* state, int index) {
		if (lua_type(state, index) != LUA_TNUMBER || !std::isfinite(lua_tonumber(state, index))) {
			throw std::invalid_argument{"A required argument must be a finite number"};
		}
		return lua_tonumber(state, index);
	}

	/** @brief Finds a string field without altering ordinary dictionaries or metadata. */
	fyuu_engine::Value* FindField(fyuu_engine::Value& value, std::string_view name) {
		if (auto* entries = value.GetIf<std::vector<fyuu_engine::ScriptTableEntry>>()) {
			for (auto& entry : *entries) {
				if (auto const* key = std::get_if<std::string>(&entry.key); key && *key == name) {
					return &entry.value;
				}
			}
		}
		return nullptr;
	}

	/** @brief Converts only an explicitly required dense one-based list, including its empty form. */
	std::span<fyuu_engine::Value> ConvertArray(fyuu_engine::Value& value) {
		auto* entries = value.GetIf<std::vector<fyuu_engine::ScriptTableEntry>>();
		if (!entries) {
			throw std::invalid_argument{"A required list must be a plain dense one-based table"};
		}
		std::vector<fyuu_engine::Value> elements(entries->size());
		for (auto& entry : *entries) {
			auto const* key = std::get_if<std::int64_t>(&entry.key);
			if (!key || *key <= 0 || static_cast<std::uint64_t>(*key) > elements.size()) {
				throw std::invalid_argument{
				    "List keys must be consecutive integers starting at one"
				};
			}
			elements[static_cast<std::size_t>(*key) - 1] = std::move(entry.value);
		}
		value = std::move(elements);
		return value.Get<std::vector<fyuu_engine::Value>>();
	}

	/** @brief Converts declared list fields while leaving record validation to their native processor. */
	void ConvertArrayFields(
	    fyuu_engine::Value& record,
	    std::span<std::string_view const> fields
	) {
		for (auto const field : fields) {
			if (auto* value = FindField(record, field)) {
				ConvertArray(*value);
			}
		}
	}

	/** @brief Converts a validated glTF object reference without changing semantic numbers or binary streams. */
	void IncrementReference(fyuu_engine::Value& value) {
		auto* reference = value.GetIf<std::int64_t>();
		if (!reference || *reference < 0 ||
		    *reference == std::numeric_limits<std::int64_t>::max()) {
			throw std::logic_error{"Model processor returned an invalid object reference"};
		}
		++*reference;
	}

	/** @brief Converts an optional named object reference to the Lua indexing convention. */
	void IncrementReferenceField(fyuu_engine::Value& record, std::string_view name) {
		if (auto* value = FindField(record, name)) {
			IncrementReference(*value);
		}
	}

	/** @brief Requires an explicit processor array for schema-aware reference conversion. */
	std::span<fyuu_engine::Value> ModelArray(
	    fyuu_engine::Value& record,
	    std::string_view name
	) {
		auto* field = FindField(record, name);
		auto* array =
		    field ? field->GetIf<std::vector<fyuu_engine::Value>>() : nullptr;
		if (!array) {
			throw std::logic_error{"Model processor omitted a required result array"};
		}
		return *array;
	}

	/** @brief Adapts every model object reference exactly once; all other numeric data retains its meaning. */
	void ConvertModelReferences(fyuu_engine::Value& model) {
		IncrementReferenceField(model, "default_scene");
		for (auto& scene : ModelArray(model, "scenes")) {
			for (auto& node : ModelArray(scene, "nodes")) {
				IncrementReference(node);
			}
		}
		for (auto& node : ModelArray(model, "nodes")) {
			IncrementReferenceField(node, "mesh");
			for (auto& child : ModelArray(node, "children")) {
				IncrementReference(child);
			}
		}
		for (auto& mesh : ModelArray(model, "meshes")) {
			for (auto& primitive : ModelArray(mesh, "primitives")) {
				IncrementReferenceField(primitive, "material");
			}
		}
		for (auto& material : ModelArray(model, "materials")) {
			for (auto const name : {"normal_texture", "occlusion_texture", "emissive_texture"}) {
				if (auto* texture = FindField(material, name)) {
					IncrementReferenceField(*texture, "texture");
				}
			}
			if (auto* pbr = FindField(material, "pbr_metallic_roughness")) {
				for (auto const name : {"base_color_texture", "metallic_roughness_texture"}) {
					if (auto* texture = FindField(*pbr, name)) {
						IncrementReferenceField(*texture, "texture");
					}
				}
			}
		}
		for (auto& texture : ModelArray(model, "textures")) {
			IncrementReferenceField(texture, "image");
			IncrementReferenceField(texture, "sampler");
		}
	}

	/** @brief Pushes borrowed file-reference bytes only inside a protected Lua frame. */
	int PushModelReference(lua_State* state) {
		auto const* reference = static_cast<std::string_view const*>(lua_touserdata(state, 1));
		lua_pushlstring(state, reference->data(), reference->size());
		return 1;
	}

	/** @brief Invokes a stack-rooted reader synchronously and copies its single strict string result. */
	std::string ReadModelFile(lua_State* state, std::string_view reference) {
		fyuu_engine::scripting::LuaStackScope stack{state};
		if (!lua_checkstack(state, 6)) {
			throw std::bad_alloc{};
		}
		lua_pushcfunction(state, fyuu_engine::scripting::TraceLuaError);
		auto const handler = lua_gettop(state);
		lua_pushvalue(state, 3);
		auto status =
		    fyuu_engine::scripting::RunProtectedLua(state, PushModelReference, &reference, 1);
		if (status != LUA_OK) {
			fyuu_engine::scripting::ThrowLuaFailure(
			    state,
			    status,
			    "Preparing model external-file callback failed"
			);
		}
		status = lua_pcall(state, 1, LUA_MULTRET, handler);
		if (status != LUA_OK) {
			fyuu_engine::scripting::ThrowLuaFailure(
			    state,
			    status,
			    "Model external-file callback failed"
			);
		}
		if (lua_gettop(state) != handler + 1 || lua_type(state, -1) != LUA_TSTRING) {
			throw std::invalid_argument{
			    "Model external-file callback must return exactly one string"
			};
		}
		return std::string{StringArgument(state, -1)};
	}

	/** @brief Executes data processors with normal C++ unwinding and no unprotected Lua allocation. */
	LuaToolResult ProcessTool(lua_State* state, LuaTool operation) {
		switch (operation) {
			case LuaTool::ReadSource: {
				if (!s_current_lua_execution) {
					throw std::logic_error{"Source reads require an active script invocation"};
				}
				auto const path = StringArgument(state, 1);
				return {{s_current_lua_execution->ReadSource(state, path)}, {}};
			}
			case LuaTool::DecodeImage:
				return {
				    fyuu_engine::scripting::DecodeImage(StringArgument(state, 1)),
				    s_image_fields
				};
			case LuaTool::ResizeImage:
				return {
				    {fyuu_engine::scripting::ResizeImage(
				        StringArgument(state, 1),
				        IntegerArgument(state, 2),
				        IntegerArgument(state, 3),
				        IntegerArgument(state, 4),
				        IntegerArgument(state, 5),
				        StringArgument(state, 6)
				    )},
				    {}
				};
			case LuaTool::PrepareSkeleton: {
				auto joints = fyuu_engine::scripting::ReadLuaValue(state, 1);
				auto const values = ConvertArray(joints);
				for (auto& joint : values) {
					constexpr std::array<std::string_view, 1> s_fields{"inverse_bind_matrix"};
					ConvertArrayFields(joint, s_fields);
					if (auto* pose = FindField(joint, "rest_pose")) {
						ConvertArrayFields(*pose, s_transform_fields);
					}
				}
				return {fyuu_engine::scripting::PrepareSkeleton(values), {}};
			}
			case LuaTool::PrepareClip: {
				auto tracks = fyuu_engine::scripting::ReadLuaValue(state, 2);
				auto const values = ConvertArray(tracks);
				for (auto& track : values) {
					for (auto& key : ConvertArray(track)) {
						ConvertArrayFields(key, s_transform_fields);
					}
				}
				return {fyuu_engine::scripting::PrepareClip(NumberArgument(state, 1), values), {}};
			}
			case LuaTool::PrepareSkinning: {
				auto influences = fyuu_engine::scripting::ReadLuaValue(state, 2);
				auto const values = ConvertArray(influences);
				constexpr std::array<std::string_view, 2> s_fields{"joints", "weights"};
				for (auto& influence : values) {
					ConvertArrayFields(influence, s_fields);
				}
				return {
				    fyuu_engine::scripting::PrepareSkinning(IntegerArgument(state, 1), values),
				    s_skinning_fields
				};
			}
			case LuaTool::DecodeModel: {
				if (!lua_isfunction(state, 3)) {
					throw std::invalid_argument{"Model external-file reader must be a function"};
				}
				std::function<std::string(std::string_view)> const ReadExternalFile{
				    [state](std::string_view reference) {
					    return ReadModelFile(state, reference);
				    }
				};
				auto result = fyuu_engine::scripting::DecodeModel(
				    StringArgument(state, 1),
				    StringArgument(state, 2),
				    ReadExternalFile
				);
				ConvertModelReferences(result);
				return {std::move(result), {}};
			}
			case LuaTool::PrepareShader: {
				auto sources = fyuu_engine::scripting::ReadLuaValue(state, 1);
				auto entries = fyuu_engine::scripting::ReadLuaValue(state, 2);
				auto const source_values = ConvertArray(sources);
				auto const entry_values = ConvertArray(entries);
				if (lua_isnoneornil(state, 3)) {
					return {
					    fyuu_engine::scripting::PrepareShader(source_values, entry_values, nullptr),
					    {}
					};
				}
				auto options = fyuu_engine::scripting::ReadLuaValue(state, 3);
				constexpr std::array<std::string_view, 1> s_fields{"include_paths"};
				ConvertArrayFields(options, s_fields);
				return {
				    fyuu_engine::scripting::PrepareShader(source_values, entry_values, &options),
				    {}
				};
			}
		}
		throw std::logic_error{"Unknown native Lua tool"};
	}

	/** @brief Borrows preselected result values until their protected copy finishes. */
	struct LuaToolReturns {
		std::span<fyuu_engine::Value const* const> values;
	};

	/** @brief Copies validated results using only trivial locals across Lua allocation sites. */
	int PushToolResults(lua_State* state) {
		auto const* request = static_cast<LuaToolReturns const*>(lua_touserdata(state, 1));
		for (auto const* value : request->values) {
			fyuu_engine::scripting::PushLuaValue(state, *value);
		}
		return static_cast<int>(request->values.size());
	}

	/** @brief Borrows error text only while a protected callback copies it into Lua-owned bytes. */
	struct LuaToolFailure {
		char const* operation;
		char const* reason;
	};

	/** @brief Formats a native error without owning C++ objects across Lua allocation. */
	int CopyToolFailure(lua_State* state) {
		auto const* failure = static_cast<LuaToolFailure const*>(lua_touserdata(state, 1));
		lua_pushfstring(state, "%s: %s", failure->operation, failure->reason);
		return 1;
	}

	/** @brief Copies an exception message before its catch scope ends, using entry-reserved stack slots. */
	void PushToolFailure(lua_State* state, char const* operation, char const* reason) noexcept {
		LuaToolFailure failure{operation, reason};
		lua_pushcfunction(state, CopyToolFailure);
		lua_pushlightuserdata(state, &failure);
		lua_pcall(state, 1, 1, 0);
	}

	/** @brief Ends every C++ owner and catch scope before raising a Lua error to the calling script. */
	int InvokeTool(lua_State* state) {
		auto const index = lua_tointeger(state, lua_upvalueindex(1));
		if (!lua_isinteger(state, lua_upvalueindex(1)) || index < 0 ||
		    static_cast<lua_Unsigned>(index) >= s_tools.size()) {
			return luaL_error(state, "Native Lua tool binding is invalid");
		}
		auto const& binding = s_tools[static_cast<std::size_t>(index)];
		auto const argument_count = lua_gettop(state);
		if (!lua_checkstack(state, 8)) {
			return luaL_error(state, "Native Lua tool could not reserve its stack");
		}
		bool failed = false;
		int result_count = 0;
		try {
			if (argument_count < binding.minimum_arguments ||
			    argument_count > binding.maximum_arguments) {
				throw std::invalid_argument{"Argument count does not match the tool declaration"};
			}
			auto result = ProcessTool(state, binding.operation);
			fyuu_engine::scripting::ValidateLuaArguments(std::span{&result.value, 1});
			std::array<fyuu_engine::Value const*, 3> values{&result.value};
			result_count = result.fields.empty() ? 1 : static_cast<int>(result.fields.size());
			for (std::size_t field_index = 0; field_index < result.fields.size(); ++field_index) {
				values[field_index] = FindField(result.value, result.fields[field_index]);
				if (!values[field_index]) {
					throw std::logic_error{"Native processor omitted a declared result field"};
				}
			}
			LuaToolReturns request{
			    std::span{values.data(), static_cast<std::size_t>(result_count)}
			};
			failed = fyuu_engine::scripting::RunProtectedLua(
			             state,
			             PushToolResults,
			             &request,
			             result_count
			         ) != LUA_OK;
		} catch (std::exception const& error) {
			lua_settop(state, argument_count);
			PushToolFailure(state, binding.diagnostic, error.what());
			failed = true;
		} catch (...) {
			lua_settop(state, argument_count);
			PushToolFailure(state, binding.diagnostic, "unknown native exception");
			failed = true;
		}
		if (failed) {
			return lua_error(state);
		}
		return result_count;
	}

	/** @brief Constructs a native module table on the first standard require in each VM. */
	int OpenToolModule(lua_State* state) {
		if (lua_type(state, lua_upvalueindex(1)) != LUA_TSTRING) {
			return luaL_error(state, "Native Lua module binding is invalid");
		}
		std::size_t size = 0;
		auto const* bytes = lua_tolstring(state, lua_upvalueindex(1), &size);
		std::string_view const module{bytes, size};
		lua_newtable(state);
		for (std::size_t index = 0; index < s_tools.size(); ++index) {
			if (std::string_view{s_tools[index].module} == module) {
				lua_pushinteger(state, static_cast<lua_Integer>(index));
				lua_pushcclosure(state, InvokeTool, 1);
				lua_setfield(state, -2, s_tools[index].name);
			}
		}
		return 1;
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Installs five native loaders into standard package.preload during protected VM initialization. */
	void RegisterLuaTools(lua_State* state) {
		luaL_getsubtable(state, LUA_REGISTRYINDEX, LUA_PRELOAD_TABLE);
		for (auto const* module : {"source", "image", "animation", "model", "shader"}) {
			lua_pushliteral(state, "fyuu.");
			lua_pushstring(state, module);
			lua_concat(state, 2);
			lua_pushstring(state, module);
			lua_pushcclosure(state, OpenToolModule, 1);
			lua_rawset(state, -3);
		}
		lua_pop(state, 1);
	}
} // namespace fyuu_engine::scripting
