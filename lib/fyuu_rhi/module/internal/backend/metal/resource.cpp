module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <cstdint>

#include <array>

#include <atomic>

#include <variant>
#endif // !defined(__cpp_lib_modules)
#include <Foundation/Foundation.hpp>
#include <Metal/Metal.hpp>
#endif // defined(__APPLE__)

module fyuu_rhi:metal_resource;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :resource_dispatching;
import :logical_device_dispatching;
import :metal_shared_handle;
import :metal_logical_device;

namespace fyuu_rhi::metal {
	struct Format {
		MTL::PixelFormat native;
		std::size_t texel_bytes; ///< Zero excludes this format from texture buffers.
	};

	inline constexpr std::array s_formats{
	    std::pair{ResourceFlagBits::R8Unorm, Format{MTL::PixelFormatR8Unorm, 1}},
	    std::pair{ResourceFlagBits::R8Snorm, Format{MTL::PixelFormatR8Snorm, 1}},
	    std::pair{ResourceFlagBits::R8Uint, Format{MTL::PixelFormatR8Uint, 1}},
	    std::pair{ResourceFlagBits::R8Sint, Format{MTL::PixelFormatR8Sint, 1}},
	    std::pair{ResourceFlagBits::R8G8Unorm, Format{MTL::PixelFormatRG8Unorm, 2}},
	    std::pair{ResourceFlagBits::R8G8Snorm, Format{MTL::PixelFormatRG8Snorm, 2}},
	    std::pair{ResourceFlagBits::R8G8Uint, Format{MTL::PixelFormatRG8Uint, 2}},
	    std::pair{ResourceFlagBits::R8G8Sint, Format{MTL::PixelFormatRG8Sint, 2}},
	    std::pair{ResourceFlagBits::R8G8B8A8Unorm, Format{MTL::PixelFormatRGBA8Unorm, 4}},
	    std::pair{ResourceFlagBits::R8G8B8A8Snorm, Format{MTL::PixelFormatRGBA8Snorm, 4}},
	    std::pair{ResourceFlagBits::R8G8B8A8Uint, Format{MTL::PixelFormatRGBA8Uint, 4}},
	    std::pair{ResourceFlagBits::R8G8B8A8Sint, Format{MTL::PixelFormatRGBA8Sint, 4}},
	    std::pair{ResourceFlagBits::R16Unorm, Format{MTL::PixelFormatR16Unorm, 2}},
	    std::pair{ResourceFlagBits::R16Snorm, Format{MTL::PixelFormatR16Snorm, 2}},
	    std::pair{ResourceFlagBits::R16Uint, Format{MTL::PixelFormatR16Uint, 2}},
	    std::pair{ResourceFlagBits::R16Sint, Format{MTL::PixelFormatR16Sint, 2}},
	    std::pair{ResourceFlagBits::R16Float, Format{MTL::PixelFormatR16Float, 2}},
	    std::pair{ResourceFlagBits::R16G16Unorm, Format{MTL::PixelFormatRG16Unorm, 4}},
	    std::pair{ResourceFlagBits::R16G16Snorm, Format{MTL::PixelFormatRG16Snorm, 4}},
	    std::pair{ResourceFlagBits::R16G16Uint, Format{MTL::PixelFormatRG16Uint, 4}},
	    std::pair{ResourceFlagBits::R16G16Sint, Format{MTL::PixelFormatRG16Sint, 4}},
	    std::pair{ResourceFlagBits::R16G16Float, Format{MTL::PixelFormatRG16Float, 4}},
	    std::pair{ResourceFlagBits::R16G16B16A16Unorm, Format{MTL::PixelFormatRGBA16Unorm, 8}},
	    std::pair{ResourceFlagBits::R16G16B16A16Snorm, Format{MTL::PixelFormatRGBA16Snorm, 8}},
	    std::pair{ResourceFlagBits::R16G16B16A16Uint, Format{MTL::PixelFormatRGBA16Uint, 8}},
	    std::pair{ResourceFlagBits::R16G16B16A16Sint, Format{MTL::PixelFormatRGBA16Sint, 8}},
	    std::pair{ResourceFlagBits::R16G16B16A16Float, Format{MTL::PixelFormatRGBA16Float, 8}},
	    std::pair{ResourceFlagBits::R32Uint, Format{MTL::PixelFormatR32Uint, 4}},
	    std::pair{ResourceFlagBits::R32Sint, Format{MTL::PixelFormatR32Sint, 4}},
	    std::pair{ResourceFlagBits::R32Float, Format{MTL::PixelFormatR32Float, 4}},
	    std::pair{ResourceFlagBits::R32G32Uint, Format{MTL::PixelFormatRG32Uint, 8}},
	    std::pair{ResourceFlagBits::R32G32Sint, Format{MTL::PixelFormatRG32Sint, 8}},
	    std::pair{ResourceFlagBits::R32G32Float, Format{MTL::PixelFormatRG32Float, 8}},
	    std::pair{ResourceFlagBits::R32G32B32A32Uint, Format{MTL::PixelFormatRGBA32Uint, 16}},
	    std::pair{ResourceFlagBits::R32G32B32A32Sint, Format{MTL::PixelFormatRGBA32Sint, 16}},
	    std::pair{ResourceFlagBits::R32G32B32A32Float, Format{MTL::PixelFormatRGBA32Float, 16}},
	    std::pair{ResourceFlagBits::R8G8B8A8Srgb, Format{MTL::PixelFormatRGBA8Unorm_sRGB, 0}},
	    std::pair{ResourceFlagBits::B8G8R8A8Srgb, Format{MTL::PixelFormatBGRA8Unorm_sRGB, 0}},
	    std::pair{ResourceFlagBits::R10G10B10A2Unorm, Format{MTL::PixelFormatRGB10A2Unorm, 0}},
	    std::pair{ResourceFlagBits::R10G10B10A2Uint, Format{MTL::PixelFormatRGB10A2Uint, 0}},
	    std::pair{ResourceFlagBits::R11G11B10Float, Format{MTL::PixelFormatRG11B10Float, 0}},
	    std::pair{ResourceFlagBits::R9G9B9E5SharedExp, Format{MTL::PixelFormatRGB9E5Float, 0}},
	    std::pair{ResourceFlagBits::D16Unorm, Format{MTL::PixelFormatDepth16Unorm, 0}},
	    std::pair{
	        ResourceFlagBits::D24UnormS8Uint,
	        Format{MTL::PixelFormatDepth24Unorm_Stencil8, 0}
	    },
	    std::pair{ResourceFlagBits::D32Float, Format{MTL::PixelFormatDepth32Float, 0}},
	    std::pair{
	        ResourceFlagBits::D32FloatS8X24Uint,
	        Format{MTL::PixelFormatDepth32Float_Stencil8, 0}
	    },
	    std::pair{ResourceFlagBits::Bc1Unorm, Format{MTL::PixelFormatBC1_RGBA, 0}},
	    std::pair{ResourceFlagBits::Bc1UnormSrgb, Format{MTL::PixelFormatBC1_RGBA_sRGB, 0}},
	    std::pair{ResourceFlagBits::Bc2Unorm, Format{MTL::PixelFormatBC2_RGBA, 0}},
	    std::pair{ResourceFlagBits::Bc2UnormSrgb, Format{MTL::PixelFormatBC2_RGBA_sRGB, 0}},
	    std::pair{ResourceFlagBits::Bc3Unorm, Format{MTL::PixelFormatBC3_RGBA, 0}},
	    std::pair{ResourceFlagBits::Bc3UnormSrgb, Format{MTL::PixelFormatBC3_RGBA_sRGB, 0}},
	    std::pair{ResourceFlagBits::Bc4Unorm, Format{MTL::PixelFormatBC4_RUnorm, 0}},
	    std::pair{ResourceFlagBits::Bc4Snorm, Format{MTL::PixelFormatBC4_RSnorm, 0}},
	    std::pair{ResourceFlagBits::Bc5Unorm, Format{MTL::PixelFormatBC5_RGUnorm, 0}},
	    std::pair{ResourceFlagBits::Bc5Snorm, Format{MTL::PixelFormatBC5_RGSnorm, 0}},
	    std::pair{ResourceFlagBits::Bc6HUfloat, Format{MTL::PixelFormatBC6H_RGBUfloat, 0}},
	    std::pair{ResourceFlagBits::Bc6HSfloat, Format{MTL::PixelFormatBC6H_RGBFloat, 0}},
	    std::pair{ResourceFlagBits::Bc7Unorm, Format{MTL::PixelFormatBC7_RGBAUnorm, 0}},
	    std::pair{ResourceFlagBits::Bc7UnormSrgb, Format{MTL::PixelFormatBC7_RGBAUnorm_sRGB, 0}}
	};

