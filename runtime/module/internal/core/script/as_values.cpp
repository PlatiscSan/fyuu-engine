module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <cstring>
#include <string>

#include <cmath>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <variant>

#include <string_view>

#include <span>

#include <bit>
#endif

#include <angelscript.h>
#include <scriptany/scriptany.h>
#include <scriptarray/scriptarray.h>
#include <scriptdictionary/scriptdictionary.h>

module fyuu_engine:as_values;
#if defined(__cpp_lib_modules)
import std;
#endif
import :script_values;

namespace fyuu_engine::scripting {
	/** @brief Releases an SDK object through the engine that created it.
	 * @note Engine and type metadata are borrowed until destruction. The caller holds the
	 * Runtime compiler lock while creating, inspecting and releasing these objects.
	 */
	struct AngelScriptObjectDeleter {
		asIScriptEngine* engine;
		asITypeInfo* type;

		void operator()(void* object) const noexcept {
			engine->ReleaseScriptObject(object, type);
		}
	};

	/** @brief Owns the SDK allocation needed for a prepared object argument, without a heap wrapper. */
	using AngelScriptObject = std::unique_ptr<void, AngelScriptObjectDeleter>;

	/** @brief Retains native argument storage until the execution context has released its references. */
	using AngelScriptArgument =
	    std::variant<asBYTE, asWORD, asDWORD, asQWORD, float, double, AngelScriptObject>;
} // namespace fyuu_engine::scripting

namespace {
	constexpr std::size_t s_max_object_depth = 128;

	/** @brief Identifies builtin numeric and boolean values without accepting enums. */
	bool IsScalar(int type) noexcept {
		return type >= asTYPEID_BOOL && type <= asTYPEID_DOUBLE;
	}

	/** @brief Rejects user classes, unsupported templates and excessive recursive array types. */
	asITypeInfo* RequireValueType(asIScriptEngine* engine, int type, std::size_t depth = 0) {
		if (IsScalar(type)) {
			return nullptr;
		}
		if (depth >= s_max_object_depth) {
			throw std::length_error{"AngelScript value type nesting exceeds 128 levels"};
		}
		auto* info = engine->GetTypeInfoById(type);
		if (!info || std::string_view{info->GetNamespace()} != "") {
			throw std::invalid_argument{"AngelScript boundary supports only builtin values and "
			                            "registered standard containers"};
		}
		std::string_view const name{info->GetName()};
		if (name == "string" || name == "dictionary" || name == "any") {
			return info;
		}
		if (name == "array" && info->GetSubTypeCount() == 1) {
			RequireValueType(engine, info->GetSubTypeId(), depth + 1);
			return info;
		}
		throw std::invalid_argument{
		    "AngelScript boundary does not transport enums, custom objects or function handles"
		};
	}

	/** @brief Reads unaligned SDK scalar storage without violating aliasing rules. */
	template <class Value> Value ReadBits(void const* address) {
		Value value;
		std::memcpy(&value, address, sizeof(value));
		return value;
	}

	/** @brief Converts unsigned results only when the host's signed representation can hold them. */
	template <class Value> fyuu_engine::Value ReadInteger(void const* address) {
		auto const value = ReadBits<Value>(address);
		if (!std::in_range<std::int64_t>(value)) {
			throw std::out_of_range{
			    "AngelScript integer result exceeds the Value int64 range"
			};
		}
		return {static_cast<std::int64_t>(value)};
	}

	/** @brief Packs one strictly typed host integer into the declared SDK argument representation. */
	template <class Target, class Packed>
	Packed PackInteger(fyuu_engine::Value const& value) {
		auto const* integer = value.GetIf<std::int64_t>();
		if (!integer) {
			throw std::invalid_argument{
			    "AngelScript integer input requires an integer Value"
			};
		}
		if (!std::in_range<Target>(*integer)) {
			throw std::out_of_range{"AngelScript integer input is outside the declared range"};
		}
		return static_cast<Packed>(*integer);
	}

