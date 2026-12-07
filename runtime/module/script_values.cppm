module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <string>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <variant>

#include <string_view>

#include <concepts>

#include <span>
#endif

export module fyuu_engine:script_values;
#if defined(__cpp_lib_modules)
import std;
#endif

export namespace fyuu_engine {
	struct ScriptTableEntry;

	/** @brief Owns a scalar, string, table or array independently of its execution environment. */
	class Value {
	private:
		std::variant<
		    std::monostate,
		    bool,
		    std::int64_t,
		    double,
		    std::string,
		    std::vector<ScriptTableEntry>,
		    std::vector<Value>>
		    m_value;

	public:
		/** @brief Identifies the stored kind independently of its underlying representation. */
		enum class Type { Null, Boolean, Integer, Number, String, Table, Array, Invalid };

		/** @brief Constructs a null value. */
		Value() noexcept;
		/** @brief Converts nullptr to a null value. */
		Value(std::nullptr_t) noexcept;

		/** @brief Preserves booleans and stores other integers as signed 64-bit values.
		 * @throws std::out_of_range If the integer cannot be represented.
		 */
		template <std::integral Integer> Value(Integer number);

		/** @brief Stores float and double inputs as doubles. */
		template <class Real>
		    requires(std::same_as<Real, float> || std::same_as<Real, double>)
		Value(Real number) noexcept;

		/** @brief Copies the full string view, including embedded null bytes. */
		Value(std::string_view text);

		/** @brief Takes ownership of the string. */
		Value(std::string&& text) noexcept;
		/** @brief Copies table entries from a contiguous range. */
		Value(std::span<ScriptTableEntry const> entries);
		/** @brief Takes ownership of the table. */
		Value(std::vector<ScriptTableEntry>&& entries) noexcept;
		/** @brief Copies array elements from a contiguous range. */
		Value(std::span<Value const> elements);
		/** @brief Takes ownership of the array. */
		Value(std::vector<Value>&& elements) noexcept;

		/** @brief Reports the active value type. */
		[[nodiscard]] Type GetType() const noexcept;

		/** @brief Borrows the requested type from an lvalue, or returns null on a type mismatch. */
		template <class T>
		[[nodiscard]] auto GetIf(this auto&& self) noexcept
		    requires std::is_lvalue_reference_v<decltype(self)>
		{
			return std::get_if<T>(&self.m_value);
		}

		/** @brief Borrows the requested type from an lvalue or returns it by value from a temporary.
		 * @throws std::invalid_argument If the value has a different type.
		 */
		template <class T> [[nodiscard]] decltype(auto) Get(this auto&& self) {
			auto* item = self.template GetIf<T>();
			if (!item) {
				throw std::invalid_argument{"Value does not contain the requested type"};
			}
			if constexpr (std::is_lvalue_reference_v<decltype(self)>) {
				return *item;
			} else {
				return T(std::move(*item));
			}
		}
	};

	/** @brief An integer or string key and its owned value.
	 * @note Keys are unique. Entry order is unspecified. AngelScript dictionaries use string keys.
	 */
	struct ScriptTableEntry {
		std::variant<std::int64_t, std::string> key;
		Value value;
	};

	inline Value::Value() noexcept = default;
	inline Value::Value(std::nullptr_t) noexcept : Value() {
	}

	template <std::integral Integer>
	Value::Value(Integer number) :
	    m_value{[number] {
		    if constexpr (std::same_as<Integer, bool>) {
			    return number;
		    } else {
			    using Range = std::numeric_limits<std::int64_t>;
			    if constexpr (std::numeric_limits<Integer>::digits > Range::digits) {
				    if (number > static_cast<Integer>((Range::max)())) {
					    throw std::out_of_range{"Integer exceeds the Value int64 range"};
				    }
				    if constexpr (std::signed_integral<Integer>) {
					    if (number < static_cast<Integer>((Range::min)())) {
						    throw std::out_of_range{"Integer exceeds the Value int64 range"};
					    }
				    }
			    }
			    return static_cast<std::int64_t>(number);
		    }
	    }()} {
	}

	template <class Real>
	    requires(std::same_as<Real, float> || std::same_as<Real, double>)
	Value::Value(Real number) noexcept : m_value{static_cast<double>(number)} {
	}

	inline Value::Value(std::string_view text) : m_value{std::in_place_type<std::string>, text} {
	}

	inline Value::Value(std::string&& text) noexcept : m_value{std::move(text)} {
	}
	inline Value::Value(std::span<ScriptTableEntry const> entries) :
	    m_value{std::in_place_type<std::vector<ScriptTableEntry>>, entries.begin(), entries.end()} {
	}
	inline Value::Value(std::vector<ScriptTableEntry>&& entries) noexcept :
	    m_value{std::move(entries)} {
	}
	inline Value::Value(std::span<Value const> elements) :
	    m_value{std::in_place_type<std::vector<Value>>, elements.begin(), elements.end()} {
	}
	inline Value::Value(std::vector<Value>&& elements) noexcept : m_value{std::move(elements)} {
	}

	inline Value::Type Value::GetType() const noexcept {
		/** @brief Each entry corresponds to the alternative at the same index. */
		static constexpr Type s_types[]{
		    Type::Null,
		    Type::Boolean,
		    Type::Integer,
		    Type::Number,
		    Type::String,
		    Type::Table,
		    Type::Array
		};
		static_assert(sizeof(s_types) / sizeof(Type) == std::variant_size_v<decltype(m_value)>);
		return m_value.valueless_by_exception() ? Type::Invalid : s_types[m_value.index()];
	}
} // namespace fyuu_engine
