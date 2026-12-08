module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <string>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>
#include <unordered_set>

#include <filesystem>

#include <atomic>
#include <mutex>

#include <shared_mutex>

#include <string_view>

#include <ranges>
#include <span>

#include <optional>
#include <variant>

#include <format>

#if defined(__ANDROID__)
#include <filesystem>
#endif

#endif

#include <boost/scope/scope_fail.hpp>
#include <entt/entity/registry.hpp>
#if defined(_MSC_VER) && !defined(__clang__)
/// @note nlohmann/json 3.12 emits C4702 in its byteswap fallback (upstream issue #4745).
#pragma warning(push)
#pragma warning(disable : 4702)
#endif
#include <nlohmann/json.hpp>
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif
#include <spdlog/fwd.h>
#include <yaml-cpp/yaml.h>

#ifndef FYUU_VERSION_VARIANT
#define FYUU_VERSION_VARIANT 0
#endif
#ifndef FYUU_VERSION_MAJOR
#define FYUU_VERSION_MAJOR 0
#endif
#ifndef FYUU_VERSION_MINOR
#define FYUU_VERSION_MINOR 1
#endif
#ifndef FYUU_VERSION_PATCH
#define FYUU_VERSION_PATCH 0
#endif

module fyuu_engine;
#if defined(__cpp_lib_modules)
import std;
#endif
import :runtime_impl;
import :asset_registry;
import :asset_data;
import :lua;
import :angelscript;
import :log;
import :updates;
import :render_cache;
import :asset_package;
import :script_runtime;
import :script_types;
import :script_values;
import :asset_registry;
import :dynamic_source;
import :world_values;
import :animation_runtime;
import :updates;
import :physics_runtime;
import fyuu_rhi;

namespace {
	/** @brief Recovers a signed Value integer or rejects an out-of-range CBOR integer. */
	std::int64_t DecodeStoredInteger(nlohmann::json const& node) {
		if (node.is_number_unsigned()) {
			auto const number = node.get<std::uint64_t>();
			if (!std::in_range<std::int64_t>(number)) {
				throw std::invalid_argument{"Asset package integer exceeds the Value range"};
			}
			return static_cast<std::int64_t>(number);
		}
		return node.get<std::int64_t>();
	}

	/** @brief Copies a CBOR byte string without interpreting text encoding. */
	std::string DecodeStoredBytes(nlohmann::json const& node) {
		auto const& bytes = node.get_binary();
		if (bytes.empty()) {
			return {};
		}
		return {reinterpret_cast<char const*>(bytes.data()), bytes.size()};
	}

	/** @brief Restores an asset result while preserving the distinction between tables and arrays. */
	fyuu_engine::Value DecodeStoredValue(nlohmann::json const& node, std::size_t depth = 0u) {
		if (depth > 128u) {
			throw std::length_error{"Asset package value nesting exceeds 128 levels"};
		}
		if (node.is_null()) {
			return nullptr;
		}
		if (node.is_boolean()) {
			return node.get<bool>();
		}
		if (node.is_number_integer()) {
			return DecodeStoredInteger(node);
		}
		if (node.is_number_float()) {
			return node.get<double>();
		}
		if (node.is_binary()) {
			return DecodeStoredBytes(node);
		}
		if (node.is_array()) {
			std::vector<fyuu_engine::Value> elements;
			elements.reserve(node.size());
			for (auto const& element : node) {
				elements.push_back(DecodeStoredValue(element, depth + 1u));
			}
			return std::move(elements);
		}
		if (node.is_object() && node.size() == 1u) {
			auto const entries = node.find("entries");
			if (entries != node.end() && entries->is_array()) {
				std::vector<fyuu_engine::ScriptTableEntry> result;
				result.reserve(entries->size());
				for (auto const& entry : *entries) {
					if (!entry.is_array() || entry.size() != 2u) {
						throw std::invalid_argument{"Asset package table entry is invalid"};
					}
					auto const& stored_key = entry[0];
					std::variant<std::int64_t, std::string> key;
					if (stored_key.is_number_integer()) {
						key = DecodeStoredInteger(stored_key);
					} else if (stored_key.is_binary()) {
						key = DecodeStoredBytes(stored_key);
					} else {
						throw std::invalid_argument{"Asset package table key is invalid"};
					}
					result.push_back({std::move(key), DecodeStoredValue(entry[1], depth + 1u)});
				}
				return std::move(result);
			}
		}
		throw std::invalid_argument{"Asset package contains an unsupported CBOR value"};
	}

