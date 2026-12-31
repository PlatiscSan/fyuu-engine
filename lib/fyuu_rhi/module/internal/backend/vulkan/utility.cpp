module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <utility>

#include <string>

#include <array>

#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#if !defined(FYUU_RHI_MEASURE_STORAGE)
#include <vma/vk_mem_alloc.h>
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi:vulkan_utility;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :resource;
import :resource_validation;
import :vulkan_logical_device;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :resource_dispatching;
import :vulkan_resource;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::vulkan {
	/** @brief Lists the exact names passed to Vulkan, excluding features supplied by core. */
	[[nodiscard]] std::string FormatExtensions(std::span<char const* const> extensions);

#if !defined(FYUU_RHI_MEASURE_STORAGE)
	/** @brief Completes and flushes a mapped upload before publishing a GPU-readable buffer. */
	void UploadBuffer(Resource& buffer, ResourceDataRange range, auto const& Write) {
		auto device = buffer.GetLogicalDevice();
		auto mapping = MapResource<Resource>{buffer}(range);
		/// @brief Flush explicitly so upload failures propagate to the caller.
		mapping.m_writable = false;
		Write(mapping.m_data.data());
		if (auto const result = static_cast<vk::Result>(
		        vmaFlushAllocation(device.get(), buffer.GetAllocation(), range.offset, range.size)
		    );
		    result != vk::Result::eSuccess) {
			device.GetDevice().LogAndThrow(result, "vmaFlushAllocation");
		}
	}
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

	/** @brief Maps the single texture format, excluding the vertex-only RGB32 format. */
	[[nodiscard]] vk::Format TextureFormat(
	    fyuu_rhi::ResourceFlags const& flags,
	    auto const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		static constexpr std::array s_formats{
		    std::pair{Bits::R8Unorm, vk::Format::eR8Unorm},
		    std::pair{Bits::R8Snorm, vk::Format::eR8Snorm},
		    std::pair{Bits::R8Uint, vk::Format::eR8Uint},
		    std::pair{Bits::R8Sint, vk::Format::eR8Sint},
		    std::pair{Bits::R8G8Unorm, vk::Format::eR8G8Unorm},
		    std::pair{Bits::R8G8Snorm, vk::Format::eR8G8Snorm},
		    std::pair{Bits::R8G8Uint, vk::Format::eR8G8Uint},
		    std::pair{Bits::R8G8Sint, vk::Format::eR8G8Sint},
		    std::pair{Bits::R8G8B8A8Unorm, vk::Format::eR8G8B8A8Unorm},
		    std::pair{Bits::R8G8B8A8Snorm, vk::Format::eR8G8B8A8Snorm},
		    std::pair{Bits::R8G8B8A8Uint, vk::Format::eR8G8B8A8Uint},
		    std::pair{Bits::R8G8B8A8Sint, vk::Format::eR8G8B8A8Sint},
		    std::pair{Bits::R8G8B8A8Srgb, vk::Format::eR8G8B8A8Srgb},
		    std::pair{Bits::B8G8R8A8Srgb, vk::Format::eB8G8R8A8Srgb},
		    std::pair{Bits::R16Unorm, vk::Format::eR16Unorm},
		    std::pair{Bits::R16Snorm, vk::Format::eR16Snorm},
		    std::pair{Bits::R16Uint, vk::Format::eR16Uint},
		    std::pair{Bits::R16Sint, vk::Format::eR16Sint},
		    std::pair{Bits::R16Float, vk::Format::eR16Sfloat},
		    std::pair{Bits::R16G16Unorm, vk::Format::eR16G16Unorm},
		    std::pair{Bits::R16G16Snorm, vk::Format::eR16G16Snorm},
		    std::pair{Bits::R16G16Uint, vk::Format::eR16G16Uint},
		    std::pair{Bits::R16G16Sint, vk::Format::eR16G16Sint},
		    std::pair{Bits::R16G16Float, vk::Format::eR16G16Sfloat},
		    std::pair{Bits::R16G16B16A16Unorm, vk::Format::eR16G16B16A16Unorm},
		    std::pair{Bits::R16G16B16A16Snorm, vk::Format::eR16G16B16A16Snorm},
		    std::pair{Bits::R16G16B16A16Uint, vk::Format::eR16G16B16A16Uint},
		    std::pair{Bits::R16G16B16A16Sint, vk::Format::eR16G16B16A16Sint},
		    std::pair{Bits::R16G16B16A16Float, vk::Format::eR16G16B16A16Sfloat},
		    std::pair{Bits::R32Uint, vk::Format::eR32Uint},
		    std::pair{Bits::R32Sint, vk::Format::eR32Sint},
		    std::pair{Bits::R32Float, vk::Format::eR32Sfloat},
		    std::pair{Bits::R32G32Uint, vk::Format::eR32G32Uint},
		    std::pair{Bits::R32G32Sint, vk::Format::eR32G32Sint},
		    std::pair{Bits::R32G32Float, vk::Format::eR32G32Sfloat},
		    std::pair{Bits::R32G32B32A32Uint, vk::Format::eR32G32B32A32Uint},
		    std::pair{Bits::R32G32B32A32Sint, vk::Format::eR32G32B32A32Sint},
		    std::pair{Bits::R32G32B32A32Float, vk::Format::eR32G32B32A32Sfloat},
		    std::pair{Bits::R10G10B10A2Unorm, vk::Format::eA2R10G10B10UnormPack32},
		    std::pair{Bits::R10G10B10A2Uint, vk::Format::eA2R10G10B10UintPack32},
		    std::pair{Bits::R11G11B10Float, vk::Format::eB10G11R11UfloatPack32},
		    std::pair{Bits::R9G9B9E5SharedExp, vk::Format::eE5B9G9R9UfloatPack32},
		    std::pair{Bits::D16Unorm, vk::Format::eD16Unorm},
		    std::pair{Bits::D24UnormS8Uint, vk::Format::eD24UnormS8Uint},
		    std::pair{Bits::D32Float, vk::Format::eD32Sfloat},
		    std::pair{Bits::D32FloatS8X24Uint, vk::Format::eD32SfloatS8Uint},
		    std::pair{Bits::Bc1Unorm, vk::Format::eBc1RgbaUnormBlock},
		    std::pair{Bits::Bc1UnormSrgb, vk::Format::eBc1RgbaSrgbBlock},
		    std::pair{Bits::Bc2Unorm, vk::Format::eBc2UnormBlock},
		    std::pair{Bits::Bc2UnormSrgb, vk::Format::eBc2SrgbBlock},
		    std::pair{Bits::Bc3Unorm, vk::Format::eBc3UnormBlock},
		    std::pair{Bits::Bc3UnormSrgb, vk::Format::eBc3SrgbBlock},
		    std::pair{Bits::Bc4Unorm, vk::Format::eBc4UnormBlock},
		    std::pair{Bits::Bc4Snorm, vk::Format::eBc4SnormBlock},
		    std::pair{Bits::Bc5Unorm, vk::Format::eBc5UnormBlock},
		    std::pair{Bits::Bc5Snorm, vk::Format::eBc5SnormBlock},
		    std::pair{Bits::Bc6HUfloat, vk::Format::eBc6HUfloatBlock},
		    std::pair{Bits::Bc6HSfloat, vk::Format::eBc6HSfloatBlock},
		    std::pair{Bits::Bc7Unorm, vk::Format::eBc7UnormBlock},
		    std::pair{Bits::Bc7UnormSrgb, vk::Format::eBc7SrgbBlock}
		};
		return fyuu_rhi::SelectTextureFormat(flags, s_formats, Reject);
	}

	[[nodiscard]] vk::SampleCountFlagBits SampleCount(ResourceFlags const& flags) noexcept;
} // namespace fyuu_rhi::vulkan
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
