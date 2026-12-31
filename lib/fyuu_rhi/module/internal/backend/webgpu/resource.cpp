module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <variant>
#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_resource;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :webgpu_shared_handle;
import :webgpu_logical_device;

namespace fyuu_rhi::webgpu {
	struct ResourceHeader {
		LogicalDevice device;
		/// @brief BC textures retain the original compressed blocks for copies.
		std::variant<std::monostate, ColorClearValue, DepthStencilClearValue, wgpu::Buffer>
		    additional_data;
	};

	class Resource final :
	    public WebGPUHandle<std::variant<wgpu::Buffer, wgpu::Texture>, ResourceHeader> {
	public:
		using WebGPUHandle::WebGPUHandle;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept;

		[[nodiscard]] decltype(ResourceHeader::additional_data) GetAdditionalData() const;
	};

	/** @brief Uniform and storage bindings use the original buffer and a byte range. */
	struct BufferView {
		wgpu::Buffer buffer;
		std::size_t offset;
		std::size_t size;
	};

	/** @brief Only a texture view can narrow the texture's sampling and storage usages. */
	struct TextureView {
		wgpu::TextureView handle;
		wgpu::TextureUsage usage;
	};

	using ViewHandle = std::variant<
	    BufferView,
#if !defined(__EMSCRIPTEN__)
	    wgpu::TexelBufferView,
#endif // !defined(__EMSCRIPTEN__)
	    TextureView>;

	/** @brief Native views do not expose their creating device. */
	class View final : public WebGPUHandle<ViewHandle, LogicalDevice> {
	public:
		using WebGPUHandle::WebGPUHandle;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept;
	};

	class Sampler final : public WebGPUHandle<wgpu::Sampler, LogicalDevice> {
	public:
		using WebGPUHandle::WebGPUHandle;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept;
	};
} // namespace fyuu_rhi::webgpu

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateBuffer<webgpu::LogicalDevice> {
		webgpu::LogicalDevice const& logical_device;

		[[nodiscard]] webgpu::Resource operator()(
		    std::size_t size_in_bytes,
		    ResourceFlags const& flags
		) const;
	};

	/** @brief Creates immutable WebGPU storage and preserves attachment defaults or original BC blocks. */
	template <> struct CreateTexture<webgpu::LogicalDevice> {
		webgpu::LogicalDevice const& logical_device;

		[[nodiscard]] webgpu::Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const;
	};

	/** @brief Creates an immutable WebGPU sampler under the device's error scopes. */
	template <> struct CreateSampler<webgpu::LogicalDevice> {
		webgpu::LogicalDevice const& logical_device;

		[[nodiscard]] webgpu::Sampler operator()(SamplerDescriptor const& descriptor) const;
	};

	template <> struct CreateBufferView<webgpu::Resource> {
		webgpu::Resource const& resource;

		[[nodiscard]] webgpu::View operator()(
		    std::size_t offset,
		    std::size_t range,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct CreateTextureView<webgpu::Resource> {
		webgpu::Resource const& resource;

		[[nodiscard]] webgpu::View operator()(
		    std::size_t base_mip_lvl,
		    std::size_t mip_lvl_cnt,
		    std::size_t base_arr_layer,
		    std::size_t arr_layer_cnt,
		    ResourceFlags const& flags
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