	/** @brief Recovers the asset name from the hexadecimal basename of a CBOR entry. */
	std::string DecodeAssetName(std::string_view member) {
		constexpr std::string_view extension{".cbor"};
		auto const filename = member.substr(member.rfind('/') + 1u);
		if (!filename.ends_with(extension)) {
			throw std::invalid_argument{"Asset data entry must use the .cbor extension"};
		}
		auto const stem = filename.substr(0, filename.size() - extension.size());
		if (stem.empty() || stem.size() % 2u != 0u) {
			throw std::invalid_argument{"Asset data entry has an invalid encoded name"};
		}
		constexpr std::string_view hex{"0123456789abcdef"};
		std::string name;
		name.reserve(stem.size() / 2u);
		for (std::size_t offset = 0; offset < stem.size(); offset += 2u) {
			auto const high = hex.find(stem[offset]);
			auto const low = hex.find(stem[offset + 1u]);
			if (high == hex.npos || low == hex.npos || (high == 0u && low == 0u)) {
				throw std::invalid_argument{"Asset data entry has an invalid encoded name"};
			}
			name.push_back(static_cast<char>((high << 4u) | low));
		}
		return name;
	}

	/** @brief Resolves an unspecified backend in RHI order. */
	fyuu_rhi::Backend SelectBackend(fyuu_rhi::Backend backend) {
		auto const available = fyuu_rhi::EnumerateBackends();
		if (available.empty()) {
			throw std::runtime_error{"No rendering backend is available"};
		}
		if (backend == fyuu_rhi::Backend::Unknown) {
			return available.front();
		}
		if (!std::ranges::contains(available, backend)) {
			throw std::invalid_argument{
			    "The requested backend is not included in this engine build"
			};
		}
		return backend;
	}

	/** @brief Validates instance identity and enabled subsystem support. */
	void ValidateDescriptor(fyuu_engine::RuntimeDescriptor const& descriptor) {
		using fyuu_engine::Subsystem;
		auto const bits = static_cast<std::uint32_t>(descriptor.subsystems);
		auto const known = static_cast<std::uint32_t>(
		    Subsystem::Log | Subsystem::Physics | Subsystem::Animation | Subsystem::Script |
		    Subsystem::Asset
		);
		if ((bits & ~known) != 0u) {
			throw std::invalid_argument{"Unknown subsystem initialization bits"};
		}
		if (descriptor.application_name.empty() || !descriptor.application_name.data()) {
			throw std::invalid_argument{"Application name must not be empty"};
		}
#if defined(__ANDROID__)
		if (descriptor.cache_root.empty() || !descriptor.cache_root.is_absolute() ||
		    descriptor.cache_root.native().find('\0') != std::string_view::npos) {
			throw std::invalid_argument{
			    "Android cache root must be a nonempty absolute path without null characters"
			};
		}
#endif
	}

