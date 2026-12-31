module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>
#include <string>

#include <cmath>

#include <cstdint>
#include <tuple>
#include <type_traits>

#include <array>

#include <optional>
#include <variant>

#include <string_view>

#include <source_location>

#include <span>

#include <bit>

#include <format>
#endif
#include <boost/container_hash/hash.hpp>
#include <Windows.h>
#include <directx/d3d12.h>
#include <directx/d3dx12_core.h>
#include <directx/d3dx12_property_format_table.h>
#include <D3D12MemAlloc.h>
#include <wrl.h>
#endif

module fyuu_rhi;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif
import :core;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :resource_validation;
import :d3d12_utility;
import :cache_lru;
import :d3d12_logical_device;
import :d3d12_resource;

namespace {
	/** @brief Translates validated placement policies shared by buffers and textures. */
	[[nodiscard]] D3D12MA::ALLOCATION_FLAGS AllocationFlags(fyuu_rhi::ResourceFlags const& flags) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		auto result = D3D12MA::ALLOCATION_FLAG_NONE;
		if (flags.Contains(Bits::DedicatedAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_COMMITTED;
		} else if (flags.Contains(Bits::UndedicatedAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_NEVER_ALLOCATE;
		}
		if (flags.Contains(Bits::AllocationWithinBudget)) {
			result |= D3D12MA::ALLOCATION_FLAG_WITHIN_BUDGET;
		}
		if (flags.Contains(Bits::AllocationAliasAllowed)) {
			result |= D3D12MA::ALLOCATION_FLAG_CAN_ALIAS;
		}
		if (flags.Contains(Bits::MinOffsetAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_STRATEGY_MIN_OFFSET;
		} else if (flags.Contains(Bits::BestFitAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_STRATEGY_BEST_FIT;
		} else if (flags.Contains(Bits::FirstFitAllocation)) {
			result |= D3D12MA::ALLOCATION_FLAG_STRATEGY_FIRST_FIT;
		}
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			result |= D3D12MA::ALLOCATION_FLAG_UPPER_ADDRESS;
		}
		return result;
	}

	/** @brief Groups upper-stack allocations by power-of-two block size. */
	[[nodiscard]] UINT64 UpperBlockSize(UINT64 bytes) {
		constexpr UINT64 minimum = 64ull * 1024 * 1024;
		return bytes <= minimum ? minimum : std::bit_ceil(bytes);
	}

	/** @brief Translates a sampler address mode to its D3D12 equivalent. */
	[[nodiscard]] D3D12_TEXTURE_ADDRESS_MODE SamplerAddressMode(
	    fyuu_rhi::AddressMode mode
	) noexcept {
		switch (mode) {
			case fyuu_rhi::AddressMode::ClampToEdge:
				return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
			case fyuu_rhi::AddressMode::Repeat:
				return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
			case fyuu_rhi::AddressMode::MirroredRepeat:
				return D3D12_TEXTURE_ADDRESS_MODE_MIRROR;
			default:
				return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
		}
	}

	/** @brief Translates a sampler comparison function to D3D12. */
	[[nodiscard]] D3D12_COMPARISON_FUNC ComparisonOperation(
	    fyuu_rhi::CompareFunction function
	) noexcept {
		switch (function) {
			case fyuu_rhi::CompareFunction::Never:
				return D3D12_COMPARISON_FUNC_NEVER;
			case fyuu_rhi::CompareFunction::Less:
				return D3D12_COMPARISON_FUNC_LESS;
			case fyuu_rhi::CompareFunction::Equal:
				return D3D12_COMPARISON_FUNC_EQUAL;
			case fyuu_rhi::CompareFunction::LessEqual:
				return D3D12_COMPARISON_FUNC_LESS_EQUAL;
			case fyuu_rhi::CompareFunction::Greater:
				return D3D12_COMPARISON_FUNC_GREATER;
			case fyuu_rhi::CompareFunction::NotEqual:
				return D3D12_COMPARISON_FUNC_NOT_EQUAL;
			case fyuu_rhi::CompareFunction::GreaterEqual:
				return D3D12_COMPARISON_FUNC_GREATER_EQUAL;
			case fyuu_rhi::CompareFunction::Always:
				return D3D12_COMPARISON_FUNC_ALWAYS;
			default:
				return D3D12_COMPARISON_FUNC_NONE;
		}
	}

	/** @brief Translates a sampler filtering mode to a D3D12 filter type. */
	[[nodiscard]] D3D12_FILTER_TYPE FilterType(fyuu_rhi::FilterMode mode) noexcept {
		return mode == fyuu_rhi::FilterMode::Nearest ? D3D12_FILTER_TYPE_POINT :
		                                               D3D12_FILTER_TYPE_LINEAR;
	}

	/** @brief Translates a mip filtering mode to a D3D12 filter type. */
	[[nodiscard]] D3D12_FILTER_TYPE MipmapFilterType(fyuu_rhi::MipmapFilterMode mode) noexcept {
		return mode == fyuu_rhi::MipmapFilterMode::Nearest ? D3D12_FILTER_TYPE_POINT :
		                                                     D3D12_FILTER_TYPE_LINEAR;
	}

	/** @brief Builds the D3D12 filter encoding from independent sampler flags. */
	[[nodiscard]] D3D12_FILTER BuildFilter(
	    fyuu_rhi::FilterMode mag,
	    fyuu_rhi::FilterMode min,
	    fyuu_rhi::MipmapFilterMode mip,
	    UINT max_anisotropy,
	    fyuu_rhi::CompareFunction compare
	) noexcept {
		bool const anisotropic = max_anisotropy > 1u;
		bool const comparison = compare != fyuu_rhi::CompareFunction::Unknown;
		if (anisotropic) {
			return comparison ? D3D12_FILTER_COMPARISON_ANISOTROPIC : D3D12_FILTER_ANISOTROPIC;
		}
		auto const mag_type = FilterType(mag);
		auto const min_type = FilterType(min);
		auto const mip_type = MipmapFilterType(mip);
		auto const reduction = comparison ? D3D12_FILTER_REDUCTION_TYPE_COMPARISON :
		                                    D3D12_FILTER_REDUCTION_TYPE_STANDARD;
		return static_cast<D3D12_FILTER>(
		    D3D12_ENCODE_BASIC_FILTER(min_type, mag_type, mip_type, reduction)
		);
	}

	/** @brief Sampleable depth resources use a typeless allocation with typed DSV and SRV formats. */
	struct DepthFormats {
		DXGI_FORMAT resource;
		DXGI_FORMAT depth;
		DXGI_FORMAT stencil;
	};

	[[nodiscard]] DepthFormats DepthViewFormats(DXGI_FORMAT format) noexcept {
		switch (format) {
			case DXGI_FORMAT_D16_UNORM:
				return {DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_UNKNOWN};
			case DXGI_FORMAT_D24_UNORM_S8_UINT:
				return {
				    DXGI_FORMAT_R24G8_TYPELESS,
				    DXGI_FORMAT_R24_UNORM_X8_TYPELESS,
				    DXGI_FORMAT_X24_TYPELESS_G8_UINT
				};
			case DXGI_FORMAT_D32_FLOAT:
				return {DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_UNKNOWN};
			case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
				return {
				    DXGI_FORMAT_R32G8X24_TYPELESS,
				    DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS,
				    DXGI_FORMAT_X32_TYPELESS_G8X24_UINT
				};
			default:
				return {};
		}
	}

	/** @brief Allocates a row-major buffer with the initial state required by its use. */
	[[nodiscard]] fyuu_rhi::d3d12::Resource AllocateBuffer(
	    fyuu_rhi::d3d12::LogicalDevice const& logical_device,
	    D3D12MA::ALLOCATION_DESC const& allocation_desc,
	    std::size_t size_in_bytes,
	    D3D12_RESOURCE_FLAGS flags,
	    D3D12_RESOURCE_STATES initial_state
	) {
		D3D12_RESOURCE_DESC const desc{
		    .Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
		    .Width = size_in_bytes,
		    .Height = 1,
		    .DepthOrArraySize = 1,
		    .MipLevels = 1,
		    .SampleDesc = {1, 0},
		    .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
		    .Flags = flags
		};
		Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
		auto const result = logical_device->GetAllocator()->CreateResource(
		    &allocation_desc,
		    &desc,
		    initial_state,
		    nullptr,
		    &allocation,
		    IID_NULL,
		    nullptr
		);
		if (FAILED(result)) {
			auto com_error = fyuu_rhi::d3d12::FromCOMError(result);
			logical_device->WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format(
			        "D3D12MA::CreateResource failed for a buffer ({} bytes, HRESULT 0x{:08X}): {}",
			        size_in_bytes,
			        static_cast<UINT>(result),
			        com_error.what()
			    )
			);
			throw com_error;
		}
		return {logical_device, std::move(allocation)};
	}
} // namespace

namespace fyuu_rhi {
	[[nodiscard]] d3d12::Resource CreateBuffer<d3d12::LogicalDevice>::operator()(
	    std::size_t size_in_bytes,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		if (!logical_device) {
			throw std::logic_error("Cannot create a buffer on an empty D3D12 logical device");
		}

		auto LogValidationError = [this, size_in_bytes](
		                              std::string_view message,
		                              std::source_location const& location =
		                                  std::source_location::current()
		                          ) {
			logical_device->WriteLog(
			        log::Level::Error,
			        std::format(
			            "D3D12 buffer validation failed ({} bytes): {}",
			            size_in_bytes,
			            message
			        ),
			        location
			    );
		};
		auto Reject = [&LogValidationError](
		                  char const* message,
		                  std::source_location const& location = std::source_location::current()
		              ) {
			LogValidationError(message, location);
			throw std::invalid_argument(message);
		};
		if (size_in_bytes == 0) {
			Reject("D3D12 buffer size must be positive");
		}
		if (flags.Contains(Bits::AccelerationStructure)) {
			Reject("Use the dedicated BLAS or TLAS creation method");
		}
		ValidateAllocationFlags(flags, Reject);

		auto const heap_type = flags.Contains(Bits::HostVisible) ? D3D12_HEAP_TYPE_UPLOAD :
		    flags.Contains(Bits::DeviceReadback) ? D3D12_HEAP_TYPE_READBACK : D3D12_HEAP_TYPE_DEFAULT;
		auto const initial_state = heap_type == D3D12_HEAP_TYPE_UPLOAD ?
		    D3D12_RESOURCE_STATE_GENERIC_READ : heap_type == D3D12_HEAP_TYPE_READBACK ?
		    D3D12_RESOURCE_STATE_COPY_DEST : D3D12_RESOURCE_STATE_COMMON;
		bool const storage = flags.Contains(Bits::StorageBinding) ||
		    flags.Contains(Bits::StorageAttachment) || flags.Contains(Bits::StorageTexelBuffer);
		if (storage && heap_type != D3D12_HEAP_TYPE_DEFAULT) {
			Reject("D3D12 upload and readback buffers cannot support unordered access");
		}
		auto const resource_flags = storage ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS :
		                                      D3D12_RESOURCE_FLAG_NONE;
		bool const upper = flags.Contains(Bits::AllocationAtUpperAddress);
		if (upper && size_in_bytes > (UINT64{1} << 63)) {
			constexpr auto message = "Upper-stack buffer block size exceeds 64 bits";
			LogValidationError(message);
			throw std::length_error(message);
		}
		constexpr auto heap_flags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS;
		D3D12MA::ALLOCATION_DESC const allocation_desc{
		    .Flags = AllocationFlags(flags),
		    .HeapType = heap_type,
		    .ExtraHeapFlags = heap_flags,
		    .CustomPool = upper ?
		        logical_device->GetUpperPool(heap_type, heap_flags, UpperBlockSize(size_in_bytes)) :
		        nullptr
		};
		return AllocateBuffer(
		    logical_device,
		    allocation_desc,
		    size_in_bytes,
		    resource_flags,
		    initial_state
		);
	}

