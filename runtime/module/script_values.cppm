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

	/**
	 * \~english
	 * @brief Owns a scalar, string, table or array independently of its execution environment.
	 * \~chinese
	 * @brief 独立于执行环境持有标量、字符串、表或数组。
	 * \~
	 */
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
		/**
		 * \~english
		 * @brief Identifies the stored kind independently of its underlying representation.
		 * \~chinese
		 * @brief 标识所存值的类型，与底层表示无关。
		 * \~
		 */
		enum class Type { Null, Boolean, Integer, Number, String, Table, Array, Invalid };

		/**
		 * \~english
		 * @brief Constructs a null value.
		 * \~chinese
		 * @brief 构造空值。
		 * \~
		 */
		Value() noexcept;
		/**
		 * \~english
		 * @brief Converts nullptr to a null value.
		 * \~chinese
		 * @brief 将 nullptr 转换为空值。
		 * \~
		 */
		Value(std::nullptr_t) noexcept;

		/**
		 * \~english
		 * @brief Preserves booleans and stores other integers as signed 64-bit values.
		 * @throws std::out_of_range If the integer cannot be represented.
		 * \~chinese
		 * @brief 保留布尔类型，其余整数以有符号 64 位值保存。
		 * @throws std::out_of_range 整数超出可表示范围。
		 * \~
		 */
		template <std::integral Integer> Value(Integer number);

		/**
		 * \~english
		 * @brief Stores float and double inputs as doubles.
		 * \~chinese
		 * @brief 将 float 和 double 输入保存为 double。
		 * \~
		 */
		template <class Real>
		    requires(std::same_as<Real, float> || std::same_as<Real, double>)
		Value(Real number) noexcept;

		/**
		 * \~english
		 * @brief Copies the full string view, including embedded null bytes.
		 * \~chinese
		 * @brief 复制整个字符串视图，包括其中的零字节。
		 * \~
		 */
		Value(std::string_view text);

		/**
		 * \~english
		 * @brief Takes ownership of the string.
		 * \~chinese
		 * @brief 接管字符串的所有权。
		 * \~
		 */
		Value(std::string&& text) noexcept;
		/**
		 * \~english
		 * @brief Copies table entries from a contiguous range.
		 * \~chinese
		 * @brief 从连续区间复制表项。
		 * \~
		 */
		Value(std::span<ScriptTableEntry const> entries);
		/**
		 * \~english
		 * @brief Takes ownership of the table.
		 * \~chinese
		 * @brief 接管表的所有权。
		 * \~
		 */
		Value(std::vector<ScriptTableEntry>&& entries) noexcept;
		/**
		 * \~english
		 * @brief Copies array elements from a contiguous range.
		 * \~chinese
		 * @brief 从连续区间复制数组元素。
		 * \~
		 */
		Value(std::span<Value const> elements);
		/**
		 * \~english
		 * @brief Takes ownership of the array.
		 * \~chinese
		 * @brief 接管数组的所有权。
		 * \~
		 */
		Value(std::vector<Value>&& elements) noexcept;

		/**
		 * \~english
		 * @brief Reports the active value type.
		 * \~chinese
		 * @brief 返回当前值的类型。
		 * \~
		 */
		[[nodiscard]] Type GetType() const noexcept;

		/**
		 * \~english
		 * @brief Borrows the requested type from an lvalue, or returns null on a type mismatch.
		 * \~chinese
		 * @brief 从左值借用请求类型的数据。类型不符时返回空指针。
		 * \~
		 */
		template <class T>
		[[nodiscard]] auto GetIf(this auto&& self) noexcept
		    requires std::is_lvalue_reference_v<decltype(self)>
		{
			return std::get_if<T>(&self.m_value);
		}

		/**
		 * \~english
		 * @brief Borrows the requested type from an lvalue or returns it by value from a temporary.
		 * @throws std::invalid_argument If the value has a different type.
		 * \~chinese
		 * @brief 从左值借用请求类型的数据，或从临时对象按值返回。
		 * @throws std::invalid_argument 值的类型不符。
		 * \~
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

	/**
	 * \~english
	 * @brief An integer or string key and its owned value.
	 * @note Keys are unique. Entry order is unspecified. AngelScript dictionaries use string keys.
	 * \~chinese
	 * @brief 一个整数或字符串键及其拥有的值。
	 * @note 键唯一，表项顺序未指定。AngelScript 字典使用字符串键。
	 * \~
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
		/**
		 * \~english
		 * @brief Each entry corresponds to the alternative at the same index.
		 * \~chinese
		 * @brief 各表项与同一索引处的备选类型对应。
		 * \~
		 */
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
