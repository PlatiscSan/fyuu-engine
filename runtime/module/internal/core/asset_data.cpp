module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <mutex>

#include <optional>

#include <vector>

#include <algorithm>

#include <string>

#include <initializer_list>
#include <string_view>

#include <variant>

#include <span>
#endif

module fyuu_engine:asset_data;
import :asset_package;
import :asset_registry;
import :script_runtime;
import :script_values;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine {
	inline constexpr unsigned s_asset_package_version = 7u; ///< Version with named AngelScript exports.
	inline constexpr std::string_view s_asset_data_prefix{"asset-data/"}; ///< Root of generated CBOR entries.

	/** @brief Encodes an asset name as a single portable ZIP path component. */
	inline std::string AssetMemberStem(std::string_view name) {
		constexpr std::string_view hex{"0123456789abcdef"};
		std::string stem;
		stem.reserve(name.size() * 2);
		for (unsigned char byte : name) {
			stem.push_back(hex[byte >> 4]);
			stem.push_back(hex[byte & 15]);
		}
		return stem;
	}

	/** @brief Identifies engine tool records and groups other results by their Value type. */
	inline std::string_view AssetDataDirectory(Value const& value) {
		using Type = Value::Type;
		switch (value.GetType()) {
			case Type::String: return "bytes";
			case Type::Integer:
			case Type::Number: return "numbers";
			case Type::Boolean: return "booleans";
			case Type::Array: return "arrays";
			case Type::Null: return "nulls";
			case Type::Invalid: throw std::invalid_argument{"Asset result has no active Value type"};
			case Type::Table: break;
		}

		auto const& record = value.Get<std::vector<ScriptTableEntry>>();
		auto const FindField = [&record](std::string_view name) -> Value const* {
			auto const entry = std::ranges::find_if(record, [name](ScriptTableEntry const& entry) {
				auto const* key = std::get_if<std::string>(&entry.key);
				return key && *key == name;
			});
			return entry == record.end() ? nullptr : &entry->value;
		};
		auto const HasFields = [&FindField](std::initializer_list<std::pair<std::string_view, Type>> fields) {
			return std::ranges::all_of(fields, [&FindField](auto const& field) {
				auto const* item = FindField(field.first);
				if (!item) {
					return false;
				}
				auto const type = item->GetType();
				/// Lua represents returned sequences as tables, while AngelScript preserves arrays.
				return type == field.second || (field.second == Type::Array && type == Type::Table);
			});
		};
		if (HasFields({{"width", Type::Integer}, {"height", Type::Integer}, {"pixels", Type::String}})) {
			return "textures";
		}
		if (auto const* field = FindField("format")) {
			auto const* format = field->GetIf<std::string>();
			if (format && (*format == "gltf2" || *format == "glb2") &&
			    HasFields({{"asset", Type::Table}, {"scenes", Type::Array},
			               {"nodes", Type::Array}, {"meshes", Type::Array}})) {
				return "models";
			}
		}
		if (HasFields({{"modules", Type::Array}, {"entry_points", Type::Array}, {"options", Type::Table}})) {
			return "shaders";
		}
		if (HasFields({{"joint_count", Type::Integer}, {"duration", Type::Number},
		               {"key_offsets", Type::String}, {"keys", Type::String}}) ||
		    HasFields({{"joint_count", Type::Integer}, {"names", Type::Array}, {"parents", Type::String},
		               {"rest_pose", Type::String}, {"inverse_bind_matrices", Type::String}}) ||
		    HasFields({{"joint_indices", Type::String}, {"joint_weights", Type::String}})) {
			return "animations";
		}
		return "tables";
	}

	/** @brief Derives the ZIP data entry from the asset's name and encoded value. */
	inline std::string AssetDataMember(std::string_view name, Value const& value) {
		std::string member{s_asset_data_prefix};
		member.append(AssetDataDirectory(value));
		member.push_back('/');
		member.append(AssetMemberStem(name));
		member.append(".cbor");
		return member;
	}

	/** @brief Associates an EnTT entity with its unique name within an asset package. */
	struct AssetRegistration {
		static constexpr std::size_t page_size = 16;
		AssetEntity package;
		std::string name;
		bool pending = true;
	};

	/** @brief Stores one published value and its executable code directly in the asset component pool. */
	struct AssetData {
		static constexpr std::size_t page_size = 16;
		Value value;
		std::optional<scripting::RuntimeFunctions> script;
		std::mutex mutex; ///< Serializes operations on this asset's value and script instance.
		/** @brief Resolves a named table field or the `value` field of a scalar result.
		 * @note The caller must hold mutex.
		 */
		Value const& RequireProperty(std::string_view name) const {
			if (auto const* entries =
			        value.GetIf<std::vector<ScriptTableEntry>>()) {
				for (auto const& entry : *entries) {
					auto const* key = std::get_if<std::string>(&entry.key);
					if (key && *key == name) {
						return entry.value;
					}
				}
			} else if (name == "value") {
				return value;
			}
			throw std::out_of_range{"Asset property does not exist"};
		}
		/** @brief Resolves a mutable named table field or scalar `value` field.
		 * @note The caller must hold mutex.
		 */
		Value& RequireProperty(std::string_view name) {
			if (auto* entries = value.GetIf<std::vector<ScriptTableEntry>>()) {
				for (auto& entry : *entries) {
					auto const* key = std::get_if<std::string>(&entry.key);
					if (key && *key == name) {
						return entry.value;
					}
				}
			} else if (name == "value") {
				return value;
			}
			throw std::out_of_range{"Asset property does not exist"};
		}

		/** @brief Copies and replaces a property under the caller's asset lock. */
		void SetProperty(std::string_view name, Value const& replacement) {
			auto& property = RequireProperty(name);
			Value copy{replacement};
			property = std::move(copy);
		}

		/** @brief Invokes the loaded script under the caller's asset lock. */
		std::vector<Value> Invoke(
		    std::string_view function,
		    std::span<Value const> arguments,
		    AssetPackageData const* package
		) {
			if (!script) {
				throw std::logic_error{"Asset has no loaded runtime script"};
			}
			return script->Invoke(function, arguments, package);
		}
	};

} // namespace fyuu_engine