	[[nodiscard]] std::uintptr_t GetBottomLevelAddress<d3d12::Resource>::operator()() const {
		if (!resource.allocation) {
			throw std::logic_error("Cannot query an empty D3D12 resource");
		}
		auto* native = resource.allocation->GetResource();
		std::uint32_t triangles{};
		UINT bytes = sizeof(triangles);
		auto const status =
		    native->GetPrivateData(d3d12::s_blas_triangle_count_key, &bytes, &triangles);
		if (status == DXGI_ERROR_NOT_FOUND) {
			throw std::logic_error("The D3D12 resource is not a BLAS");
		}
		if (FAILED(status)) {
			auto com_error = fyuu_rhi::d3d12::FromCOMError(status);
			resource.logical_device->WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format("Failed to read D3D12 BLAS build state: {}", com_error.what())
			);
			throw com_error;
		}
		if (bytes != sizeof(triangles) || !triangles) {
			throw std::logic_error("Invalid D3D12 BLAS build state");
		}
		auto const address = native->GetGPUVirtualAddress();
		if (!address) {
			throw std::logic_error("The resource has no BLAS address");
		}
		if (!std::in_range<std::uintptr_t>(address)) {
			throw std::overflow_error("The BLAS address exceeds uintptr_t");
		}
		return static_cast<std::uintptr_t>(address);
	}

	void MapResource<d3d12::Resource>::Unmap(
	    void* context,
	    ResourceDataRange range,
	    bool writable
	) noexcept {
		D3D12_RANGE const written =
		    writable ? D3D12_RANGE{range.offset, range.offset + range.size} : D3D12_RANGE{};
		static_cast<ID3D12Resource*>(context)->Unmap(0, &written);
	}