	/** @brief Performs scalar conversion before any user code or module initializer executes. */
	fyuu_engine::scripting::AngelScriptArgument PrepareScalar(
	    int type,
	    fyuu_engine::Value const& value
	) {
		switch (type) {
			case asTYPEID_BOOL:
				if (auto const* boolean = value.GetIf<bool>()) {
					return static_cast<asBYTE>(*boolean);
				}
				throw std::invalid_argument{
				    "AngelScript bool input requires a boolean Value"
				};
			case asTYPEID_INT8:
				return PackInteger<std::int8_t, asBYTE>(value);
			case asTYPEID_INT16:
				return PackInteger<std::int16_t, asWORD>(value);
			case asTYPEID_INT32:
				return PackInteger<std::int32_t, asDWORD>(value);
			case asTYPEID_INT64:
				return PackInteger<std::int64_t, asQWORD>(value);
			case asTYPEID_UINT8:
				return PackInteger<std::uint8_t, asBYTE>(value);
			case asTYPEID_UINT16:
				return PackInteger<std::uint16_t, asWORD>(value);
			case asTYPEID_UINT32:
				return PackInteger<std::uint32_t, asDWORD>(value);
			case asTYPEID_UINT64:
				return PackInteger<std::uint64_t, asQWORD>(value);
			case asTYPEID_FLOAT:
			case asTYPEID_DOUBLE: {
				auto const* number = value.GetIf<double>();
				if (!number || !std::isfinite(*number)) {
					throw std::invalid_argument{
					    "AngelScript floating input requires a finite double Value"
					};
				}
				if (type == asTYPEID_FLOAT) {
					if (std::abs(*number) > std::numeric_limits<float>::max()) {
						throw std::out_of_range{"AngelScript floating input overflows float"};
					}
					return static_cast<float>(*number);
				}
				return *number;
			}
			default:
				throw std::invalid_argument{"Unsupported AngelScript scalar input type"};
		}
	}

	/** @brief Selects a canonical standard type for a value inside dictionary or any. */
	int StoredType(asIScriptEngine* engine, fyuu_engine::Value const& value) {
		using Type = fyuu_engine::Value::Type;
		switch (value.GetType()) {
			case Type::Null:
				return engine->GetTypeIdByDecl("any@");
			case Type::Boolean:
				return asTYPEID_BOOL;
			case Type::Integer:
				return asTYPEID_INT64;
			case Type::Number:
				return asTYPEID_DOUBLE;
			case Type::String:
				return engine->GetTypeIdByDecl("string");
			case Type::Table:
				return engine->GetTypeIdByDecl("dictionary@");
			case Type::Array:
				return engine->GetTypeIdByDecl("array<any>@");
			default:
				throw std::invalid_argument{"Script value has no active alternative"};
		}
	}

	/** @brief Creates standard SDK objects only; no user script constructors are called. */
	fyuu_engine::scripting::AngelScriptObject BuildObject(
	    asIScriptEngine* engine,
	    int type,
	    fyuu_engine::Value const& value,
	    std::size_t depth
	);

	/** @brief Copies a value into an existing SDK container while temporary native owners remain alive.
	 * @note Store receives either scalar storage, an object, or the address of a handle according
	 * to the SDK's variable-type contract. Container operations acquire their own references.
	 */
	template <class Store>
	void StoreValue(
	    asIScriptEngine* engine,
	    int type,
	    fyuu_engine::Value const& value,
	    std::size_t depth,
	    Store const& StoreItem
	) {
		if (IsScalar(type)) {
			auto scalar = PrepareScalar(type, value);
			std::visit(
			    [&](auto& bits) {
				    using Value = std::remove_cvref_t<decltype(bits)>;
				    if constexpr (std::is_arithmetic_v<Value>) {
					    StoreItem(&bits, type);
				    }
			    },
			    scalar
			);
			return;
		}
		auto object = BuildObject(engine, type, value, depth);
		if ((type & asTYPEID_OBJHANDLE) != 0) {
			auto* handle = object.get();
			StoreItem(&handle, type);
		} else {
			StoreItem(object.get(), type);
		}
	}

