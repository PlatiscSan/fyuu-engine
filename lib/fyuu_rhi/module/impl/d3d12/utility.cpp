module;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <utility>

#include <string>

#include <cstdint>

#include <array>

#include <mutex>

#include <system_error>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <comdef.h>
#include <d3d12.h>
#include <wrl/client.h>
#include <boost/locale/encoding_utf.hpp>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :resource;
import :d3d12_utility;

namespace fyuu_rhi::d3d12 {
	[[nodiscard]] std::system_error FromCOMError(HRESULT result) {
		std::error_code const code{static_cast<int>(result), std::system_category()};
		_com_error const error{result};
		auto const description = error.ErrorMessage();
		if (!description || !*description) {
			return std::system_error(code);
		}
		auto const message = boost::locale::conv::utf_to_utf<char>(description);
		if (message == code.message()) {
			return std::system_error(code);
		}
		return std::system_error(code, message);
	}

	void ThrowIfFailed(HRESULT result) {
		if (FAILED(result)) {
			throw FromCOMError(result);
		}
	}

#if !defined(NDEBUG)
	void InitializeDebugLayer() {
		/// @brief The debug layer and DRED must be enabled before the first device is created.
		static std::once_flag s_debug_interface_once;
		std::call_once(s_debug_interface_once, [] {
			Microsoft::WRL::ComPtr<ID3D12Debug> debug_interface;
			ThrowIfFailed(D3D12GetDebugInterface(IID_PPV_ARGS(&debug_interface)));
			debug_interface->EnableDebugLayer();

			Microsoft::WRL::ComPtr<ID3D12Debug1> debug_controller;
			ThrowIfFailed(debug_interface.As(&debug_controller));
			debug_controller->SetEnableGPUBasedValidation(true);

			Microsoft::WRL::ComPtr<ID3D12DeviceRemovedExtendedDataSettings> dred_settings;
			ThrowIfFailed(D3D12GetDebugInterface(IID_PPV_ARGS(&dred_settings)));
			dred_settings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
			dred_settings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
		});
	}
#endif // !defined(NDEBUG)

	[[nodiscard]] bool SupportsMeshShaderTier(ID3D12Device* device) {
		D3D12_FEATURE_DATA_D3D12_OPTIONS7 options{};
		return SUCCEEDED(device->CheckFeatureSupport(
		           D3D12_FEATURE_D3D12_OPTIONS7,
		           &options,
		           sizeof(options)
		       )) &&
		    options.MeshShaderTier != D3D12_MESH_SHADER_TIER_NOT_SUPPORTED;
	}

	[[nodiscard]] bool SupportsRayTracingTier(ID3D12Device* device) {
		D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
		return SUCCEEDED(device->CheckFeatureSupport(
		           D3D12_FEATURE_D3D12_OPTIONS5,
		           &options,
		           sizeof(options)
		       )) &&
		    options.RaytracingTier != D3D12_RAYTRACING_TIER_NOT_SUPPORTED;
	}

	[[nodiscard]] UINT SampleCount(ResourceFlags const& flags) {
		using Bits = ResourceFlagBits;
		static constexpr std::array s_samples{
		    std::pair{Bits::Sample2, 2u},
		    std::pair{Bits::Sample4, 4u},
		    std::pair{Bits::Sample8, 8u},
		    std::pair{Bits::Sample16, 16u},
		    std::pair{Bits::Sample32, 32u},
		    std::pair{Bits::Sample64, 64u}
		};
		for (auto const& [flag, count] : s_samples) {
			if (flags.Contains(flag)) {
				return count;
			}
		}
		return 1u;
	}

	[[nodiscard]] D3D12_RAYTRACING_GEOMETRY_DESC AccelerationGeometry(
	    D3D12_GPU_VIRTUAL_ADDRESS vertices,
	    std::uint32_t triangle_count
	) noexcept {
		return {
		    .Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES,
		    .Flags = D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE,
		    .Triangles = {
		        .VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT,
		        .VertexCount = triangle_count * 3u,
		        .VertexBuffer = {vertices, sizeof(float) * 3u}
		    }
		};
	}
} // namespace fyuu_rhi::d3d12
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
