#pragma once
/** @file fyuu_async.hpp
 * \~english
 * @brief C++ asynchronous completion helpers for C ABI implementations.
 * \~chinese
 * @brief C ABI 实现使用的 C++ 异步完成辅助接口。
 * \~
 */
#include <exception>
#include <memory>
#include <utility>

#include <variant>

#include <concepts>

#include <coroutine>
#include <boost/scope/scope_fail.hpp>

namespace fyuu_engine {
	/**
	 * \~english
	 * @brief Shares result consumption state across typed C operations.
	 * @note Destroy through the concrete operation type; this base does not own the result or callback.
	 * \~chinese
	 * @brief 在类型化 C 操作间共享结果消费状态。
	 * @note 通过具体操作类型销毁对象。此基类不持有结果或回调。
	 * \~
	 */
	struct COperation {
		bool consumed = false;
		void* user_data = nullptr;
	};
	/**
	 * \~english
	 * @brief Requires an initially empty variant with one movable value and one exception branch.
	 * \~chinese
	 * @brief 要求一个初始为空的 variant，含一个可移动值和一个异常分支。
	 * \~
	 */
	template <class Result>
	concept COperationResult = requires {
		typename std::variant_size<Result>::type;
	} && (std::variant_size_v<Result> == 3) &&
	    std::same_as<std::variant_alternative_t<0, Result>, std::monostate> &&
	    std::same_as<std::variant_alternative_t<2, Result>, std::exception_ptr> &&
	    std::move_constructible<std::variant_alternative_t<1, Result>> &&
	    (!std::same_as<std::variant_alternative_t<1, Result>, std::monostate>) &&
	    (!std::same_as<std::variant_alternative_t<1, Result>, std::exception_ptr>);
	/**
	 * \~english
	 * @brief Requires typed result storage and a non-throwing typed completion callback.
	 * \~chinese
	 * @brief 要求类型化结果存储，以及不会抛出异常的类型化完成回调。
	 * \~
	 */
	template <class Operation>
	concept COperationType = std::derived_from<Operation, COperation> &&
	    std::default_initializable<Operation> &&
	    requires(Operation& operation, Operation* pointer, std::exception_ptr failure) {
		    requires COperationResult<decltype(operation.result)>;
		    { operation.Complete(pointer, operation.user_data) } noexcept -> std::same_as<void>;
		    operation.result.template emplace<std::exception_ptr>(std::move(failure));
	    };
	/**
	 * \~english
	 * @brief Runs a C completion bridge whose coroutine frame retires after notification.
	 * \~chinese
	 * @brief 运行 C 完成桥接协程，通知后释放协程帧。
	 * \~
	 */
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
	/**
	 * \~english
	 * @brief Stores the native outcome and transfers its operation through one C notification.
	 * @note The callback may destroy operation. No member is accessed after notification.
	 * \~chinese
	 * @brief 保存原生操作结果，通过一次 C 通知转移操作对象。
	 * @note 回调可销毁 operation。通知后不再访问其成员。
	 * \~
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
	/**
	 * \~english
	 * @brief Starts an operation and transfers its handle exclusively through completion.
	 * @note Operation owns its result and typed callback. The awaitable is retained by the coroutine frame.
	 * \~chinese
	 * @brief 启动操作，仅通过完成通知转移其句柄。
	 * @note Operation 持有结果和类型化回调。协程帧保留等待对象。
	 * \~
	 */
	template <COperationType Operation, class Awaitable>
	void StartCOperation(Awaitable request, decltype(Operation::Complete) Complete, void* user_data) {
		auto* operation = new Operation{};
		/**
		 * \~english
		 * @brief The C ABI transfers an opaque allocation; this guard reclaims it if startup fails before delivery.
		 * \~chinese
		 * @brief C ABI 转移一块不透明分配内存。如果在交付前启动失败，此守卫回收该内存。
		 * \~
		 */
		boost::scope::scope_fail Rollback{[operation]() noexcept {
			std::default_delete<Operation>{}(operation);
		}};
		operation->Complete = Complete;
		operation->user_data = user_data;
		AwaitCOperation(operation, std::move(request));
	}
} // namespace fyuu_engine