	/** @brief Fills newly allocated SDK storage without copying reference-container values again. */
	void FillObject(
	    asIScriptEngine* engine,
	    int type,
	    void* object,
	    fyuu_engine::Value const& value,
	    std::size_t depth
	) {
		auto* info = RequireValueType(engine, type);
		if (!info || !object || value.GetType() == fyuu_engine::Value::Type::Invalid) {
			throw std::invalid_argument{"AngelScript object input has invalid storage or value"};
		}
		std::string_view const name{info->GetName()};
		if (name != "string" && depth >= s_max_object_depth) {
			throw std::length_error{"AngelScript object nesting exceeds 128 levels"};
		}
		if (name == "array") {
			auto const* values = value.GetIf<std::vector<fyuu_engine::Value>>();
			if (!values) {
				throw std::invalid_argument{
				    "AngelScript array input requires an explicit Value array"
				};
			}
			if (!std::in_range<asUINT>(values->size())) {
				throw std::length_error{
				    "AngelScript array input exceeds the SDK element-count range"
				};
			}
			auto* array = static_cast<CScriptArray*>(object);
			array->Resize(static_cast<asUINT>(values->size()));
			if (array->GetSize() != values->size()) {
				throw std::runtime_error{"AngelScript could not allocate the complete input array"};
			}
			auto const element_type = array->GetElementTypeId();
			for (asUINT index = 0; index < array->GetSize(); ++index) {
				auto* element = array->At(index);
				if (!element) {
					throw std::bad_alloc{};
				}
				if ((element_type & asTYPEID_MASK_OBJECT) && !(element_type & asTYPEID_OBJHANDLE)) {
					FillObject(engine, element_type, element, (*values)[index], depth + 1);
				} else {
					StoreValue(
					    engine,
					    element_type,
					    (*values)[index],
					    depth + 1,
					    [array, index](void* address, int) {
						    array->SetValue(index, address);
					    }
					);
				}
			}
		} else if (name == "string") {
			auto const* text = value.GetIf<std::string>();
			if (!text) {
				throw std::invalid_argument{
				    "AngelScript string input requires a string Value"
				};
			}
			if (!std::in_range<asUINT>(text->size())) {
				throw std::length_error{
				    "AngelScript string input exceeds the standard string length range"
				};
			}
			*static_cast<std::string*>(object) = *text;
		} else if (name == "dictionary") {
			auto const* entries =
			    value.GetIf<std::vector<fyuu_engine::ScriptTableEntry>>();
			if (!entries) {
				throw std::invalid_argument{
				    "AngelScript dictionary input requires Value entries"
				};
			}
			auto* dictionary = static_cast<CScriptDictionary*>(object);
			for (auto const& entry : *entries) {
				auto const* key = std::get_if<std::string>(&entry.key);
				if (!key || dictionary->Exists(*key)) {
					throw std::invalid_argument{
					    "AngelScript dictionary keys must be unique strings"
					};
				}
				StoreValue(
				    engine,
				    StoredType(engine, entry.value),
				    entry.value,
				    depth + 1,
				    [dictionary, key](void* address, int stored_type) {
					    dictionary->Set(*key, address, stored_type);
				    }
				);
				/** @brief SDK Set does not return a failed string-copy status; its stored object must exist. */
				if (entry.value.GetType() == fyuu_engine::Value::Type::String) {
					auto const stored = dictionary->find(*key);
					if (stored == dictionary->end() || !stored.GetAddressOfValue()) {
						throw std::bad_alloc{};
					}
				}
			}
		} else if (name == "any" && value.GetType() != fyuu_engine::Value::Type::Null) {
			auto* any = static_cast<CScriptAny*>(object);
			StoreValue(
			    engine,
			    StoredType(engine, value),
			    value,
			    depth + 1,
			    [any](void* address, int stored_type) {
				    any->Store(address, stored_type);
			    }
			);
			/** @brief Retrieve ignores an invalid string source; a different initial value detects this even for empty strings. */
			if (auto const* text = value.GetIf<std::string>()) {
				std::string check = text->empty() ? std::string(1, '\0') : std::string{};
				if (!any->Retrieve(&check, engine->GetTypeIdByDecl("string")) || check != *text) {
					throw std::runtime_error{"AngelScript could not copy a string into any"};
				}
			}
		}
	}