	/** @brief Validates node tags and detects duplicate types and cycles without allocation.
	 * @note Nodes must designate complete objects matching their tags. Disabled subsystem
	 * settings are not applied; configuration nodes do not enable subsystems.
	 */
	struct Options {
		fyuu_engine::LogOptions const* logging;
		fyuu_engine::PhysicsOptions const* physics;
		fyuu_engine::AnimationOptions const* animation;
		fyuu_engine::ScriptOptions const* script;
	};
	Options ReadConfiguration(fyuu_engine::Configuration const* node) {
		fyuu_engine::LogOptions const* logging = nullptr;
		fyuu_engine::PhysicsOptions const* physics = nullptr;
		fyuu_engine::AnimationOptions const* animation = nullptr;
		fyuu_engine::ScriptOptions const* script = nullptr;
		while (node) {
			switch (node->type) {
				case fyuu_engine::ConfigurationType::Log:
					if (logging) {
						throw std::invalid_argument{
						    "Duplicate Log configuration or configuration cycle"
						};
					}
					logging = static_cast<fyuu_engine::LogOptions const*>(node);
					break;
				case fyuu_engine::ConfigurationType::Physics:
					if (physics) {
						throw std::invalid_argument{
						    "Duplicate Physics configuration or configuration cycle"
						};
					}
					physics = static_cast<fyuu_engine::PhysicsOptions const*>(node);
					break;
				case fyuu_engine::ConfigurationType::Animation:
					if (animation) {
						throw std::invalid_argument{
						    "Duplicate Animation configuration or configuration cycle"
						};
					}
					animation = static_cast<fyuu_engine::AnimationOptions const*>(node);
					break;
				case fyuu_engine::ConfigurationType::Script:
					if (script) {
						throw std::invalid_argument{
						    "Duplicate Script configuration or configuration cycle"
						};
					}
					script = static_cast<fyuu_engine::ScriptOptions const*>(node);
					break;
				default:
					throw std::invalid_argument{"Unknown configuration type"};
			}
			node = node->next;
		}
		return {logging, physics, animation, script};
	}

} // namespace

namespace fyuu_engine {
	AssetEntity RuntimeImplementation::RegisterAssetPackage(
	    std::filesystem::path const& path
	) {
		if (path.empty() ||
		    path.native().find(std::filesystem::path::value_type{}) != path.native().npos) {
			throw std::invalid_argument{"Asset package path must be nonempty and contain no null"};
		}
		auto destination = std::filesystem::absolute(path).lexically_normal();
		std::unique_lock lock{assets.mutex};
		for (auto entity : assets.entities.view<AssetPackageData>()) {
			if (assets.entities.get<AssetPackageData>(entity).path == destination) {
				throw std::invalid_argument{"This Runtime already has the asset package open"};
			}
		}
		auto const entity = assets.entities.create();
		try {
			assets.entities.emplace<AssetPackageData>(
			    entity,
			    AssetPackageData{.path = std::move(destination)}
			);
		} catch (...) {
			assets.entities.destroy(entity);
			throw;
		}
		return entity;
	}

	scripting::RuntimeFunctions RuntimeImplementation::CompileAssetFunctions(
	    std::string_view module_name,
	    ScriptLanguage language,
	    AssetFunctionDefinitions&& definitions
	) {
		auto& exports = definitions.exports;
		if (definitions.source.empty() || (language == ScriptLanguage::AngelScript) != !exports.empty()) {
			throw std::invalid_argument{"Invalid asset runtime function definitions"};
		}
		std::ranges::sort(exports, {}, &AssetFunctionExport::name);
		for (auto const& entry : exports) {
			if (entry.name.empty() || entry.declaration.empty() ||
			    entry.declaration.find('\0') != entry.declaration.npos) {
				throw std::invalid_argument{"Invalid AngelScript asset function export"};
			}
		}
		if (std::ranges::adjacent_find(exports, {}, &AssetFunctionExport::name) != exports.end()) {
			throw std::invalid_argument{"Duplicate AngelScript asset function export"};
		}
		std::array const sections{ScriptSource{module_name, definitions.source}};
		auto code = scripting::CompileScript(this, module_name, sections, language);
		if (auto const* angel = std::get_if<scripting::AngelScriptModuleData>(&code)) {
			angel->ValidateRuntimeFunctions(exports);
		}
		return {.definitions = std::move(definitions), .code = std::move(code)};
	}

