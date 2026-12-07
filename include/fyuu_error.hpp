#pragma once
/** @file fyuu_error.hpp
 * \~english
 * @brief C++ exception translation helpers for C ABI implementations.
 * \~chinese
 * @brief C ABI 实现使用的 C++ 异常转换辅助接口。
 * \~
 */
#include <utility>

#include <functional>

#include <type_traits>

#include <string_view>

#include <concepts>

#include "fyuu_types.h"

namespace fyuu_engine {
	/**
	 * \~english
	 * @brief Copies UTF-8 diagnostic text into caller storage without allocation.
	 * \~chinese
	 * @brief 将 UTF-8 诊断消息复制到调用方存储，无需额外分配。
	 * \~
	 */
	void WriteError(Fyuu_ErrorBuffer* error, std::string_view message) noexcept;

	/**
	 * \~english
	 * @brief Converts the currently handled exception to a C result and diagnostic.
	 * @note Call only from an active exception handler. Derived exception types precede their bases.
	 * \~chinese
	 * @brief 将正在处理的异常转换成 C 结果和诊断消息。
	 * @note 仅从活动的异常处理程序调用。先处理派生异常，再处理其基类。
	 * \~
	 */
	Fyuu_Result TranslateCurrentException(Fyuu_ErrorBuffer* error) noexcept;

	/**
	 * \~english
	 * @brief Invokes a C ABI operation and translates failures without letting exceptions escape.
	 * @param error Optional caller-owned diagnostic buffer, cleared before invocation.
	 * @param Operation Callable returning Fyuu_Result.
	 * @return The operation result or the classified exception result.
	 * \~chinese
	 * @brief 调用 C ABI 操作并转换错误，使异常无法越过 C ABI。
	 * @param error 调用方拥有的可选诊断缓冲区，在调用前清空。
	 * @param Operation 返回 Fyuu_Result 的可调用对象。
	 * @return 操作结果，或按异常类型转换的结果。
	 * \~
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