	fyuu_engine::scripting::AngelScriptObject BuildObject(
	    asIScriptEngine* engine,
	    int type,
	    fyuu_engine::Value const& value,
	    std::size_t depth
	) {
		auto* info = RequireValueType(engine, type);
		if (!info) {
			throw std::invalid_argument{"AngelScript object input requires an object type"};
		}
		if (value.GetType() == fyuu_engine::Value::Type::Null && (type & asTYPEID_OBJHANDLE)) {
			return {nullptr, {engine, info}};
		}
		/** @brief These SDK types require their registered factories; the owner adds no heap allocation of its own. */
		fyuu_engine::scripting::AngelScriptObject object{
		    engine->CreateScriptObject(info),
		    {engine, info}
		};
		if (!object) {
			throw std::bad_alloc{};
		}
		FillObject(engine, type, object.get(), value, depth);
		return object;
	}

	/** @brief Copies primitive storage, preserving integer ranges and rejecting nonfinite numbers. */
	fyuu_engine::Value ReadScalar(int type, void const* address) {
		switch (type) {
			case asTYPEID_BOOL:
				return {ReadBits<asBYTE>(address) != 0};
			case asTYPEID_INT8:
				return ReadInteger<std::int8_t>(address);
			case asTYPEID_INT16:
				return ReadInteger<std::int16_t>(address);
			case asTYPEID_INT32:
				return ReadInteger<std::int32_t>(address);
			case asTYPEID_INT64:
				return ReadInteger<std::int64_t>(address);
			case asTYPEID_UINT8:
				return ReadInteger<std::uint8_t>(address);
			case asTYPEID_UINT16:
				return ReadInteger<std::uint16_t>(address);
			case asTYPEID_UINT32:
				return ReadInteger<std::uint32_t>(address);
			case asTYPEID_UINT64:
				return ReadInteger<std::uint64_t>(address);
			case asTYPEID_FLOAT:
			case asTYPEID_DOUBLE: {
				auto const number = type == asTYPEID_FLOAT ?
				    static_cast<double>(ReadBits<float>(address)) :
				    ReadBits<double>(address);
				if (!std::isfinite(number)) {
					throw std::out_of_range{"AngelScript result contains a nonfinite number"};
				}
				return {number};
			}
			default:
				throw std::invalid_argument{"Unsupported AngelScript scalar result type"};
		}
	}

	/** @brief Copies a stored value; handle slots are dereferenced once, object values are not. */
	fyuu_engine::Value ReadStored(
	    asIScriptEngine* engine,
	    int type,
	    void const* address,
	    std::span<void const*> ancestors,
	    std::size_t depth
	);

	/** @brief Unboxes standard any values through the SDK's public retrieval contract. */
	fyuu_engine::Value ReadAny(
	    asIScriptEngine* engine,
	    CScriptAny const* any,
	    std::span<void const*> ancestors,
	    std::size_t depth
	) {
		auto const type = any->GetTypeId();
		if (type == asTYPEID_VOID) {
			return {};
		}
		auto* info = RequireValueType(engine, type);
		if (!info) {
			if (type == asTYPEID_BOOL) {
				asBYTE value = 0;
				if (any->Retrieve(&value, type)) {
					return {value != 0};
				}
			} else if (type == asTYPEID_INT64) {
				asINT64 value = 0;
				if (any->Retrieve(&value, type)) {
					return {static_cast<std::int64_t>(value)};
				}
			} else if (type == asTYPEID_DOUBLE) {
				double value = 0;
				if (any->Retrieve(&value, type) && std::isfinite(value)) {
					return {value};
				}
			}
			throw std::invalid_argument{
			    "AngelScript any contains an unsupported or nonfinite scalar"
			};
		}
		if (std::string_view{info->GetName()} == "string") {
			/** @brief SDK Retrieve can report success for null internal string storage. Different initial values distinguish that failure without accessing private state. */
			std::string value;
			std::string verification(1, '\0');
			if (!any->Retrieve(&value, info->GetTypeId()) ||
			    !any->Retrieve(&verification, info->GetTypeId()) || value != verification) {
				throw std::runtime_error{"AngelScript could not copy a string from any"};
			}
			return {std::move(value)};
		}
		void* reference = nullptr;
		auto const retrieved = any->Retrieve(&reference, type | asTYPEID_OBJHANDLE);
		/** @brief Retrieve acquires an SDK reference; this owner releases it even if recursive decoding fails. */
		fyuu_engine::scripting::AngelScriptObject object{reference, {engine, info}};
		if (!retrieved && !(type & asTYPEID_OBJHANDLE)) {
			throw std::runtime_error{"AngelScript could not retrieve an object from any"};
		}
		return ReadStored(engine, type | asTYPEID_OBJHANDLE, &reference, ancestors, depth);
	}