	[[nodiscard]] ResourceMapping MapResource<d3d12::Resource>::operator()(
	    ResourceDataRange range
	) const {
		auto* native = resource.allocation->GetResource();
		auto const desc = native->GetDesc();
		D3D12_HEAP_PROPERTIES heap_properties{};
		D3D12_HEAP_FLAGS heap_flags{};
		if (HRESULT const hr = native->GetHeapProperties(&heap_properties, &heap_flags);
		    FAILED(hr)) {
			auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
			resource.logical_device->WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format(
			        "D3D12 heap property query failed during buffer mapping: {}",
			        com_error.what()
			    )
			);
			throw com_error;
		}
		if (heap_properties.Type == D3D12_HEAP_TYPE_DEFAULT) {
			throw std::invalid_argument("D3D12 buffer is not CPU accessible");
		}
		bool const writable = heap_properties.Type == D3D12_HEAP_TYPE_UPLOAD;
		auto const buffer_size = static_cast<std::size_t>(desc.Width);
		if (range.offset > buffer_size) {
			throw std::out_of_range("The mapped offset exceeds the buffer size");
		}
		if (!range.size) {
			range.size = buffer_size - range.offset;
		}
		if (!range.size || range.size > buffer_size - range.offset ||
		    range.offset % fyuu_rhi::Resource::MapOffsetAlignment ||
		    range.size % fyuu_rhi::Resource::MapSizeAlignment) {
			throw std::invalid_argument(
			    "Map requires an aligned non-empty range within the buffer"
			);
		}
		D3D12_RANGE const reads =
		    writable ? D3D12_RANGE{} : D3D12_RANGE{range.offset, range.offset + range.size};
		void* data{};
		auto const result = native->Map(0, &reads, &data);
		if (FAILED(result)) {
			auto com_error = fyuu_rhi::d3d12::FromCOMError(result);
			resource.logical_device->WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format(
			        "D3D12 buffer mapping failed at offset {} for {} bytes: {}",
			        range.offset,
			        range.size,
			        com_error.what()
			    )
			);
			throw com_error;
		}
		return {
		    native,
		    {static_cast<std::byte*>(data) + range.offset, range.size},
		    range.offset,
		    writable,
		    Unmap
		};
	}
} // namespace fyuu_rhi

namespace {
	/** @brief Reports validation failures through the device that received the build request. */
	struct RejectAccelerationStructure {
		fyuu_rhi::d3d12::LogicalDevice const& logical_device;

		[[noreturn]] void operator()(
		    char const* message,
		    std::source_location const& location = std::source_location::current()
		) const {
			logical_device->WriteLog(
			        fyuu_rhi::log::Level::Error,
			        std::format("D3D12 acceleration structure validation failed: {}", message),
			        location
			    );
			throw std::invalid_argument(message);
		}
	};

	/** @brief Sizes the build and keeps its destination in the DXR state for its entire lifetime. */
	[[nodiscard]] fyuu_rhi::d3d12::Resource AllocateAccelerationStructure(
	    fyuu_rhi::d3d12::LogicalDevice const& logical_device,
	    std::uint32_t count,
	    D3D12MA::Allocation* instance_input = nullptr
	) {
		auto const geometry = instance_input ? D3D12_RAYTRACING_GEOMETRY_DESC{} :
		    fyuu_rhi::d3d12::AccelerationGeometry(0u, count);
		constexpr auto build_flags =
		    D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
		using Inputs = D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS;
		auto const inputs = instance_input ?
		    Inputs{
		        .Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL,
		        .Flags = build_flags,
		        .NumDescs = count,
		        .DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY,
		        .InstanceDescs = instance_input->GetResource()->GetGPUVirtualAddress()
		    } :
		    Inputs{
		        .Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL,
		        .Flags = build_flags,
		        .NumDescs = 1u,
		        .DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY,
		        .pGeometryDescs = &geometry
		    };
		/// @brief Build flags and geometry layout are fixed for each structure type.
		auto key = std::tuple{logical_device->GetDeviceID(), inputs.Type, count};
		using Key = decltype(key);
		using Sizes = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO;
		static thread_local fyuu_rhi::cache::QueryCache<Key, Sizes, 256u, boost::hash<Key>>
		    s_prebuild;
		auto const CreatePrebuildInfo = [&]() {
			auto const capabilities =
			    fyuu_rhi::d3d12::QueryPipelineCapabilities(logical_device->GetDevice());
			auto const ray_device = capabilities.RayTracingDevice(logical_device);
			Sizes result{};
			ray_device->GetRaytracingAccelerationStructurePrebuildInfo(&inputs, &result);
			if (!result.ResultDataMaxSizeInBytes || !result.ScratchDataSizeInBytes) {
				RejectAccelerationStructure{
				    logical_device
				}("D3D12 could not size the acceleration structure");
			}
			return result;
		};
		auto const sizes = s_prebuild.GetOrCreate(key, CreatePrebuildInfo);
		if (!std::in_range<std::size_t>(sizes.ResultDataMaxSizeInBytes) ||
		    !std::in_range<std::size_t>(sizes.ScratchDataSizeInBytes)) {
			constexpr auto message = "D3D12 acceleration structure sizes exceed the address space";
			logical_device->WriteLog(fyuu_rhi::log::Level::Error, message);
			throw std::length_error(message);
		}
		auto const structure_size = static_cast<std::size_t>(sizes.ResultDataMaxSizeInBytes);
		auto const scratch_size = static_cast<std::size_t>(sizes.ScratchDataSizeInBytes);
		D3D12MA::ALLOCATION_DESC const allocation_desc{
		    .HeapType = D3D12_HEAP_TYPE_DEFAULT,
		    .ExtraHeapFlags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS
		};
		auto structure = AllocateBuffer(
		    logical_device,
		    allocation_desc,
		    structure_size,
		    D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
		    D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE
		);
		auto scratch = AllocateBuffer(
		    logical_device,
		    allocation_desc,
		    scratch_size,
		    D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
		    D3D12_RESOURCE_STATE_UNORDERED_ACCESS
		);
		auto* destination = structure.allocation->GetResource();
		auto Format = [](std::string_view message) {
			return std::format("Attaching D3D12 acceleration build data failed: {}", message);
		};
		if (HRESULT const hr = destination->SetPrivateDataInterface(
		        fyuu_rhi::d3d12::s_acceleration_scratch_key,
		        scratch.allocation.Get()
		    );
		    FAILED(hr)) {
			auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
			logical_device->WriteLog(fyuu_rhi::log::Level::Error, Format(com_error.what()));
			throw com_error;
		}
		if (instance_input) {
			/// @brief The packed input buffer's width determines the TLAS instance count.
			if (HRESULT const hr = destination->SetPrivateDataInterface(
			        fyuu_rhi::d3d12::s_acceleration_input_key,
			        instance_input
			    );
			    FAILED(hr)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
				logical_device->WriteLog(fyuu_rhi::log::Level::Error, Format(com_error.what()));
				throw com_error;
			}
		} else {
			if (HRESULT const hr = destination->SetPrivateData(
			        fyuu_rhi::d3d12::s_blas_triangle_count_key,
			        sizeof(count),
			        &count
			    );
			    FAILED(hr)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(hr);
				logical_device->WriteLog(fyuu_rhi::log::Level::Error, Format(com_error.what()));
				throw com_error;
			}
		}
		return structure;
	}
} // namespace

