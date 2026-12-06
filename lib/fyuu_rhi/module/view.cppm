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
	 * @brief Move-only interpretation of a range within a Resource.
	 *
	 * A View does not replace Resource ownership. Bind both the Resource and View
	 * to a graph when a command needs state transitions as well as a native view.
	 */
	class View {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct ViewImplementation, 224u>;

	private:
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    d3d12::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    metal::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    vulkan::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    opengl::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only descriptor materialization for this backend.
		 * @note Native handle conversion stays inside descriptor validation and native ownership
		 * acquisition. Public object operations cannot perform this backend ABI conversion;
		 * neither storage nor native extraction helpers are made accessible.
		 */
		friend PipelineResourceGroup CreatePipelineResourceGroup(
		    webgpu::Pipeline*, std::uint32_t, std::span<pipeline::ResourceBinding const>
		);
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    d3d12::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    metal::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    vulkan::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
		 */
		friend execution::CompletionToken execution::ExecuteCommands(
		    opengl::CommandSchedulerContext*, execution::CommandExecutionBindings const&
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/**
		 * @brief Authorizes only this backend's complete graph execution operation.
		 * @note This function resolves backend handles, validates the bound graph and retains
		 * required GPU lifetimes. Public object operations cannot encode native commands;
		 * authorizing the executor type or an extraction helper would widen this boundary.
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