	fyuu_engine::Value ReadStored(
	    asIScriptEngine* engine,
	    int type,
	    void const* address,
	    std::span<void const*> ancestors,
	    std::size_t depth
	) {
		if (type == asTYPEID_VOID) {
			return {};
		}
		auto* info = RequireValueType(engine, type);
		if (!address) {
			throw std::runtime_error{"AngelScript value storage is null"};
		}
		if (!info) {
			return ReadScalar(type, address);
		}
		if (type & asTYPEID_OBJHANDLE) {
			address = ReadBits<void const*>(address);
			if (!address) {
				return {};
			}
		}
		std::string_view const name{info->GetName()};
		if (name == "string") {
			return {std::string_view{*static_cast<std::string const*>(address)}};
		}
		if (depth >= s_max_object_depth) {
			throw std::length_error{"AngelScript result nesting exceeds 128 levels"};
		}
		for (std::size_t index = 0; index < depth; ++index) {
			if (ancestors[index] == address) {
				throw std::invalid_argument{"AngelScript result contains a container cycle"};
			}
		}
		ancestors[depth] = address;
		if (name == "any") {
			return ReadAny(engine, static_cast<CScriptAny const*>(address), ancestors, depth + 1);
		}
		if (name == "array") {
			auto const* array = static_cast<CScriptArray const*>(address);
			std::vector<fyuu_engine::Value> values;
			values.reserve(array->GetSize());
			for (asUINT index = 0; index < array->GetSize(); ++index) {
				values.push_back(ReadStored(
				    engine,
				    array->GetElementTypeId(),
				    array->At(index),
				    ancestors,
				    depth + 1
				));
			}
			return {std::move(values)};
		}
		auto const* dictionary = static_cast<CScriptDictionary const*>(address);
		std::vector<fyuu_engine::ScriptTableEntry> entries;
		entries.reserve(dictionary->GetSize());
		for (auto iterator = dictionary->begin(); iterator != dictionary->end(); ++iterator) {
			entries.push_back(
			    {iterator.GetKey(),
				 ReadStored(
			         engine,
			         iterator.GetTypeId(),
			         iterator.GetAddressOfValue(),
			         ancestors,
			         depth + 1
			     )}
			);
		}
		return {std::move(entries)};
	}
} // namespace

namespace fyuu_engine::scripting {
	/** @brief Restricts the call boundary to ordinary values and const object input references.
	 * @note Out/inout parameters, primitive references and borrowed return references are rejected.
	 */
	void ValidateAngelScriptValueType(
	    asIScriptEngine* engine,
	    int type,
	    asDWORD flags,
	    bool return_value
	) {
		auto const reference = flags & asTM_INOUTREF;
		if (reference != asTM_NONE &&
		    (return_value || reference != asTM_INREF || !(flags & asTM_CONST) ||
		     !(type & asTYPEID_MASK_OBJECT) || (type & asTYPEID_OBJHANDLE))) {
			throw std::invalid_argument{
			    "AngelScript boundary accepts const object &in references, not handle references"
			};
		}
		if (return_value && type == asTYPEID_VOID) {
			return;
		}
		auto* info = RequireValueType(engine, type);
		/** @brief Reference containers use handles or const references, avoiding SDK value-copy paths that discard nested copy failures. */
		if (!return_value && info && (info->GetFlags() & asOBJ_REF) &&
		    !(type & asTYPEID_OBJHANDLE) && reference == asTM_NONE) {
			throw std::invalid_argument{"AngelScript container inputs require an object handle or "
			                            "const object &in reference"};
		}
	}