namespace fyuu_rhi {
	[[nodiscard]] d3d12::Resource CreateBottomLevelAccelerationStructure<
	    d3d12::LogicalDevice>::operator()(std::uint32_t vertex_count) const {
		if (!logical_device) {
			throw std::logic_error("Cannot create a BLAS on an empty D3D12 logical device");
		}
		RejectAccelerationStructure const Reject{logical_device};
		ValidateBottomLevelAccelerationStructure(vertex_count, Reject);
		auto const count = vertex_count / 3u;
		if (count > D3D12_RAYTRACING_MAX_PRIMITIVES_PER_BOTTOM_LEVEL_ACCELERATION_STRUCTURE) {
			Reject("BLAS triangle count exceeds the D3D12 limit");
		}
		return AllocateAccelerationStructure(logical_device, count);
	}

	[[nodiscard]] d3d12::Resource CreateTopLevelAccelerationStructure<d3d12::LogicalDevice>::
	operator()(std::span<AccelerationStructureInstance const> instances) const {
		using Bits = ResourceFlagBits;
		if (!logical_device) {
			throw std::logic_error("Cannot create a TLAS on an empty D3D12 logical device");
		}
		RejectAccelerationStructure const Reject{logical_device};
		if (instances.size() >
		    D3D12_RAYTRACING_MAX_INSTANCES_PER_TOP_LEVEL_ACCELERATION_STRUCTURE) {
			Reject("TLAS instance count exceeds the D3D12 limit");
		}
		ValidateTopLevelAccelerationStructure(instances, Reject);
		ResourceDataRange const range{
		    0u,
		    instances.size() * sizeof(D3D12_RAYTRACING_INSTANCE_DESC)
		};
		auto input = CreateBuffer<d3d12::LogicalDevice>{
		    logical_device
		}(range.size, {Bits::HostVisible, Bits::AccelerationStructureInput});
		{
			auto const mapping = MapResource<d3d12::Resource>{input}(range);
			auto* destination = mapping.m_data.data();
			for (auto const& instance : instances) {
				auto const& m = instance.transform;
				D3D12_RAYTRACING_INSTANCE_DESC const entry{
				    .Transform = {
				        {m[0], m[1], m[2], m[3]},
				        {m[4], m[5], m[6], m[7]},
				        {m[8], m[9], m[10], m[11]}
				    },
				    .InstanceID = instance.instance_id,
				    .InstanceMask = instance.mask,
				    .InstanceContributionToHitGroupIndex = instance.hit_group_offset,
				    .Flags = D3D12_RAYTRACING_INSTANCE_FLAG_TRIANGLE_CULL_DISABLE,
				    .AccelerationStructure = instance.bottom_level
				};
				std::memcpy(destination, &entry, sizeof(entry));
				destination += sizeof(entry);
			}
		}
		return AllocateAccelerationStructure(
		    logical_device,
		    static_cast<std::uint32_t>(instances.size()),
		    input.allocation.Get()
		);
	}