	struct BufferHeader {
		LogicalDevice device;
		ResourceFlags flags;
		std::atomic_bool mapped{false};
	};

	class Buffer final : public SharedHandle<MTL::Buffer, BufferHeader, NoChild> {
		/** @brief Release the exclusive mapping while the resource still owns the header. */
		static void EndMap(void* context, ResourceDataRange range, bool writable) noexcept;

	public:
		using SharedHandle::SharedHandle;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept;
		[[nodiscard]] ResourceFlags GetFlags() const noexcept;
		[[nodiscard]] ResourceMapping BeginMap(ResourceDataRange range);
	};

	struct TextureHeader {
		LogicalDevice device;
		ResourceFlags flags;
		TextureClearValue clear_value;
	};

	class Texture final : public SharedHandle<MTL::Texture, TextureHeader, NoChild> {
	public:
		using SharedHandle::SharedHandle;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept;
		[[nodiscard]] ResourceFlags GetFlags() const noexcept;
		[[nodiscard]] TextureClearValue GetClearValue() const noexcept;
	};

	using Resource = std::variant<Buffer, Texture>;

	/** @brief Only untyped views need an explicit byte range. */
	struct BufferViewHeader {
		Buffer buffer;
		std::size_t offset;
		std::size_t size;
		enum Usage : std::uint8_t { Uniform = 1, Storage = 2 };
		std::uint8_t usage;
	};

