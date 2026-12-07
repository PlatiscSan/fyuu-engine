#include <version>
#if !defined(__cpp_lib_modules)
#include <memory>
#include <stdexcept>

#include <vector>

#include <cstring>
#include <string>

#include <type_traits>

#include <array>

#include <string_view>

#include <filesystem>

#include <span>
#endif
#include "fyuu_runtime.h"
#include "fyuu_error.hpp"

#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;

/** @brief Inline engine instance; the opaque handle directly owns the native object. */
typedef struct Fyuu_Runtime {
	fyuu_engine::Runtime value;
} Fyuu_Runtime;

/** @brief The C ABI facade owns one active engine instance per process; the C++ module supports independent instances. */
Fyuu_Runtime* fyuu_active_runtime = nullptr;

extern "C" {

/** @brief Converts borrowed C configuration and constructs one native engine instance. */
LIB_API Fyuu_Result LIB_CALL
Fyuu_CreateRuntime(
	Fyuu_RuntimeDescriptor const* descriptor,
	Fyuu_Runtime** output,
	Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [descriptor, output]() -> Fyuu_Result {
		if (!descriptor) {
			throw std::invalid_argument{"descriptor is null"};
		}
		if (!output) {
			throw std::invalid_argument{"output is null"};
		}
		*output = nullptr;
		if (fyuu_active_runtime) {
			throw std::logic_error{"The C ABI already owns an active engine instance"};
		}
		if (!descriptor->application_name.str || descriptor->application_name.len == 0u) {
			throw std::invalid_argument{"Application name must not be empty"};
		}
		if ((descriptor->subsystems &
		     ~(FYUU_SUBSYSTEM_LOG | FYUU_SUBSYSTEM_PHYSICS | FYUU_SUBSYSTEM_ANIMATION |
		       FYUU_SUBSYSTEM_SCRIPT | FYUU_SUBSYSTEM_ASSET)) != 0u) {
			throw std::invalid_argument{"Unknown subsystem initialization bits"};
		}
		fyuu_engine::RuntimeDescriptor native;
		native.application_name = {
		    descriptor->application_name.str,
		    descriptor->application_name.len
		};
		native.application_version = {
		    descriptor->application_version.variant,
		    descriptor->application_version.major,
		    descriptor->application_version.minor,
		    descriptor->application_version.patch
		};
#if defined(__ANDROID__)
		if (!descriptor->cache_root.str || descriptor->cache_root.len == 0) {
			throw std::invalid_argument{"Android cache root is required"};
		}
		native.cache_root = std::filesystem::path{
		    std::string_view{descriptor->cache_root.str, descriptor->cache_root.len}
		};
#endif
		if ((descriptor->subsystems & FYUU_SUBSYSTEM_LOG) != 0u) {
			native.subsystems = native.subsystems | fyuu_engine::Subsystem::Log;
		}
		if ((descriptor->subsystems & FYUU_SUBSYSTEM_PHYSICS) != 0u) {
			native.subsystems = native.subsystems | fyuu_engine::Subsystem::Physics;
		}
		if ((descriptor->subsystems & FYUU_SUBSYSTEM_ANIMATION) != 0u) {
			native.subsystems = native.subsystems | fyuu_engine::Subsystem::Animation;
		}
		if ((descriptor->subsystems & FYUU_SUBSYSTEM_SCRIPT) != 0u) {
			native.subsystems = native.subsystems | fyuu_engine::Subsystem::Script;
		}
		if ((descriptor->subsystems & FYUU_SUBSYSTEM_ASSET) != 0u) {
			native.subsystems = native.subsystems | fyuu_engine::Subsystem::Asset;
		}

		Fyuu_LogOptions const* logging = nullptr;
		Fyuu_ScriptOptions const* script = nullptr;
		Fyuu_PhysicsOptions const* physics = nullptr;
		Fyuu_AnimationOptions const* animation = nullptr;
		auto const* node = descriptor->next;
		while (node) {
			std::underlying_type_t<Fyuu_ConfigurationType> type;
			std::memcpy(&type, node, sizeof(type));
			switch (type) {
				case FYUU_CONFIGURATION_LOG:
					if (logging) {
						throw std::invalid_argument{
						    "Duplicate Log configuration or configuration cycle"
						};
					}
					logging = static_cast<Fyuu_LogOptions const*>(node);
					node = logging->next;
					break;
				case FYUU_CONFIGURATION_SCRIPT:
					if (script) {
						throw std::invalid_argument{
						    "Duplicate Script configuration or configuration cycle"
						};
					}
					script = static_cast<Fyuu_ScriptOptions const*>(node);
					node = script->next;
					break;
				case FYUU_CONFIGURATION_PHYSICS:
					if (physics) {
						throw std::invalid_argument{
						    "Duplicate Physics configuration or configuration cycle"
						};
					}
					physics = static_cast<Fyuu_PhysicsOptions const*>(node);
					node = physics->next;
					break;
				case FYUU_CONFIGURATION_ANIMATION:
					if (animation) {
						throw std::invalid_argument{
						    "Duplicate Animation configuration or configuration cycle"
						};
					}
					animation = static_cast<Fyuu_AnimationOptions const*>(node);
					node = animation->next;
					break;
				default:
					throw std::invalid_argument{"Unknown configuration type"};
			}
		}

		/** @brief Stores at most one converted channel per supported source until Initialize returns. */
		std::array<fyuu_engine::LogChannelOptions, 3u> channels;
		std::size_t channel_count = 0u;
		if (logging &&
		    (native.subsystems & fyuu_engine::Subsystem::Log) != fyuu_engine::Subsystem::None) {
			if (logging->channel_count != 0u && !logging->channels) {
				throw std::invalid_argument{"Log channel array is null"};
			}
			if (logging->channel_count > channels.size()) {
				throw std::invalid_argument{"Too many log channels"};
			}
			channel_count = logging->channel_count;
			for (std::size_t i = 0; i < logging->channel_count; ++i) {
				auto const& entry = logging->channels[i];
				if (!entry.path.str || entry.path.len == 0u) {
					throw std::invalid_argument{"Log file path must not be empty"};
				}
				fyuu_engine::LogSource source;
				switch (entry.source) {
					case FYUU_LOG_SOURCE_LOG:
						source = fyuu_engine::LogSource::Log;
						break;
					case FYUU_LOG_SOURCE_RUNTIME:
						source = fyuu_engine::LogSource::Runtime;
						break;
					case FYUU_LOG_SOURCE_RHI:
						source = fyuu_engine::LogSource::RHI;
						break;
					default:
						throw std::invalid_argument{"Unsupported log source"};
				}
				if (entry.minimum < FYUU_LOG_LEVEL_TRACE || entry.minimum > FYUU_LOG_LEVEL_FATAL) {
					throw std::invalid_argument{"Invalid log severity"};
				}
				channels[i] = {
				    source,
				    std::filesystem::path{std::u8string_view{
				        reinterpret_cast<char8_t const*>(entry.path.str),
				        entry.path.len
				    }},
				    static_cast<fyuu_engine::LogLevel>(entry.minimum),
				    entry.file_bytes,
				    entry.backups,
				    entry.console
				};
			}
		}
		fyuu_engine::LogOptions const options{{fyuu_engine::ConfigurationType::Log, nullptr}, std::span{channels.data(), channel_count}};

		if (logging) {
			native.next = &options;
		}
		/** @brief Keeps script configuration local until Runtime construction completes. */
		fyuu_engine::ScriptOptions script_options{{fyuu_engine::ConfigurationType::Script, native.next}};
		if (script && (descriptor->subsystems & (FYUU_SUBSYSTEM_SCRIPT | FYUU_SUBSYSTEM_ASSET)) != 0u) {
			if ((script->languages &
			     ~(FYUU_SCRIPT_LANGUAGE_LUA | FYUU_SCRIPT_LANGUAGE_ANGELSCRIPT)) != 0u) {
				throw std::invalid_argument{"Unknown script language bits"};
			}
			script_options.languages = fyuu_engine::ScriptLanguage::None;
			if ((script->languages & FYUU_SCRIPT_LANGUAGE_LUA) != 0u) {
				script_options.languages = script_options.languages | fyuu_engine::ScriptLanguage::Lua;
				if (!script->lua_module_search_path.str && script->lua_module_search_path.len != 0u) {
					throw std::invalid_argument{"Lua module search path is null with nonzero length"};
				}
				if (!script->lua_native_module_search_path.str && script->lua_native_module_search_path.len != 0u) {
					throw std::invalid_argument{"Lua native module search path is null with nonzero length"};
				}
				if (script->lua_module_search_path.len != 0u) {
					script_options.lua_module_search_path = std::filesystem::path{std::u8string{
					    script->lua_module_search_path.str,
					    script->lua_module_search_path.str + script->lua_module_search_path.len
					}};
				}
				if (script->lua_native_module_search_path.len != 0u) {
					script_options.lua_native_module_search_path = std::filesystem::path{std::u8string{
					    script->lua_native_module_search_path.str,
					    script->lua_native_module_search_path.str + script->lua_native_module_search_path.len
					}};
				}
			}
			if ((script->languages & FYUU_SCRIPT_LANGUAGE_ANGELSCRIPT) != 0u) {
				script_options.languages = script_options.languages | fyuu_engine::ScriptLanguage::AngelScript;
			}
			native.next = &script_options;
		}
		fyuu_engine::PhysicsOptions physics_options{{fyuu_engine::ConfigurationType::Physics, native.next}};
		if (physics) {
			physics_options.update_frequency = physics->update_frequency;
			native.next = &physics_options;
		}
		fyuu_engine::AnimationOptions animation_options{{fyuu_engine::ConfigurationType::Animation, native.next}};
		if (animation) {
			animation_options.update_frequency = animation->update_frequency;
			native.next = &animation_options;
		}
		*output = new Fyuu_Runtime{fyuu_engine::Runtime{native}};
		fyuu_active_runtime = *output;
		return FYUU_RESULT_SUCCESS;
	});
}

/** @brief Destroys one engine instance and translates failures at the C boundary. */
LIB_API Fyuu_Result LIB_CALL Fyuu_DestroyRuntime(
	Fyuu_Runtime* runtime,
	Fyuu_ErrorBuffer* error
) NOEXCEPT {
	return fyuu_engine::GuardErrors(error, [runtime]() -> Fyuu_Result {
		if (!runtime) {
			throw std::invalid_argument{"runtime is null"};
		}
		if (fyuu_active_runtime == runtime) {
			fyuu_active_runtime = nullptr;
		}
		std::unique_ptr<Fyuu_Runtime> owner{runtime};
		return FYUU_RESULT_SUCCESS;
	});
}

} // extern "C"