	[[nodiscard]] d3d12::Resource CreateTexture<d3d12::LogicalDevice>::operator()(
	    std::size_t width,
	    std::size_t height,
	    std::size_t depth_or_array_layers,
	    std::size_t mip_levels,
	    ResourceFlags const& flags,
	    TextureClearValue const& clear_value
	) const {
		using Bits = ResourceFlagBits;
		if (!logical_device) {
			throw std::logic_error("Cannot create a texture on an empty D3D12 logical device");
		}

		auto Reject = [&](std::string_view message,
		                  std::source_location const& location =
		                      std::source_location::current()) {
			logical_device->WriteLog(
			        log::Level::Error,
			        std::format(
			            "D3D12 texture validation failed ({}x{}x{}, {} mip levels): {}",
			            width,
			            height,
			            depth_or_array_layers,
			            mip_levels,
			            message
			        ),
			        location
			    );
			throw std::invalid_argument(std::string(message));
		};
		if (!width || !height || !depth_or_array_layers || !mip_levels) {
			Reject("D3D12 texture dimensions and mip count must be positive");
		}
		ValidateTextureFlags(flags, Reject);
		if (flags.Contains(Bits::HostVisible) || flags.Contains(Bits::DeviceReadback)) {
			Reject("D3D12 textures cannot use upload or readback heaps");
		}

		auto const dimension = [&] {
			if (flags.Contains(Bits::Texture1D)) {
				if (height != 1 || width > D3D12_REQ_TEXTURE1D_U_DIMENSION ||
				    depth_or_array_layers > D3D12_REQ_TEXTURE1D_ARRAY_AXIS_DIMENSION) {
					Reject("Invalid D3D12 1D texture extent or array size");
				}
				return D3D12_RESOURCE_DIMENSION_TEXTURE1D;
			}
			if (flags.Contains(Bits::Texture2D)) {
				if (width > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
				    height > D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
				    depth_or_array_layers > D3D12_REQ_TEXTURE2D_ARRAY_AXIS_DIMENSION) {
					Reject("Invalid D3D12 2D texture extent or array size");
				}
				return D3D12_RESOURCE_DIMENSION_TEXTURE2D;
			}
			if (std::max({width, height, depth_or_array_layers}) >
			    D3D12_REQ_TEXTURE3D_U_V_OR_W_DIMENSION) {
				Reject("Invalid D3D12 3D texture extent");
			}
			return D3D12_RESOURCE_DIMENSION_TEXTURE3D;
		}();
		auto const depth = flags.Contains(Bits::Texture3D) ? depth_or_array_layers : 1u;
		if (mip_levels > std::bit_width(std::max({width, height, depth}))) {
			Reject("D3D12 mip count exceeds the texture extent");
		}
		auto const format = d3d12::TextureFormat(flags, Reject);
		auto const samples = d3d12::SampleCount(flags);

		bool const attachment =
		    flags.Contains(Bits::RenderAttachment) || flags.Contains(Bits::TransientAttachment);
		auto const depth_formats = DepthViewFormats(format);
		bool const depth_stencil = depth_formats.resource != DXGI_FORMAT_UNKNOWN;
		bool const storage =
		    flags.Contains(Bits::StorageBinding) || flags.Contains(Bits::StorageAttachment);
		if (attachment && depth_stencil && flags.Contains(Bits::Texture3D)) {
			Reject("A D3D12 depth/stencil attachment cannot be a 3D texture");
		}
		if (storage && (depth_stencil || samples > 1)) {
			Reject("D3D12 depth/stencil and multisampled textures cannot support unordered access");
		}
		if (samples > 1) {
			if (!flags.Contains(Bits::Texture2D) || mip_levels != 1 || !attachment) {
				Reject("D3D12 multisampling requires a 2D attachment with one mip level");
			}
			auto key = std::tuple{logical_device->GetDeviceID(), format, samples};
			using Key = decltype(key);
			static thread_local fyuu_rhi::cache::QueryCache<Key, UINT, 64u, boost::hash<Key>>
			    s_quality_levels;
			auto const CreateQualityLevels = [&]() {
				D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS query{
				    .Format = format,
				    .SampleCount = samples
				};
				auto const result = logical_device->GetDevice()->CheckFeatureSupport(
				    D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS,
				    &query,
				    sizeof(query)
				);
				if (FAILED(result)) {
					auto com_error = fyuu_rhi::d3d12::FromCOMError(result);
					logical_device->WriteLog(
					    fyuu_rhi::log::Level::Error,
					    std::format(
					        "D3D12 multisample query failed (DXGI format {}, {} samples, HRESULT "
					        "0x{:08X}): {}",
					        static_cast<UINT>(format),
					        samples,
					        static_cast<UINT>(result),
					        com_error.what()
					    )
					);
					throw com_error;
				}
				return query.NumQualityLevels;
			};
			auto const quality_levels = s_quality_levels.GetOrCreate(key, CreateQualityLevels);
			if (!quality_levels) {
				Reject(
				    std::format(
				        "D3D12 sample count {} is unsupported for DXGI format {}",
				        samples,
				        static_cast<UINT>(format)
				    )
				);
			}
		}

		/** @brief An omitted clear value keeps the attachment's type-specific default. */
		ColorClearValue color_clear{};
		DepthStencilClearValue depth_stencil_clear{};
		D3D12_CLEAR_VALUE optimized_clear{.Format = format};
		if (attachment) {
			std::visit(
			    [&]<class Clear>(Clear const& value) {
				    if constexpr (std::is_same_v<Clear, ColorClearValue>) {
					    if (depth_stencil) {
						    Reject("A depth/stencil attachment cannot use a color clear value");
					    }
					    if (!std::isfinite(value.red) || !std::isfinite(value.green) ||
						    !std::isfinite(value.blue) || !std::isfinite(value.alpha)) {
						    Reject("Invalid color attachment clear default");
					    }
					    color_clear = value;
				    } else if constexpr (std::is_same_v<Clear, DepthStencilClearValue>) {
					    if (!depth_stencil) {
						    Reject("A color attachment cannot use a depth/stencil clear value");
					    }
					    if (!std::isfinite(value.depth) || value.depth < 0.0f ||
						    value.depth > 1.0f || value.stencil > 255u) {
						    Reject("Invalid depth/stencil attachment clear default");
					    }
					    depth_stencil_clear = value;
				    }
			    },
			    clear_value
			);
			if (depth_stencil) {
				optimized_clear.DepthStencil = {
				    depth_stencil_clear.depth,
				    static_cast<UINT8>(depth_stencil_clear.stencil)
				};
			} else {
				optimized_clear.Color[0] = color_clear.red;
				optimized_clear.Color[1] = color_clear.green;
				optimized_clear.Color[2] = color_clear.blue;
				optimized_clear.Color[3] = color_clear.alpha;
			}
		} else if (!std::holds_alternative<std::monostate>(clear_value)) {
			Reject("A clear default requires an attachment texture");
		}

		auto const attachment_flags = !attachment ? D3D12_RESOURCE_FLAG_NONE :
		    depth_stencil ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL :
		                    D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		D3D12_RESOURCE_DESC const desc{
		    .Dimension = dimension,
		    .Width = width,
		    .Height = static_cast<UINT>(height),
		    .DepthOrArraySize = static_cast<UINT16>(depth_or_array_layers),
		    .MipLevels = static_cast<UINT16>(mip_levels),
		    .Format = depth_stencil && flags.Contains(Bits::TextureBinding) ?
		        depth_formats.resource : format,
		    .SampleDesc = {samples, 0},
		    .Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
		    .Flags = storage ? attachment_flags | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS :
		                       attachment_flags
		};
		D3D12MA::ALLOCATION_DESC const allocation_desc{
		    .Flags = AllocationFlags(flags),
		    .HeapType = D3D12_HEAP_TYPE_DEFAULT,
		    .CustomPool = [&]() -> D3D12MA::Pool* {
			    if (!flags.Contains(Bits::AllocationAtUpperAddress)) {
				    return nullptr;
			    }
			    auto key = std::tuple{
			        logical_device->GetDeviceID(),
			        desc.Dimension,
			        desc.Width,
			        desc.Height,
			        desc.DepthOrArraySize,
			        desc.MipLevels,
			        desc.Format,
			        desc.SampleDesc.Count,
			        desc.Flags
			    };
			    using Key = decltype(key);
			    using Info = D3D12_RESOURCE_ALLOCATION_INFO;
			    static thread_local fyuu_rhi::cache::QueryCache<Key, Info, 256u, boost::hash<Key>>
			        s_allocations;
			    auto const CreateAllocationInfo = [&]() {
				    auto const result =
				        logical_device->GetDevice()->GetResourceAllocationInfo(0, 1, &desc);
				    if (!result.SizeInBytes || result.SizeInBytes > (UINT64{1} << 63)) {
					    Reject("Invalid D3D12 texture allocation size");
				    }
				    return result;
			    };
			    auto const info = s_allocations.GetOrCreate(key, CreateAllocationInfo);
			    return logical_device->GetUpperPool(
			        D3D12_HEAP_TYPE_DEFAULT,
			        attachment ? D3D12_HEAP_FLAG_ALLOW_ONLY_RT_DS_TEXTURES :
			                     D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES,
			        UpperBlockSize(info.SizeInBytes)
			    );
		    }()
		};
		Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
		auto const result = logical_device->GetAllocator()->CreateResource(
		    &allocation_desc,
		    &desc,
		    D3D12_RESOURCE_STATE_COMMON,
		    attachment ? &optimized_clear : nullptr,
		    &allocation,
		    IID_NULL,
		    nullptr
		);
		if (FAILED(result)) {
			auto com_error = fyuu_rhi::d3d12::FromCOMError(result);
			logical_device->WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format(
			        "D3D12MA::CreateResource failed for a texture ({}x{}x{}, {} mip levels, "
					"DXGI format {}, {} samples, HRESULT 0x{:08X}): {}",
			        width,
			        height,
			        depth_or_array_layers,
			        mip_levels,
			        static_cast<UINT>(desc.Format),
			        desc.SampleDesc.Count,
			        static_cast<UINT>(result),
			        com_error.what()
			    )
			);
			throw com_error;
		}