	/** @brief Creates all native input storage before running module initializers or user functions.
	 * @note Hold the compiler lock until native inputs and the execution context are destroyed.
	 */
	AngelScriptArgument PrepareAngelScriptArgument(
	    asIScriptEngine* engine,
	    int type,
	    Value const& value
	) {
		if (IsScalar(type)) {
			return PrepareScalar(type, value);
		}
		return BuildObject(engine, type, value, 0);
	}

	/** @brief Copies a borrowed standard object into an owned value while retaining no SDK references. */
	Value ReadAngelScriptObject(asIScriptEngine* engine, int type, void const* object) {
		if (IsScalar(type)) {
			throw std::invalid_argument{"An object argument cannot use a scalar SDK type"};
		}
		std::array<void const*, s_max_object_depth> ancestors{};
		return ReadStored(
		    engine,
		    type,
		    (type & asTYPEID_OBJHANDLE) ? &object : object,
		    ancestors,
		    0
		);
	}

	/** @brief Copies an ordinary value from AngelScript container storage. */
	Value ReadAngelScriptStoredValue(asIScriptEngine* engine, int type, void const* address) {
		std::array<void const*, s_max_object_depth> ancestors{};
		return ReadStored(engine, type, address, ancestors, 0u);
	}

	/** @brief Copies a complete result before its context is released, without exporting SDK objects.
	 * @note Containers and any wrappers are cycle-checked and bounded to 128 recursive objects.
	 */
	Value ReadAngelScriptResult(asIScriptContext* context, int type) {
		if (type == asTYPEID_VOID) {
			return {};
		}
		if (IsScalar(type)) {
			switch (type) {
				case asTYPEID_BOOL:
					return {context->GetReturnByte() != 0};
				case asTYPEID_INT8:
					return {static_cast<std::int64_t>(
					    std::bit_cast<std::int8_t>(context->GetReturnByte())
					)};
				case asTYPEID_INT16:
					return {static_cast<std::int64_t>(
					    std::bit_cast<std::int16_t>(context->GetReturnWord())
					)};
				case asTYPEID_INT32:
					return {static_cast<std::int64_t>(
					    std::bit_cast<std::int32_t>(context->GetReturnDWord())
					)};
				case asTYPEID_INT64:
					return {std::bit_cast<std::int64_t>(context->GetReturnQWord())};
				case asTYPEID_UINT8:
					return {static_cast<std::int64_t>(context->GetReturnByte())};
				case asTYPEID_UINT16:
					return {static_cast<std::int64_t>(context->GetReturnWord())};
				case asTYPEID_UINT32:
					return {static_cast<std::int64_t>(context->GetReturnDWord())};
				case asTYPEID_UINT64: {
					auto const result = context->GetReturnQWord();
					if (!std::in_range<std::int64_t>(result)) {
						throw std::out_of_range{
						    "AngelScript uint64 result exceeds the Value int64 range"
						};
					}
					return {static_cast<std::int64_t>(result)};
				}
				default: {
					auto const result = type == asTYPEID_FLOAT ?
					    static_cast<double>(context->GetReturnFloat()) :
					    context->GetReturnDouble();
					if (!std::isfinite(result)) {
						throw std::out_of_range{"AngelScript returned a nonfinite number"};
					}
					return {result};
				}
			}
		}
		return ReadAngelScriptObject(context->GetEngine(), type, context->GetReturnObject());
	}
} // namespace fyuu_engine::scripting