	using BufferView = SharedHandle<void, BufferViewHeader, NoChild>;

	struct TextureViewHeader {
		LogicalDevice device;
		std::uint8_t usage;
	};

	class TextureView final : public SharedHandle<MTL::Texture, TextureViewHeader, NoChild> {
	public:
		using SharedHandle::SharedHandle;
		enum Usage : std::uint8_t { Sampled = 1, Storage = 2, Attachment = 4, DepthOnly = 8 };

		[[nodiscard]] std::uint8_t GetUsage() const noexcept {
			return GetHeader().usage;
		}

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept {
			return GetHeader().device;
		}
	};

	using View = std::variant<BufferView, TextureView>;

	/** @brief Native sampler states may be reused across logical devices. */
	using Sampler = SharedHandle<MTL::SamplerState, LogicalDevice, NoChild>;
} // namespace fyuu_rhi::metal

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateBuffer<metal::LogicalDevice> {
		metal::LogicalDevice const& logical_device;

		[[nodiscard]] metal::Resource operator()(
		    std::size_t size,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct CreateTexture<metal::LogicalDevice> {
		metal::LogicalDevice const& logical_device;

		[[nodiscard]] metal::Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const;
	};

	template <> struct CreateSampler<metal::LogicalDevice> {
		metal::LogicalDevice const& logical_device;

		[[nodiscard]] metal::Sampler operator()(SamplerDescriptor const& descriptor) const;
	};

	template <> struct CreateBufferView<metal::Resource> {
		metal::Resource const& resource;

		[[nodiscard]] metal::View operator()(
		    std::size_t offset,
		    std::size_t range,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct CreateTextureView<metal::Resource> {
		metal::Resource const& resource;

		[[nodiscard]] metal::View operator()(
		    std::size_t base_mip,
		    std::size_t mip_count,
		    std::size_t base_layer,
		    std::size_t layer_count,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct MapResource<metal::Resource> {
		metal::Resource& resource;

		[[nodiscard]] ResourceMapping operator()(ResourceDataRange range) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // defined(__APPLE__)