		if (attachment) {
			auto* resource = allocation->GetResource();
			HRESULT data_result;
			if (depth_stencil) {
				data_result = resource->SetPrivateData(
				    d3d12::s_depth_stencil_clear_data_key,
				    sizeof(depth_stencil_clear),
				    &depth_stencil_clear
				);
			} else {
				data_result = resource->SetPrivateData(
				    d3d12::s_color_clear_data_key,
				    sizeof(color_clear),
				    &color_clear
				);
			}
			if (FAILED(data_result)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(data_result);
				logical_device->WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "SetPrivateData failed for the D3D12 attachment clear value (HRESULT "
						"0x{:08X}): {}",
				        static_cast<UINT>(data_result),
				        com_error.what()
				    )
				);
				throw com_error;
			}
		}
		return {logical_device, std::move(allocation)};
	}

	[[nodiscard]] d3d12::Sampler CreateSampler<d3d12::LogicalDevice>::operator()(
	    SamplerDescriptor const& descriptor
	) const {
		if (!logical_device) {
			throw std::logic_error("Cannot create a sampler on an empty D3D12 logical device");
		}
		auto Reject = [&](char const* message,
		                  std::source_location const& location =
		                      std::source_location::current()) {
			logical_device->WriteLog(
			        log::Level::Error,
			        std::format(
			            "D3D12 sampler validation failed (LOD [{}, {}], anisotropy {}): {}",
			            descriptor.min_lod,
			            descriptor.max_lod,
			            descriptor.max_anisotropy,
			            message
			        ),
			        location
			    );
			throw std::invalid_argument(message);
		};
		ValidateSamplerDescriptor(descriptor, Reject);

		D3D12_SAMPLER_DESC sampler_desc{
		    .Filter = BuildFilter(
		        descriptor.mag_filter,
		        descriptor.min_filter,
		        descriptor.mipmap_filter,
		        descriptor.max_anisotropy,
		        descriptor.compare_function
		    ),
		    .AddressU = SamplerAddressMode(descriptor.address_mode_u),
		    .AddressV = SamplerAddressMode(descriptor.address_mode_v),
		    .AddressW = SamplerAddressMode(descriptor.address_mode_w),
		    .MaxAnisotropy = std::min<UINT>(descriptor.max_anisotropy, 16u),
		    .ComparisonFunc = ComparisonOperation(descriptor.compare_function),
		    .MinLOD = descriptor.min_lod,
		    .MaxLOD = descriptor.max_lod
		};
		constexpr d3d12::DescriptorType types[]{d3d12::DescriptorType::Sampler};
		auto native = logical_device->AllocateDescriptors(types);
		logical_device->GetDevice()->CreateSampler(&sampler_desc, native->GetHostHandle());
		return native;
	}
} // namespace fyuu_rhi

namespace {
	struct RejectView {
		fyuu_rhi::d3d12::LogicalDevice const& logical_device;

		[[noreturn]] void operator()(
		    char const* message,
		    std::source_location const& location = std::source_location::current()
		) const {
			logical_device->WriteLog(
			        fyuu_rhi::log::Level::Error,
			        std::format("D3D12 view validation failed: {}", message),
			        location
			    );
			throw std::invalid_argument(message);
		}
	};

	/** @brief Requests all CPU descriptors required by a buffer or texture view at once. */
	[[nodiscard]] fyuu_rhi::d3d12::Descriptor AllocateViewDescriptors(
	    fyuu_rhi::d3d12::LogicalDevice const& device,
	    bool srv,
	    bool uav,
	    std::optional<fyuu_rhi::d3d12::DescriptorType> attachment = {}
	) {
		using fyuu_rhi::d3d12::DescriptorType;
		std::array<DescriptorType, 3> types;
		std::size_t count = 0;
		if (srv) {
			types[count++] = DescriptorType::SRV;
		}
		if (uav) {
			types[count++] = DescriptorType::UAV;
		}
		if (attachment) {
			types[count++] = *attachment;
		}
		return device->AllocateDescriptors({types.data(), count});
	}

