module;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <variant>
#endif // !defined(__cpp_lib_modules)
#include <glad/gl.h>
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))

module fyuu_rhi:opengl_resource;
#if !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :opengl_shared_handle;
import :core;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :opengl_instance;
import :opengl_logical_device;

namespace fyuu_rhi::opengl {
	struct ResourceHeader {
		LogicalDevice logical_device;
		ResourceFlags flags;
		std::variant<std::size_t, TextureClearValue>
		    metadata; ///< Buffer size or texture clear value.

		GLenum target;

		static void InternalDestroy(ResourceHeader const& header, GLuint resource) noexcept;
	};

	struct ViewHeader {
		LogicalDevice logical_device;
		ResourceFlags flags;
		GLenum target; ///< Distinguishes 1D array views from single-layer 1D views.

		static void InternalDestroy(ViewHeader const& header, GLuint view) noexcept;
	};

	struct SamplerHeader {
		LogicalDevice logical_device;

		static void InternalDestroy(SamplerHeader const& header, GLuint sampler) noexcept;
	};

	class Resource final : public OpenGLSharedHandle<GLuint, ResourceHeader> {
		using Base = OpenGLSharedHandle<GLuint, ResourceHeader>;

	public:
		using Base::Base;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const;

		[[nodiscard]] ResourceFlags GetFlags() const;

		/** @brief Returns the storage target, or zero for buffers. */
		[[nodiscard]] GLenum GetTarget() const;

		[[nodiscard]] std::variant<std::size_t, TextureClearValue> const& GetMetadata() const;
	};

	class View final : public OpenGLSharedHandle<GLuint, ViewHeader> {
		using Base = OpenGLSharedHandle<GLuint, ViewHeader>;

	public:
		using Base::Base;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const;

		[[nodiscard]] ResourceFlags GetFlags() const;

		[[nodiscard]] GLenum GetTarget() const;
	};

	class Sampler final : public OpenGLSharedHandle<GLuint, SamplerHeader> {
		using Base = OpenGLSharedHandle<GLuint, SamplerHeader>;

	public:
		using Base::Base;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const;
	};
} // namespace fyuu_rhi::opengl

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	/** @brief Creates an OpenGL buffer and tracks its owning context until deletion. */
	template <> struct CreateBuffer<opengl::LogicalDevice> {
		opengl::LogicalDevice& logical_device;

		[[nodiscard]] opengl::Resource operator()(
		    std::size_t size_in_bytes,
		    ResourceFlags const& flags
		) const;
	};

	/** @brief Creates an immutable texture in the logical device's OpenGL context. */
	template <> struct CreateTexture<opengl::LogicalDevice> {
		opengl::LogicalDevice& logical_device;

		[[nodiscard]] opengl::Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const;
	};

	/** @brief Creates an immutable OpenGL sampler in the logical device context. */
	template <> struct CreateSampler<opengl::LogicalDevice> {
		opengl::LogicalDevice& logical_device;

		[[nodiscard]] opengl::Sampler operator()(SamplerDescriptor const& descriptor) const;
	};

	template <> struct CreateBufferView<opengl::Resource> {
		opengl::Resource const& resource;

		[[nodiscard]] opengl::View operator()(
		    std::size_t offset,
		    std::size_t range,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct CreateTextureView<opengl::Resource> {
		opengl::Resource const& resource;

		[[nodiscard]] opengl::View operator()(
		    std::size_t base_mip_lvl,
		    std::size_t mip_lvl_cnt,
		    std::size_t base_arr_layer,
		    std::size_t arr_layer_cnt,
		    ResourceFlags const& flags
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && (defined(_WIN32) || defined(__linux__))