	void RuntimeImplementation::InitializePackageContents(AssetEntity package) {
		auto& registry = assets;
		AssetPackageData package_data;
		{
			std::shared_lock lock{registry.mutex};
			package_data.path = registry.Require<AssetPackageData>(package).path;
		}
		auto const& path = package_data.path;
		if (!std::filesystem::exists(path)) {
			std::filesystem::create_directories(path.parent_path());
			registry.PersistPackage(package);
			return;
		}
		if (!std::filesystem::is_regular_file(path)) {
			throw std::invalid_argument{"Asset package path does not identify a regular ZIP file"};
		}
		YAML::Node manifest;
		try {
			manifest = YAML::Load(package_data.ReadPackageFile("manifest.yaml"));
			if (!manifest.IsMap() || manifest.size() != 2u ||
			    manifest["format"].as<std::string>() != "fyuu-asset-package" ||
			    manifest["version"].as<unsigned>() != s_asset_package_version) {
				throw std::invalid_argument{"Asset package manifest has an unsupported format or version"};
			}
		} catch (YAML::Exception const& error) {
			throw std::invalid_argument{
			    std::string{"Asset package YAML manifest is invalid: "} + error.what()
			};
		}
		std::unordered_set<std::string> names;
		package_data.VisitPackageFiles(
		    [](std::string_view member) { return member.starts_with(s_asset_data_prefix); },
		    [&](std::string_view member, std::string const& contents) {
			    auto name = DecodeAssetName(member);
			    if (!names.insert(name).second) {
				    throw std::invalid_argument{"Asset package contains a duplicate asset name"};
				}
			    Value value;
			    std::optional<scripting::RuntimeFunctions> functions;
			    try {
				    auto const asset = nlohmann::json::from_cbor(contents);
				    if (!asset.is_object() || asset.size() != 2u ||
				        !asset.contains("fields") || !asset.contains("functions")) {
					    throw std::invalid_argument{"Asset payload must contain fields and runtime functions"};
				    }
				    value = DecodeStoredValue(asset.at("fields"));
				    auto const& stored_functions = asset.at("functions");
				    if (!stored_functions.is_null()) {
					    if (!stored_functions.is_object() ||
					        !stored_functions.contains("language") || !stored_functions.at("language").is_string() ||
					        !stored_functions.contains("source") || !stored_functions.at("source").is_binary()) {
						    throw std::invalid_argument{"Invalid asset runtime function definitions"};
					    }
					    auto const& language_name = stored_functions.at("language").get_ref<std::string const&>();
					    ScriptLanguage language;
					    if (language_name == "lua") {
						    language = ScriptLanguage::Lua;
					    } else if (language_name == "as") {
						    language = ScriptLanguage::AngelScript;
					    } else {
						    throw std::invalid_argument{"Unknown asset runtime function language"};
					    }
					    AssetFunctionDefinitions definitions{.source = DecodeStoredBytes(stored_functions.at("source"))};
					    if (language == ScriptLanguage::AngelScript) {
						    if (stored_functions.size() != 3u || !stored_functions.contains("exports") ||
						        !stored_functions.at("exports").is_array()) {
							    throw std::invalid_argument{"Missing AngelScript asset function exports"};
						    }
						    auto const& exports = stored_functions.at("exports");
						    definitions.exports.reserve(exports.size());
						    for (auto const& entry : exports) {
							    if (!entry.is_array() || entry.size() != 2u ||
							        !entry[0].is_string() || !entry[1].is_string()) {
								    throw std::invalid_argument{"Invalid AngelScript asset function export"};
							    }
							    definitions.exports.push_back({entry[0].get<std::string>(), entry[1].get<std::string>()});
						    }
					    } else if (stored_functions.size() != 2u) {
						    throw std::invalid_argument{"Invalid Lua asset function definitions"};
					    }
					    functions.emplace(CompileAssetFunctions(
					        std::format("fyuu.asset.loaded.{}.{}", std::to_underlying(package), AssetMemberStem(name)),
					        language,
					        std::move(definitions)
					    ));
				    }
			    } catch (nlohmann::json::exception const& error) {
				    throw std::invalid_argument{
				        std::string{"Asset package contains invalid CBOR data: "} + error.what()
				    };
			    }
			    if (member != AssetDataMember(name, value)) {
				    throw std::invalid_argument{"Asset package path does not match the encoded asset"};
			    }
			    std::unique_lock lock{registry.mutex};
			    auto const entity = registry.entities.create();
			    try {
				    registry.entities.emplace<AssetRegistration>(
				        entity,
				        AssetRegistration{.package = package, .name = std::move(name), .pending = false}
				    );
				    auto& data = registry.entities.emplace<AssetData>(entity);
				    data.value = std::move(value);
				    data.script = std::move(functions);
			    } catch (...) {
				    registry.entities.destroy(entity);
				    throw;
			    }
		    }
		);
	}