	/** @brief Query typed buffer support before calling the void descriptor creation APIs. */
	[[nodiscard]] UINT BufferElementSize(
	    DXGI_FORMAT format,
	    bool srv,
	    bool uav,
	    RejectView const& Reject
	) {
		if (format == DXGI_FORMAT_R32_TYPELESS) {
			return sizeof(UINT);
		}
		auto key = std::tuple{Reject.logical_device->GetDeviceID(), format};
		using Key = decltype(key);
		static thread_local fyuu_rhi::cache::
		    QueryCache<Key, D3D12_FORMAT_SUPPORT1, 64u, boost::hash<Key>>
		        s_support;
		auto const CreateFormatSupport = [&]() {
			D3D12_FEATURE_DATA_FORMAT_SUPPORT support{.Format = format};
			auto const status = Reject.logical_device->GetDevice()->CheckFeatureSupport(
			    D3D12_FEATURE_FORMAT_SUPPORT,
			    &support,
			    sizeof(support)
			);
			if (FAILED(status)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(status);
				Reject.logical_device->WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format("D3D12 buffer view format query failed: {}", com_error.what())
				);
				throw com_error;
			}
			return support.Support1;
		};
		auto const support = s_support.GetOrCreate(key, CreateFormatSupport);
		if (!(support & D3D12_FORMAT_SUPPORT1_BUFFER) ||
		    (srv && !(support & D3D12_FORMAT_SUPPORT1_SHADER_LOAD)) ||
		    (uav && !(support & D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW))) {
			Reject("Unsupported D3D12 typed buffer view format");
		}
		return D3D12_PROPERTY_LAYOUT_FORMAT_TABLE::GetBitsPerUnit(format) / 8u;
	}

	/** @brief Converts a validated texture range into native descriptors during creation. */
	struct TextureViewRange {
		UINT mip;
		UINT mip_count;
		UINT first_layer;
		UINT layer_count;

		/** @brief Resolve a view against the actual allocation, including array and MSAA dimensions. */
		[[nodiscard]] D3D12_SRV_DIMENSION Dimension(
		    D3D12_RESOURCE_DESC const& desc,
		    fyuu_rhi::ResourceFlags const& flags,
		    RejectView const& Reject
		) const {
			using Bits = fyuu_rhi::ResourceFlagBits;
			if (flags.HasMultipleInRange(Bits::TextureView1D, Bits::TextureView3D)) {
				Reject("A texture view cannot specify multiple dimensions");
			}
			bool const cube = flags.Contains(Bits::TextureViewCube);
			bool const cubes = flags.Contains(Bits::TextureViewCubeArray);
			bool const array = flags.Contains(Bits::TextureView2DArray);
			if ((flags.Contains(Bits::TextureView1D) &&
			     desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE1D) ||
			    ((flags.Contains(Bits::TextureView2D) || array || cube || cubes) &&
			     desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D) ||
			    (flags.Contains(Bits::TextureView3D) &&
			     desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE3D)) {
				Reject("The view dimension does not match the D3D12 texture");
			}
			if (desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE1D) {
				return desc.DepthOrArraySize > 1 ? D3D12_SRV_DIMENSION_TEXTURE1DARRAY :
				                                   D3D12_SRV_DIMENSION_TEXTURE1D;
			}
			if (desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D) {
				auto const depth = std::max(1u, static_cast<UINT>(desc.DepthOrArraySize) >> mip);
				if (first_layer + layer_count > depth) {
					Reject("The requested W slices exceed the selected D3D12 mip depth");
				}
				if (flags.Contains(Bits::TextureBinding) &&
				    (first_layer || (layer_count != 1 && layer_count != depth))) {
					Reject("A D3D12 3D SRV covers the entire mip depth");
				}
				return D3D12_SRV_DIMENSION_TEXTURE3D;
			}
			if (cube || cubes) {
				if (desc.SampleDesc.Count != 1 || desc.Width != desc.Height || first_layer % 6 ||
				    layer_count % 6 || (cube && (first_layer || layer_count != 6))) {
					Reject(
					    "A D3D12 cube view requires complete groups of six square, single-sampled "
					    "faces"
					);
				}
				return cube ? D3D12_SRV_DIMENSION_TEXTURECUBE :
				              D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
			}
			if (flags.Contains(Bits::TextureView2D) && layer_count != 1) {
				Reject("A 2D view requires one array layer");
			}
			bool const layered = array || desc.DepthOrArraySize > 1;
			if (desc.SampleDesc.Count > 1) {
				return layered ? D3D12_SRV_DIMENSION_TEXTURE2DMSARRAY :
				                 D3D12_SRV_DIMENSION_TEXTURE2DMS;
			}
			return layered ? D3D12_SRV_DIMENSION_TEXTURE2DARRAY : D3D12_SRV_DIMENSION_TEXTURE2D;
		}

		[[nodiscard]] D3D12_SHADER_RESOURCE_VIEW_DESC SRV(
		    D3D12_SRV_DIMENSION dimension,
		    DXGI_FORMAT format,
		    UINT plane
		) const {
			using NativeSRV = CD3DX12_SHADER_RESOURCE_VIEW_DESC;

			switch (dimension) {
				case D3D12_SRV_DIMENSION_TEXTURE1D:
					return NativeSRV::Tex1D(format, mip_count, mip);
				case D3D12_SRV_DIMENSION_TEXTURE1DARRAY:
					return NativeSRV::Tex1DArray(format, layer_count, mip_count, first_layer, mip);
				case D3D12_SRV_DIMENSION_TEXTURE2D:
					return NativeSRV::Tex2D(format, mip_count, mip, plane);
				case D3D12_SRV_DIMENSION_TEXTURE2DARRAY:
					return NativeSRV::Tex2DArray(
					    format,
					    layer_count,
					    mip_count,
					    first_layer,
					    mip,
					    plane
					);
				case D3D12_SRV_DIMENSION_TEXTURE2DMS:
					return NativeSRV::Tex2DMS(format);
				case D3D12_SRV_DIMENSION_TEXTURE2DMSARRAY:
					return NativeSRV::Tex2DMSArray(format, layer_count, first_layer);
				case D3D12_SRV_DIMENSION_TEXTURE3D:
					return NativeSRV::Tex3D(format, mip_count, mip);
				case D3D12_SRV_DIMENSION_TEXTURECUBE:
					return NativeSRV::TexCube(format, mip_count, mip);
				case D3D12_SRV_DIMENSION_TEXTURECUBEARRAY:
					return NativeSRV::TexCubeArray(
					    format,
					    layer_count / 6u,
					    mip_count,
					    first_layer,
					    mip
					);
				default:
					throw std::logic_error("Invalid D3D12 texture SRV dimension");
			}
		}

		[[nodiscard]] D3D12_UNORDERED_ACCESS_VIEW_DESC UAV(
		    D3D12_SRV_DIMENSION dimension,
		    DXGI_FORMAT format
		) const {
			using NativeUAV = CD3DX12_UNORDERED_ACCESS_VIEW_DESC;

			switch (dimension) {
				case D3D12_SRV_DIMENSION_TEXTURE1D:
					return NativeUAV::Tex1D(format, mip);
				case D3D12_SRV_DIMENSION_TEXTURE1DARRAY:
					return NativeUAV::Tex1DArray(format, layer_count, first_layer, mip);
				case D3D12_SRV_DIMENSION_TEXTURE2D:
					return NativeUAV::Tex2D(format, mip);
				case D3D12_SRV_DIMENSION_TEXTURE2DARRAY:
					return NativeUAV::Tex2DArray(format, layer_count, first_layer, mip);
				case D3D12_SRV_DIMENSION_TEXTURE3D:
					return NativeUAV::Tex3D(format, layer_count, first_layer, mip);
				default:
					throw std::logic_error("Invalid D3D12 texture UAV dimension");
			}
		}

		[[nodiscard]] D3D12_RENDER_TARGET_VIEW_DESC RTV(
		    D3D12_SRV_DIMENSION dimension,
		    DXGI_FORMAT format
		) const {

			D3D12_RENDER_TARGET_VIEW_DESC desc{.Format = format};
			switch (dimension) {
				case D3D12_SRV_DIMENSION_TEXTURE1D:
					desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE1D;
					desc.Texture1D = {mip};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE1DARRAY:
					desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE1DARRAY;
					desc.Texture1DArray = {mip, first_layer, layer_count};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2D:
					desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
					desc.Texture2D = {mip, 0};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2DARRAY:
					desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
					desc.Texture2DArray = {mip, first_layer, layer_count, 0};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2DMS:
					desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMS;
					desc.Texture2DMS = {};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2DMSARRAY:
					desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMSARRAY;
					desc.Texture2DMSArray = {first_layer, layer_count};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE3D:
					desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE3D;
					desc.Texture3D = {mip, first_layer, layer_count};
					break;
				default:
					throw std::logic_error("Invalid D3D12 render target dimension");
			}
			return desc;
		}

		[[nodiscard]] D3D12_DEPTH_STENCIL_VIEW_DESC DSV(
		    D3D12_SRV_DIMENSION dimension,
		    DXGI_FORMAT format,
		    fyuu_rhi::ResourceFlags const& flags
		) const {

			D3D12_DEPTH_STENCIL_VIEW_DESC desc{.Format = format};
			switch (dimension) {
				case D3D12_SRV_DIMENSION_TEXTURE1D:
					desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE1D;
					desc.Texture1D = {mip};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE1DARRAY:
					desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE1DARRAY;
					desc.Texture1DArray = {mip, first_layer, layer_count};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2D:
					desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
					desc.Texture2D = {mip};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2DARRAY:
					desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
					desc.Texture2DArray = {mip, first_layer, layer_count};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2DMS:
					desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DMS;
					desc.Texture2DMS = {};
					break;
				case D3D12_SRV_DIMENSION_TEXTURE2DMSARRAY:
					desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DMSARRAY;
					desc.Texture2DMSArray = {first_layer, layer_count};
					break;
				default:
					throw std::logic_error("Invalid D3D12 depth/stencil dimension");
			}
			if (flags.Contains(fyuu_rhi::ResourceFlagBits::TextureViewAspectDepthOnly)) {
				desc.Flags = D3D12_DSV_FLAG_READ_ONLY_DEPTH;
			} else if (flags.Contains(fyuu_rhi::ResourceFlagBits::TextureViewAspectStencilOnly)) {
				desc.Flags = D3D12_DSV_FLAG_READ_ONLY_STENCIL;
			}
			return desc;
		}
	};
} // namespace

