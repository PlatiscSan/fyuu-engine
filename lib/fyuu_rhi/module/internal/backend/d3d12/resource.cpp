module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <cstdint>

#include <span>
#endif
#include <Windows.h>
#include <directx/d3d12.h>
#include <D3D12MemAlloc.h>
#include <wrl.h>
#endif

module fyuu_rhi:d3d12_resource;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif
import :core;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :d3d12_utility;
import :d3d12_logical_device;

namespace fyuu_rhi::d3d12 {
	/** @brief Keys for additional data stored on the native resource. */
	inline constexpr GUID s_color_clear_data_key = GenerateGUID("fyuu_rhi.d3d12.color_clear");
	inline constexpr GUID s_depth_stencil_clear_data_key =
	    GenerateGUID("fyuu_rhi.d3d12.depth_stencil_clear");
	inline constexpr GUID s_blas_triangle_count_key =
	    GenerateGUID("fyuu_rhi.d3d12.blas_triangle_count");
	inline constexpr GUID s_acceleration_scratch_key =
	    GenerateGUID("fyuu_rhi.d3d12.acceleration_scratch");
	inline constexpr GUID s_acceleration_input_key =
	    GenerateGUID("fyuu_rhi.d3d12.acceleration_input");

	/** @brief Member destruction releases the allocation before its allocator. */
	struct Resource {
		LogicalDevice logical_device;
		Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
	};

	/** @brief Keeps the allocation alive with its descriptors when a group retains the view. */
	struct View {
		Descriptor descriptors;
		Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
	};

	/// @brief Owns one immutable CPU sampler descriptor.
	using Sampler = Descriptor;
} // namespace fyuu_rhi::d3d12

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateBuffer<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Resource operator()(
		    std::size_t size_in_bytes,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct GetBottomLevelAddress<d3d12::Resource> {
		d3d12::Resource const& resource;

		[[nodiscard]] std::uintptr_t operator()() const;
	};

	/** @brief Maps one validated buffer range and reports CPU reads and writes to D3D12. */
	template <> struct MapResource<d3d12::Resource> {
		d3d12::Resource& resource;

		static void Unmap(void* context, ResourceDataRange range, bool writable) noexcept;

		[[nodiscard]] ResourceMapping operator()(ResourceDataRange range) const;
	};

	/** @brief Allocates the destination and scratch space for a triangle BLAS. */
	template <> struct CreateBottomLevelAccelerationStructure<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Resource operator()(std::uint32_t vertex_count) const;
	};

	template <> struct CreateTopLevelAccelerationStructure<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Resource operator()(
		    std::span<AccelerationStructureInstance const> instances
		) const;
	};

	/** @brief Creates a texture and retains its attachment default for ClearDefault commands. */
	template <> struct CreateTexture<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const;
	};

	/** @brief Creates an immutable CPU sampler descriptor for copying into shader-visible tables. */
	template <> struct CreateSampler<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::Sampler operator()(SamplerDescriptor const& descriptor) const;
	};

	template <> struct CreateBufferView<d3d12::Resource> {
		d3d12::Resource const& resource;

		[[nodiscard]] d3d12::View operator()(
		    std::size_t offset,
		    std::size_t range,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct CreateTextureView<d3d12::Resource> {
		d3d12::Resource const& resource;

		[[nodiscard]] d3d12::View operator()(
		    std::size_t base_mip_lvl,
		    std::size_t mip_lvl_cnt,
		    std::size_t base_arr_layer,
		    std::size_t arr_layer_cnt,
		    ResourceFlags const& flags
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