	void RuntimeImplementation::DestroyAssetPackageEntity(AssetEntity package) {
		std::vector<AssetEntity> registrations;
		{
			std::shared_lock lock{assets.mutex};
			for (auto entity : assets.entities.view<AssetRegistration>()) {
				if (assets.entities.get<AssetRegistration>(entity).package == package) {
					registrations.push_back(entity);
				}
			}
		}
		for (auto entity : registrations) {
			assets.RetireAsset<AssetData>(entity);
		}
		std::unique_lock lock{assets.mutex};
		assets.entities.destroy(package);
	}

	void RuntimeImplementation::InitializeAssetPackage(AssetEntity package) {
		try {
			InitializePackageContents(package);
		} catch (...) {
			DestroyAssetPackageEntity(package);
			throw;
		}
	}

	Runtime::Runtime(RuntimeDescriptor const& descriptor) :
	    m_state{std::in_place, [&descriptor]() -> RuntimeImplementation {
		    static std::atomic_size_t s_next_runtime = 1u;
		    std::size_t runtime_id = s_next_runtime.fetch_add(1u, std::memory_order::relaxed);
		    ValidateDescriptor(descriptor);
		    auto const options = ReadConfiguration(descriptor.next);
		    auto subsystems = descriptor.subsystems;
		    if ((subsystems & Subsystem::Asset) != Subsystem::None) {
			    subsystems = subsystems | Subsystem::Script;
		    }
		    auto languages = ScriptLanguage::None;
		    if ((subsystems & Subsystem::Script) != Subsystem::None) {
			    languages = options.script ? options.script->languages : ScriptLanguage::Lua;
			    auto const bits = static_cast<std::uint32_t>(languages);
			    auto const known = static_cast<std::uint32_t>(
			        ScriptLanguage::Lua | ScriptLanguage::AngelScript
			    );
			    if ((bits & ~known) != 0u) {
				    throw std::invalid_argument{"Unknown scripting language initialization bits"};
			    }
			    if (languages == ScriptLanguage::None) {
				    throw std::invalid_argument{"The Script subsystem requires at least one backend"};
			    }
		    }
		    /** @brief Rolls back registered log channels if any later core or subsystem initialization fails. */
		    boost::scope::scope_fail rollback_logging{[runtime_id]() noexcept {
			    fyuu_engine::log::UnregisterRuntime(runtime_id);
		    }};

		    /**
		     * @brief Initializes this Runtime's logging channels.
		     * @note Standard sources are registered in spdlog under the Runtime id;
		     * RHI outputs are shared by explicitly identified per-Renderer sinks.
		     */
		    std::shared_ptr<spdlog::sinks::sink> rhi_output;
		    if ((descriptor.subsystems & fyuu_engine::Subsystem::Log) !=
			        fyuu_engine::Subsystem::None &&
			    options.logging) {
			    constexpr std::size_t SourceCount =
			        static_cast<std::size_t>(fyuu_engine::LogSource::RHI) + 1u;
			    std::array<bool, SourceCount> registered{};

			    for (auto const& channel : options.logging->channels) {
				    auto const source = static_cast<std::size_t>(channel.source);
				    if (source >= registered.size()) {
					    throw std::invalid_argument{"Unknown log source"};
				    }
				    if (registered[source]) {
					    throw std::invalid_argument{"Duplicate log channel"};
				    }
				    registered[source] = true;

				    if (channel.source == fyuu_engine::LogSource::RHI) {
					    rhi_output = fyuu_engine::log::CreateRHIOutput(channel);
				    } else {
					    fyuu_engine::log::RegisterChannel(runtime_id, channel);
				    }
			    }
		    }
		    scripting::LuaState lua;
		    scripting::AngelScriptEngine angelscript;
		    if ((languages & ScriptLanguage::Lua) != ScriptLanguage::None) {
			    lua = scripting::CreateLuaState(options.script);
		    }
		    if ((languages & ScriptLanguage::AngelScript) != ScriptLanguage::None) {
			    angelscript = scripting::CreateAngelScriptEngine();
		    }
		    return RuntimeImplementation{
		        runtime_id,
		        descriptor.application_name,
		        fyuu_rhi::Version{
		            .variant = descriptor.application_version.variant,
		            .major = descriptor.application_version.major,
		            .minor = descriptor.application_version.minor,
		            .patch = descriptor.application_version.patch
		        },
		        std::move(rhi_output),
		        std::move(lua),
		        std::move(angelscript),
		        PhysicsDomain{subsystems},
		        UpdateWorker{descriptor.subsystems, options.physics, options.animation},
		        subsystems,
		        world::GeometryRecords::Open(descriptor)
		    };
	    }} {
	}

