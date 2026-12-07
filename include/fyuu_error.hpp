#pragma once
/** @file fyuu_error.hpp
 * @brief C++ exception translation helpers for C ABI implementations.
 */
#include <utility>

#include <functional>

#include <type_traits>

#include <string_view>

#include <concepts>

#include "fyuu_types.h"

namespace fyuu_engine {
	/** @brief Copies UTF-8 diagnostic text into caller storage without allocation. */
	void WriteError(Fyuu_ErrorBuffer* error, std::string_view message) noexcept;

	/** @brief Converts the currently handled exception to a C result and diagnostic.
	 * @note Call only from an active exception handler. Derived exception types precede their bases.
	 */
	Fyuu_Result TranslateCurrentException(Fyuu_ErrorBuffer* error) noexcept;

	/** @brief Invokes a C ABI operation and translates failures without letting exceptions escape.
	 * @param error Optional caller-owned diagnostic buffer, cleared before invocation.
	 * @param Operation Callable returning Fyuu_Result.
	 * @return The operation result or the classified exception result.
	 */
	template <class Callable>
	    requires std::invocable<Callable> &&
	    std::same_as<std::invoke_result_t<Callable>, Fyuu_Result>
	Fyuu_Result GuardErrors(Fyuu_ErrorBuffer* error, Callable&& Operation) noexcept {
		WriteError(error, {});
		if (error && !error->data && error->capacity) {
			WriteError(error, "Error buffer is null with nonzero capacity");
			return FYUU_RESULT_INVALID_ARGUMENT;
		}
		try {
			return std::invoke(std::forward<Callable>(Operation));
		} catch (...) {
			return TranslateCurrentException(error);
		}
	}
} // namespace fyuu_engine
