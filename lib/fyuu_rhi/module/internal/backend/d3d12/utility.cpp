module;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <utility>

#include <cstdint>

#include <array>

#include <system_error>

#include <optional>

#include <string_view>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <d3d12.h>
#include <boost/hash2/sha1.hpp>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_utility;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :resource_validation;

namespace fyuu_rhi::d3d12 {
	/** @brief Generates a UUIDv5 in the DNS namespace using network byte order. */
	[[nodiscard]] consteval GUID GenerateGUID(std::string_view name) {
		constexpr unsigned char dns_namespace[]{
		    0x6b,
		    0xa7,
		    0xb8,
		    0x10,
		    0x9d,
		    0xad,
		    0x11,
		    0xd1,
		    0x80,
		    0xb4,
		    0x00,
		    0xc0,
		    0x4f,
		    0xd4,
		    0x30,
		    0xc8
		};
		boost::hash2::sha1_160 hash;
		hash.update(dns_namespace, sizeof(dns_namespace));
		for (char ch : name) {
			auto const byte = static_cast<unsigned char>(ch);
			hash.update(&byte, 1);
		}
		auto const bytes = hash.result();
		return GUID{
		    .Data1 = (static_cast<DWORD>(bytes[0]) << 24) | (bytes[1] << 16) |
		             (bytes[2] << 8) | bytes[3],
		    .Data2 = static_cast<WORD>((bytes[4] << 8) | bytes[5]),
		    .Data3 = static_cast<WORD>(0x5000 | ((bytes[6] & 0x0f) << 8) | bytes[7]),
		    .Data4 = {
		        static_cast<BYTE>(0x80 | (bytes[8] & 0x3f)),
		        bytes[9], bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]
		    }
		};
	}

	/** @brief Preserves the HRESULT and adds the COM description when it differs from the system message. */
	[[nodiscard]] std::system_error FromCOMError(HRESULT result);

	/** @brief Throws a standard system error with the COM message when the HRESULT fails. */
	void ThrowIfFailed(HRESULT result);

#if !defined(NDEBUG)
	/** @brief Enables D3D12 diagnostics once before native or Dawn device creation. */
	void InitializeDebugLayer();
