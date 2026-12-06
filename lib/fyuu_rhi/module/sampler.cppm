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

	/// Immutable filtering, addressing, comparison, anisotropy, and LOD state.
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

	/** @brief Move-only owner of immutable texture-sampling state. */
	class Sampler {
	public:
		using ImplementationStorage = plastic::FastPimpl<struct SamplerImplementation, 64u>;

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
