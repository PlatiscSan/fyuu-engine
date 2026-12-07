module;
#include <version>
#if !defined(__cpp_lib_modules)

#include <cstdint>

#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:view;
import plastic;
import :native_operations;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

export namespace fyuu_rhi {
	/**
	 * \~english
	 * @brief Move-only interpretation of a range within a Resource.
	 *
	 * A View does not replace Resource ownership. Bind both the Resource and View
	 * to a graph when a command needs state transitions as well as a native view.
	 * \~chinese
	 * @brief 描述 Resource 中一段范围的仅可移动视图。
	 * 资源的所有权仍由 Resource 持有。当命令同时需要资源状态转换和原生视图时，应将 Resource 和 View 一同绑定到命令图。
	 * \~
	 */
	class View {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct ViewImplementation, 224u>;

	private:
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    d3d12::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    metal::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    vulkan::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    opengl::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 * \~chinese
		 * @brief 仅授权此后端生成原生描述符。
		 * @note 原生句柄转换在描述符校验和获取原生资源所有权时完成。公开操作无法执行此后端的 ABI 转换，也无法访问存储或原生句柄提取函数。
		 * \~
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    webgpu::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    d3d12::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    metal::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    vulkan::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    opengl::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * \~english
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 * \~chinese
		 * @brief 仅授权此后端执行完整命令图。
		 * @note 此函数解析后端句柄、校验已绑定的命令图并保持 GPU 资源存活。原生命令编码权限限制在此函数范围内。
		 * \~
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    webgpu::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);

		ImplementationStorage m_impl;

	public:
		View() noexcept;

		explicit View(ImplementationStorage&& impl) noexcept;

		View(View const&) = delete;
		View& operator=(View const&) = delete;
		View(View&& other) noexcept;
		View& operator=(View&& other) noexcept;
		~View() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}
	};

} // namespace fyuu_rhi