namespace fyuu_rhi {
	[[nodiscard]] d3d12::View CreateBufferView<d3d12::Resource>::operator()(
	    std::size_t offset,
	    std::size_t range,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		RejectView const Reject{resource.logical_device};
		auto const buffer_size =
		    static_cast<std::size_t>(resource.allocation->GetResource()->GetDesc().Width);
		if (!range || offset > buffer_size || range > buffer_size - offset) {
			Reject("The D3D12 buffer view exceeds the buffer size");
		}
		bool const uav =
		    flags.Contains(Bits::StorageBinding) || flags.Contains(Bits::StorageTexelBuffer);
		bool const srv = !uav || flags.Contains(Bits::TextureBinding) ||
		    flags.Contains(Bits::UniformTexelBuffer);
		if (flags.Contains(Bits::RenderAttachment)) {
			Reject("A D3D12 buffer view cannot be a render attachment");
		}
		if (uav &&
		    !(resource.allocation->GetResource()->GetDesc().Flags &
		      D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) {
			Reject("The D3D12 buffer was not created for unordered access");
		}
		auto const format = d3d12::TextureFormat(flags, Reject, DXGI_FORMAT_R32_TYPELESS);
		bool const raw = format == DXGI_FORMAT_R32_TYPELESS;
		if (raw && offset % D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT) {
			Reject("A D3D12 raw buffer view requires a 16-byte aligned offset");
		}
		auto const stride = BufferElementSize(format, srv, uav, Reject);
		if (!stride || offset % stride || range % stride) {
			Reject("D3D12 buffer view offset and size must align to the element size");
		}
		if (range / stride > (UINT64{1} << D3D12_REQ_BUFFER_RESOURCE_TEXEL_COUNT_2_TO_EXP)) {
			Reject("The D3D12 buffer view exceeds the element count limit");
		}
		auto const first = offset / stride;
		auto const count = static_cast<UINT>(range / stride);
		auto view = AllocateViewDescriptors(resource.logical_device, srv, uav);
		auto* device = resource.logical_device->GetDevice();
		auto* buffer = resource.allocation->GetResource();
		if (srv) {
			using SRV = CD3DX12_SHADER_RESOURCE_VIEW_DESC;
			auto const desc =
			    raw ? SRV::RawBuffer(count, first) : SRV::TypedBuffer(format, count, first);
			device->CreateShaderResourceView(
			    buffer, &desc, view->Find(d3d12::DescriptorType::SRV)->GetHostHandle()
			);
		}
		if (uav) {
			using UAV = CD3DX12_UNORDERED_ACCESS_VIEW_DESC;
			auto const desc =
			    raw ? UAV::RawBuffer(count, first) : UAV::TypedBuffer(format, count, first);
			device->CreateUnorderedAccessView(
			    buffer, nullptr, &desc, view->Find(d3d12::DescriptorType::UAV)->GetHostHandle()
			);
		}
		return {std::move(view), resource.allocation};
	}

	[[nodiscard]] d3d12::View CreateTextureView<d3d12::Resource>::operator()(
	    std::size_t base_mip_lvl,
	    std::size_t mip_lvl_cnt,
	    std::size_t base_arr_layer,
	    std::size_t arr_layer_cnt,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		auto const& device = resource.logical_device;
		auto* texture = resource.allocation->GetResource();
		auto const desc = texture->GetDesc();
		RejectView const Reject{device};
		auto const mip_levels = static_cast<std::size_t>(desc.MipLevels);
		auto const layers = static_cast<std::size_t>(desc.DepthOrArraySize);
		if (base_mip_lvl >= mip_levels || mip_lvl_cnt > mip_levels - base_mip_lvl ||
		    base_arr_layer >= layers || arr_layer_cnt > layers - base_arr_layer) {
			Reject("The D3D12 texture view exceeds the texture extent");
		}
		bool const srv = flags.Contains(Bits::TextureBinding);
		bool const uav = flags.Contains(Bits::StorageBinding);
		bool const attachment = flags.Contains(Bits::RenderAttachment);
		if (!srv && !uav && !attachment) {
			Reject("A D3D12 texture view requires a binding or attachment usage");
		}
		if ((uav || attachment) && mip_lvl_cnt != 1) {
			Reject("D3D12 storage and attachment views select one mip level");
		}
		auto const format = d3d12::TextureFormat(flags, Reject);
		auto const depth = DepthViewFormats(format);
		bool const is_depth = depth.resource != DXGI_FORMAT_UNKNOWN;
		if (desc.Format != format && desc.Format != depth.resource) {
			Reject("The view format does not match the D3D12 texture");
		}
		if (srv &&
		    ((desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) ||
		     (is_depth && desc.Format != depth.resource))) {
			Reject("The D3D12 texture was not created for shader access");
		}
		if (uav && !(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) {
			Reject("The D3D12 texture was not created for unordered access");
		}
		auto const attachment_flag = is_depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL :
		                                        D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		if (attachment && !(desc.Flags & attachment_flag)) {
			Reject("The D3D12 texture was not created as an attachment");
		}
		bool const stencil = flags.Contains(Bits::TextureViewAspectStencilOnly) ||
		    flags.Contains(Bits::TextureViewAspectPlane1Only);
		if (flags.HasMultipleInRange(
		        Bits::TextureViewAspectAll,
		        Bits::TextureViewAspectPlane2Only
		    ) ||
		    flags.Contains(Bits::TextureViewAspectPlane2Only) || (stencil && !depth.stencil) ||
		    (flags.Contains(Bits::TextureViewAspectDepthOnly) && !is_depth)) {
			Reject("The requested aspect is invalid for this D3D12 texture");
		}

		TextureViewRange const range{
		    .mip = static_cast<UINT>(base_mip_lvl),
		    .mip_count = static_cast<UINT>(mip_lvl_cnt),
		    .first_layer = static_cast<UINT>(base_arr_layer),
		    .layer_count = static_cast<UINT>(arr_layer_cnt)
		};
		auto dimension = range.Dimension(desc, flags, Reject);
		auto const target = is_depth ? d3d12::DescriptorType::DSV : d3d12::DescriptorType::RTV;
		auto view = AllocateViewDescriptors(
		    device, srv, uav, attachment ? std::optional{target} : std::nullopt
		);
		if (srv) {
			auto const srv_format = stencil ? depth.stencil : (is_depth ? depth.depth : format);
			auto const native = range.SRV(dimension, srv_format, stencil ? 1u : 0u);
			device->GetDevice()->CreateShaderResourceView(
			    texture, &native, view->Find(d3d12::DescriptorType::SRV)->GetHostHandle()
			);
		}
		/// @brief Cube faces are array slices for non-sampling descriptors.
		if (dimension == D3D12_SRV_DIMENSION_TEXTURECUBE ||
		    dimension == D3D12_SRV_DIMENSION_TEXTURECUBEARRAY) {
			dimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
		}
		if (uav) {
			auto const native = range.UAV(dimension, format);
			device->GetDevice()->CreateUnorderedAccessView(
			    texture, nullptr, &native, view->Find(d3d12::DescriptorType::UAV)->GetHostHandle()
			);
		}
		if (!attachment) {
			return {std::move(view), resource.allocation};
		}

		auto const handle = view->Find(target)->GetHostHandle();
		if (is_depth) {
			auto const native = range.DSV(dimension, format, flags);
			device->GetDevice()->CreateDepthStencilView(texture, &native, handle);
		} else {
			auto const native = range.RTV(dimension, format);
			device->GetDevice()->CreateRenderTargetView(texture, &native, handle);
		}
		return {std::move(view), resource.allocation};
	}
} // namespace fyuu_rhi
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__) && !defined(FYUU_RHI_MEASURE_STORAGE)