#endif // !defined(NDEBUG)

	/** @brief Tests the mesh shader tier independently of the requested COM interface. */
	[[nodiscard]] bool SupportsMeshShaderTier(ID3D12Device* device);

	/** @brief Tests the ray tracing tier independently of the requested COM interface. */
	[[nodiscard]] bool SupportsRayTracingTier(ID3D12Device* device);

	/** @brief Textures and typed buffer views share the same DXGI format mapping. */
	[[nodiscard]] DXGI_FORMAT TextureFormat(
	    fyuu_rhi::ResourceFlags const& flags,
	    auto const& Reject,
	    std::optional<DXGI_FORMAT> raw_buffer_format = {}
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		static constexpr std::array s_formats{
		    std::pair{Bits::R8Unorm, DXGI_FORMAT_R8_UNORM},
		    std::pair{Bits::R8Snorm, DXGI_FORMAT_R8_SNORM},
		    std::pair{Bits::R8Uint, DXGI_FORMAT_R8_UINT},
		    std::pair{Bits::R8Sint, DXGI_FORMAT_R8_SINT},
		    std::pair{Bits::R8G8Unorm, DXGI_FORMAT_R8G8_UNORM},
		    std::pair{Bits::R8G8Snorm, DXGI_FORMAT_R8G8_SNORM},
		    std::pair{Bits::R8G8Uint, DXGI_FORMAT_R8G8_UINT},
		    std::pair{Bits::R8G8Sint, DXGI_FORMAT_R8G8_SINT},
		    std::pair{Bits::R8G8B8A8Unorm, DXGI_FORMAT_R8G8B8A8_UNORM},
		    std::pair{Bits::R8G8B8A8Snorm, DXGI_FORMAT_R8G8B8A8_SNORM},
		    std::pair{Bits::R8G8B8A8Uint, DXGI_FORMAT_R8G8B8A8_UINT},
		    std::pair{Bits::R8G8B8A8Sint, DXGI_FORMAT_R8G8B8A8_SINT},
		    std::pair{Bits::R8G8B8A8Srgb, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB},
		    std::pair{Bits::B8G8R8A8Srgb, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB},
		    std::pair{Bits::R16Unorm, DXGI_FORMAT_R16_UNORM},
		    std::pair{Bits::R16Snorm, DXGI_FORMAT_R16_SNORM},
		    std::pair{Bits::R16Uint, DXGI_FORMAT_R16_UINT},
		    std::pair{Bits::R16Sint, DXGI_FORMAT_R16_SINT},
		    std::pair{Bits::R16Float, DXGI_FORMAT_R16_FLOAT},
		    std::pair{Bits::R16G16Unorm, DXGI_FORMAT_R16G16_UNORM},
		    std::pair{Bits::R16G16Snorm, DXGI_FORMAT_R16G16_SNORM},
		    std::pair{Bits::R16G16Uint, DXGI_FORMAT_R16G16_UINT},
		    std::pair{Bits::R16G16Sint, DXGI_FORMAT_R16G16_SINT},
		    std::pair{Bits::R16G16Float, DXGI_FORMAT_R16G16_FLOAT},
		    std::pair{Bits::R16G16B16A16Unorm, DXGI_FORMAT_R16G16B16A16_UNORM},
		    std::pair{Bits::R16G16B16A16Snorm, DXGI_FORMAT_R16G16B16A16_SNORM},
		    std::pair{Bits::R16G16B16A16Uint, DXGI_FORMAT_R16G16B16A16_UINT},
		    std::pair{Bits::R16G16B16A16Sint, DXGI_FORMAT_R16G16B16A16_SINT},
		    std::pair{Bits::R16G16B16A16Float, DXGI_FORMAT_R16G16B16A16_FLOAT},
		    std::pair{Bits::R32Uint, DXGI_FORMAT_R32_UINT},
		    std::pair{Bits::R32Sint, DXGI_FORMAT_R32_SINT},
		    std::pair{Bits::R32Float, DXGI_FORMAT_R32_FLOAT},
		    std::pair{Bits::R32G32Uint, DXGI_FORMAT_R32G32_UINT},
		    std::pair{Bits::R32G32Sint, DXGI_FORMAT_R32G32_SINT},
		    std::pair{Bits::R32G32Float, DXGI_FORMAT_R32G32_FLOAT},
		    std::pair{Bits::R32G32B32A32Uint, DXGI_FORMAT_R32G32B32A32_UINT},
		    std::pair{Bits::R32G32B32A32Sint, DXGI_FORMAT_R32G32B32A32_SINT},
		    std::pair{Bits::R32G32B32A32Float, DXGI_FORMAT_R32G32B32A32_FLOAT},
		    std::pair{Bits::R10G10B10A2Unorm, DXGI_FORMAT_R10G10B10A2_UNORM},
		    std::pair{Bits::R10G10B10A2Uint, DXGI_FORMAT_R10G10B10A2_UINT},
		    std::pair{Bits::R11G11B10Float, DXGI_FORMAT_R11G11B10_FLOAT},
		    std::pair{Bits::R9G9B9E5SharedExp, DXGI_FORMAT_R9G9B9E5_SHAREDEXP},
		    std::pair{Bits::D16Unorm, DXGI_FORMAT_D16_UNORM},
		    std::pair{Bits::D24UnormS8Uint, DXGI_FORMAT_D24_UNORM_S8_UINT},
		    std::pair{Bits::D32Float, DXGI_FORMAT_D32_FLOAT},
		    std::pair{Bits::D32FloatS8X24Uint, DXGI_FORMAT_D32_FLOAT_S8X24_UINT},
		    std::pair{Bits::Bc1Unorm, DXGI_FORMAT_BC1_UNORM},
		    std::pair{Bits::Bc1UnormSrgb, DXGI_FORMAT_BC1_UNORM_SRGB},
		    std::pair{Bits::Bc2Unorm, DXGI_FORMAT_BC2_UNORM},
		    std::pair{Bits::Bc2UnormSrgb, DXGI_FORMAT_BC2_UNORM_SRGB},
		    std::pair{Bits::Bc3Unorm, DXGI_FORMAT_BC3_UNORM},
		    std::pair{Bits::Bc3UnormSrgb, DXGI_FORMAT_BC3_UNORM_SRGB},
		    std::pair{Bits::Bc4Unorm, DXGI_FORMAT_BC4_UNORM},
		    std::pair{Bits::Bc4Snorm, DXGI_FORMAT_BC4_SNORM},
		    std::pair{Bits::Bc5Unorm, DXGI_FORMAT_BC5_UNORM},
		    std::pair{Bits::Bc5Snorm, DXGI_FORMAT_BC5_SNORM},
		    std::pair{Bits::Bc6HUfloat, DXGI_FORMAT_BC6H_UF16},
		    std::pair{Bits::Bc6HSfloat, DXGI_FORMAT_BC6H_SF16},
		    std::pair{Bits::Bc7Unorm, DXGI_FORMAT_BC7_UNORM},
		    std::pair{Bits::Bc7UnormSrgb, DXGI_FORMAT_BC7_UNORM_SRGB}
		};
		return fyuu_rhi::SelectTextureFormat(flags, s_formats, Reject, raw_buffer_format);
	}

	/** @brief Uses one sample for textures without an explicit sample count. */
	[[nodiscard]] UINT SampleCount(ResourceFlags const& flags);

	/** @brief Describes the same packed float3 triangle list for sizing and recording. */
	[[nodiscard]] D3D12_RAYTRACING_GEOMETRY_DESC AccelerationGeometry(
	    D3D12_GPU_VIRTUAL_ADDRESS vertices,
	    std::uint32_t triangle_count
	) noexcept;
} // namespace fyuu_rhi::d3d12
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
