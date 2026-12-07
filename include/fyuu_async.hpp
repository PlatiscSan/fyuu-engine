#pragma once
/** @file fyuu_async.hpp
 * @brief C++ asynchronous completion helpers for C ABI implementations.
 */
#include <exception>
#include <memory>
#include <utility>

#include <variant>

#include <concepts>

#include <coroutine>
#include <boost/scope/scope_fail.hpp>

namespace fyuu_engine {
	/** @brief Shares result consumption state across typed C operations.
	 * @note Destroy through the concrete operation type; this base does not own the result or callback.
	 */
	struct COperation {
		bool consumed = false;
		void* user_data = nullptr;
	};
	/** @brief Requires an initially empty variant with one movable value and one exception branch. */
	template <class Result>
	concept COperationResult = requires {
		typename std::variant_size<Result>::type;
	} && (std::variant_size_v<Result> == 3) &&
	    std::same_as<std::variant_alternative_t<0, Result>, std::monostate> &&
	    std::same_as<std::variant_alternative_t<2, Result>, std::exception_ptr> &&
	    std::move_constructible<std::variant_alternative_t<1, Result>> &&
	    (!std::same_as<std::variant_alternative_t<1, Result>, std::monostate>) &&
	    (!std::same_as<std::variant_alternative_t<1, Result>, std::exception_ptr>);
	/** @brief Requires typed result storage and a non-throwing typed completion callback. */
	template <class Operation>
	concept COperationType = std::derived_from<Operation, COperation> &&
	    std::default_initializable<Operation> &&
	    requires(Operation& operation, Operation* pointer, std::exception_ptr failure) {
		    requires COperationResult<decltype(operation.result)>;
		    { operation.Complete(pointer, operation.user_data) } noexcept -> std::same_as<void>;
		    operation.result.template emplace<std::exception_ptr>(std::move(failure));
	    };
	/** @brief Runs a C completion bridge whose coroutine frame retires after notification. */
	struct CCompletionCoroutine {
		struct promise_type {
			CCompletionCoroutine get_return_object() const noexcept {
				return {};
			}
			std::suspend_never initial_suspend() const noexcept {
				return {};
			}
			std::suspend_never final_suspend() const noexcept {
				return {};
			}
			void return_void() const noexcept {}
			void unhandled_exception() const noexcept {
				std::terminate();
			}
		};
	};
	/** @brief Stores the native outcome and transfers its operation through one C notification.
	 * @note The callback may destroy operation. No member is accessed after notification.
	 */
	template <COperationType Operation, class Awaitable>
	CCompletionCoroutine AwaitCOperation(Operation* operation, Awaitable request) {
		try {
			auto value = co_await std::move(request);
			operation->result.template emplace<decltype(value)>(std::move(value));
		} catch (...) {
			operation->result.template emplace<std::exception_ptr>(std::current_exception());
		}
		auto Complete = operation->Complete;
		auto* data = operation->user_data;
		Complete(operation, data);
	}
	/** @brief Starts an operation and transfers its handle exclusively through completion.
	 * @note Operation owns its result and typed callback. The awaitable is retained by the coroutine frame.
	 */
	template <COperationType Operation, class Awaitable>
	void StartCOperation(Awaitable request, decltype(Operation::Complete) Complete, void* user_data) {
		auto* operation = new Operation{};
		/** @brief The C ABI transfers an opaque allocation; this guard reclaims it if startup fails before delivery. */
		boost::scope::scope_fail Rollback{[operation]() noexcept {
			std::default_delete<Operation>{}(operation);
		}};
		operation->Complete = Complete;
		operation->user_data = user_data;
		AwaitCOperation(operation, std::move(request));
	}
} // namespace fyuu_engine
