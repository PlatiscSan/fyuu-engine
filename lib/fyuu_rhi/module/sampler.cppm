module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <limits>

#include <cstdint>

#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:sampler;
import plastic;
import :native_operations;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;

export namespace fyuu_rhi {
	enum class AddressMode : std::uint8_t {
		Unknown = 0,
		ClampToEdge,
		Repeat,
		MirroredRepeat,
	};

	enum class FilterMode : std::uint8_t {
		Unknown = 0,
		Nearest,
		Linear,
	};

	enum class MipmapFilterMode : std::uint8_t {
		Unknown = 0,
		Nearest,
		Linear,
	};

	enum class CompareFunction : std::uint8_t {
		Unknown = 0,
		Never,
		Less,
		Equal,
		LessEqual,
		Greater,
		NotEqual,
		GreaterEqual,
		Always,
	};

	/**
	 * \~english
	 * Immutable filtering, addressing, comparison, anisotropy, and LOD state.
	 * \~chinese
	 * 不可变的过滤、寻址、比较、各向异性和细节层级状态。
	 * \~
	 */
	struct SamplerDescriptor {
		AddressMode address_mode_u = AddressMode::Unknown;
		AddressMode address_mode_v = AddressMode::Unknown;
		AddressMode address_mode_w = AddressMode::Unknown;
		FilterMode mag_filter = FilterMode::Unknown;
		FilterMode min_filter = FilterMode::Unknown;
		MipmapFilterMode mipmap_filter = MipmapFilterMode::Unknown;
		std::uint8_t max_anisotropy = 1u; // 1 means no anisotropic filtering
		CompareFunction compare_function = CompareFunction::Unknown;
		float min_lod = 0.0f;
		float max_lod = std::numeric_limits<float>::max();
	};

	/**
	 * \~english
	 * @brief Move-only owner of immutable texture-sampling state.
	 * \~chinese
	 * @brief 持有不可变纹理采样状态，仅可移动。
	 * \~
	 */
	class Sampler {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct SamplerImplementation, 64u>;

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
		Sampler() noexcept;

		explicit Sampler(ImplementationStorage&& impl) noexcept;

		Sampler(Sampler const&) = delete;
		Sampler& operator=(Sampler const&) = delete;
		Sampler(Sampler&& other) noexcept;
		Sampler& operator=(Sampler&& other) noexcept;
		~Sampler() noexcept;

		explicit operator bool() const noexcept {
			return static_cast<bool>(m_impl);
		}
	};

} // namespace fyuu_rhi
