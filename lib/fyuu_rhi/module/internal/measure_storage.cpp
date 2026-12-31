module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <limits>

#include <array>

#include <charconv>
#endif // !defined(__cpp_lib_modules)
module fyuu_rhi:measure_storage;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

namespace fyuu_rhi::details {
	/** @brief Encodes one handle's target ABI in its defining translation unit. */
	template <class T, std::size_t N>
	consteval auto EncodeStorageLayout(char const (&name)[N]) {
		constexpr char prefix[] = "FYUU_RHI_LAYOUT:";
		constexpr auto width = std::numeric_limits<std::size_t>::digits10 + 1;
		std::array<char, sizeof(prefix) + N + 2 * width + 1> record{};
		auto* cursor = record.data();
		for (auto ch : prefix) {
			if (ch != '\0') {
				*cursor++ = ch;
			}
		}
		for (auto ch : name) {
			if (ch != '\0') {
				*cursor++ = ch;
			}
		}
		for (auto value : std::array{sizeof(T), alignof(T)}) {
			*cursor++ = ':';
			cursor = std::to_chars(cursor, cursor + width, value).ptr;
		}
		*cursor = '!';
		return record;
	}
} // namespace fyuu_rhi::details