	Runtime::~Runtime() {
		if (!m_state) {
			return;
		}
		log::UnregisterRuntime(m_state->runtime_id);
	}

	Renderer Runtime::CreateRenderer(
	    fyuu_rhi::Backend backend,
	    DeviceSelection selection,
	    std::size_t geometry_cache_budget
	) {
		auto const resolved = SelectBackend(backend);
		auto renderer_id = m_state->next_renderer.load(std::memory_order_relaxed);
		do {
			if (renderer_id == std::numeric_limits<std::size_t>::max()) {
				throw std::overflow_error{"Renderer ids exhausted for this Runtime"};
			}
		} while (!m_state->next_renderer.compare_exchange_weak(
		    renderer_id,
		    renderer_id + 1u,
		    std::memory_order_relaxed,
		    std::memory_order_relaxed
		));
		auto rhi_descriptor = fyuu_rhi::InstanceDescriptor{
		    .application_name = m_state->application_name,
		    .application_version = m_state->application_version,
		    .engine_name = "FyuuEngine",
		    .engine_version = fyuu_rhi::Version{
		        .variant = FYUU_VERSION_VARIANT,
		        .major = FYUU_VERSION_MAJOR,
		        .minor = FYUU_VERSION_MINOR,
		        .patch = FYUU_VERSION_PATCH
		    }
		};
		/** @brief The existing GPU owner fixes the sink address before instance creation and retains it through teardown. */
		auto geometry = std::make_shared<rendering::GeometryCache>(
		    m_state->rhi_output,
		    m_state->runtime_id,
		    renderer_id,
		    resolved,
		    rhi_descriptor,
		    selection,
		    geometry_cache_budget
		);
		return Renderer{resolved, std::move(geometry)};
	}

	World Runtime::CreateWorld(
	    std::span<float const, 3> gravity,
	    Environment const& environment,
	    float chunk_size
	) {
		world::ValidateVector3(gravity);
		if (!std::isfinite(chunk_size) || chunk_size <= 0) {
			throw std::invalid_argument{"World chunk size must be finite and positive"};
		}
		environment.Validate();
		return World{
		    m_state->updates, m_state->geometry_records.Directory(), gravity, environment, chunk_size
		};
	}

	AssetPackage Runtime::CreateAssetPackage(std::filesystem::path const& path) {
		if ((m_state->subsystems & Subsystem::Asset) == Subsystem::None) {
			throw std::logic_error{"The Asset subsystem is disabled for this Runtime"};
		}
		auto const entity = m_state->RegisterAssetPackage(path);
		m_state->InitializeAssetPackage(entity);
		return AssetPackage{m_state.get(), std::to_underlying(entity)};
	}

	WorldInstance Runtime::DeserializeWorld(
	    std::span<std::byte const> bytes,
	    bool read_editor_data
	) {
		return World::Deserialize(
		    m_state->updates, m_state->geometry_records.Directory(), bytes, read_editor_data
		);
	}

	AnimationPlayer Runtime::CreateAnimationPlayer(
	    AnimationClip const& clip,
	    AnimationPlaybackOptions const& options
	) {
		auto& updates = m_state->updates;
		updates.Require(Subsystem::Animation);
		if (!clip.m_data || !std::isfinite(options.speed)) {
			throw std::invalid_argument{"Animation clip and finite playback speed are required"};
		}
		/** @brief The worker needs stable context/output addresses while callers move the public player. */
		auto data = std::make_shared<AnimationPlayerData>(
		    clip.m_data,
		    options,
		    updates.Enabled(Subsystem::Physics)
		);
		data->Update(0);
		updates.Register(Subsystem::Animation, data);
		return AnimationPlayer{data};
	}
} // namespace fyuu_engine
