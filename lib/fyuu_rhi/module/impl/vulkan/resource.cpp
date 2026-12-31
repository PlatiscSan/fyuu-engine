module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <cstring>

#include <cmath>
#include <limits>

#include <cstdint>
#include <tuple>
#include <type_traits>

#include <array>

#include <variant>

#include <string_view>

#include <source_location>

#include <span>

#include <bit>
#endif // !defined(__cpp_lib_modules)
#include <boost/container_hash/hash.hpp>
#include <boost/scope/scope_fail.hpp>
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_format_traits.hpp>
#include <vulkan/vulkan_shared.hpp>
#undef Always
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#define VMA_IMPLEMENTATION
#include <vma/vk_mem_alloc.h>
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :core;
import :cache_lru;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :resource_validation;
import :instance_dispatching;
import :vulkan_instance;
import :vulkan_logical_device;
import :vulkan_resource;
import :vulkan_utility;

namespace fyuu_rhi::vulkan {
	Resource::operator bool() const noexcept {
		return !std::holds_alternative<std::nullptr_t>(get());
	}

	vk::AccelerationStructureTypeKHR AccelerationBuildInfo::GetType() const noexcept {
		return instance_input ? vk::AccelerationStructureTypeKHR::eTopLevel :
		                        vk::AccelerationStructureTypeKHR::eBottomLevel;
	}

	void ResourceHeader::internalDestroy(
	    ResourceHeader const& header,
	    ResourceHandle const& resource
	) noexcept {
		std::visit(
		    [&header]<class Handle>(Handle handle) {
			    if constexpr (std::is_same_v<Handle, vk::Buffer>) {
				    vmaDestroyBuffer(header.logical_device.get(), handle, header.allocation);
			    } else if constexpr (std::is_same_v<Handle, vk::Image>) {
				    vmaDestroyImage(header.logical_device.get(), handle, header.allocation);
			    } else if constexpr (std::is_same_v<Handle, vk::AccelerationStructureKHR>) {
				    auto device = header.logical_device.GetDevice();
				    device->destroyAccelerationStructureKHR(
				        handle,
				        nullptr,
				        device.GetDispatcher()
				    );
				    vmaDestroyBuffer(
				        header.logical_device.get(),
				        std::get<AccelerationBuildInfo>(header.metadata).storage,
				        header.allocation
				    );
			    }
		    },
		    resource
		);
	}

	Resource::Resource(
	    vk::Buffer buffer,
	    LogicalDevice const& device,
	    ::VmaAllocation allocation,
	    BufferInfo const& info
	) : Base(buffer, ResourceHeader{device, allocation, info}) {
	}

	Resource::Resource(
	    vk::Image image,
	    LogicalDevice const& device,
	    ::VmaAllocation allocation,
	    ImageInfo const& info
	) : Base(image, ResourceHeader{device, allocation, info}) {
	}

	Resource::Resource(
	    vk::AccelerationStructureKHR structure,
	    LogicalDevice const& device,
	    ::VmaAllocation allocation,
	    AccelerationBuildInfo&& build
	) : Base(structure, ResourceHeader{device, allocation, std::move(build)}) {
	}

	LogicalDevice Resource::GetLogicalDevice() const noexcept {
		return getHeader().logical_device;
	}

	::VmaAllocation Resource::GetAllocation() const noexcept {
		return getHeader().allocation;
	}

	BufferInfo Resource::GetBufferInfo() const {
		return std::get<BufferInfo>(getHeader().metadata);
	}

	vk::ImageUsageFlags Resource::GetImageUsage() const {
		return std::get<ImageInfo>(getHeader().metadata).usage;
	}

	ImageInfo Resource::GetImageInfo() const {
		return std::get<ImageInfo>(getHeader().metadata);
	}

	TextureClearValue Resource::GetClearValue() const noexcept {
		if (!std::holds_alternative<vk::Image>(get())) {
			return {};
		}
		return std::get<ImageInfo>(getHeader().metadata).clear_value;
	}

	AccelerationBuildInfo Resource::GetBuildInfo() const {
		if (std::holds_alternative<std::nullptr_t>(get())) {
			throw std::logic_error("Cannot query an empty Vulkan resource");
		}
		return std::visit(
		    []<class Data>(Data const& data) -> AccelerationBuildInfo const& {
			    if constexpr (std::is_same_v<Data, AccelerationBuildInfo>) {
				    return data;
			    } else {
				    throw std::logic_error(
				        "Only an acceleration structure has build parameters"
				    );
			    }
		    },
		    getHeader().metadata
		);
	}

	/** @brief Describes the same packed vertices or instances for sizing and command recording. */
	[[nodiscard]] vk::AccelerationStructureGeometryKHR AccelerationGeometry(
	    vk::AccelerationStructureTypeKHR type,
	    vk::DeviceAddress address,
	    std::uint32_t count
	) noexcept {
		if (type == vk::AccelerationStructureTypeKHR::eBottomLevel) {
			return {
			    vk::GeometryTypeKHR::eTriangles,
			    vk::AccelerationStructureGeometryTrianglesDataKHR{
			        vk::Format::eR32G32B32Sfloat,
			        vk::DeviceOrHostAddressConstKHR{address},
			        sizeof(float) * 3u,
			        count * 3u - 1u,
			        vk::IndexType::eNoneKHR
			    },
			    vk::GeometryFlagBitsKHR::eOpaque
			};
		}
		return {
		    vk::GeometryTypeKHR::eInstances,
		    vk::AccelerationStructureGeometryInstancesDataKHR{
		        vk::False,
		        vk::DeviceOrHostAddressConstKHR{address}
		    }
		};
	}
} // namespace fyuu_rhi::vulkan

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace {
	/** @brief Translates a sampler filtering mode to Vulkan. */
	[[nodiscard]] vk::Filter SamplerFilter(fyuu_rhi::FilterMode mode) noexcept {
		return mode == fyuu_rhi::FilterMode::Nearest ? vk::Filter::eNearest : vk::Filter::eLinear;
	}

	/** @brief Translates a sampler mip filtering mode to Vulkan. */
	[[nodiscard]] vk::SamplerMipmapMode SamplerMipmapMode(
	    fyuu_rhi::MipmapFilterMode mode
	) noexcept {
		return mode == fyuu_rhi::MipmapFilterMode::Nearest ? vk::SamplerMipmapMode::eNearest :
		                                                     vk::SamplerMipmapMode::eLinear;
	}

	/** @brief Translates a sampler address mode to Vulkan. */
	[[nodiscard]] vk::SamplerAddressMode SamplerAddressMode(fyuu_rhi::AddressMode mode) noexcept {
		switch (mode) {
			case fyuu_rhi::AddressMode::Repeat:
				return vk::SamplerAddressMode::eRepeat;
			case fyuu_rhi::AddressMode::MirroredRepeat:
				return vk::SamplerAddressMode::eMirroredRepeat;
			case fyuu_rhi::AddressMode::Unknown:
			case fyuu_rhi::AddressMode::ClampToEdge:
				return vk::SamplerAddressMode::eClampToEdge;
		}
		return vk::SamplerAddressMode::eClampToEdge;
	}

	/** @brief Translates a sampler comparison function to Vulkan. */
	[[nodiscard]] vk::CompareOp SamplerComparisonOperation(
	    fyuu_rhi::CompareFunction function
	) noexcept {
		switch (function) {
			case fyuu_rhi::CompareFunction::Never:
				return vk::CompareOp::eNever;
			case fyuu_rhi::CompareFunction::Less:
				return vk::CompareOp::eLess;
			case fyuu_rhi::CompareFunction::Equal:
				return vk::CompareOp::eEqual;
			case fyuu_rhi::CompareFunction::LessEqual:
				return vk::CompareOp::eLessOrEqual;
			case fyuu_rhi::CompareFunction::Greater:
				return vk::CompareOp::eGreater;
			case fyuu_rhi::CompareFunction::NotEqual:
				return vk::CompareOp::eNotEqual;
			case fyuu_rhi::CompareFunction::GreaterEqual:
				return vk::CompareOp::eGreaterOrEqual;
			case fyuu_rhi::CompareFunction::Always:
				return vk::CompareOp::eAlways;
			case fyuu_rhi::CompareFunction::Unknown:
				return vk::CompareOp::eNever;
		}
		return vk::CompareOp::eNever;
	}

	/** @brief Translates validated allocation policies to VMA flags. */
	[[nodiscard]] VmaAllocationCreateInfo AllocationInfo(
	    fyuu_rhi::ResourceFlags const& flags,
	    ::VmaPool pool = nullptr
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		VmaAllocationCreateFlags allocation_flags{};
		if (flags.Contains(Bits::HostVisible)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
		} else if (flags.Contains(Bits::DeviceReadback)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT;
		}
		if (flags.Contains(Bits::DedicatedAllocation)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
		} else if (flags.Contains(Bits::UndedicatedAllocation)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_NEVER_ALLOCATE_BIT;
		}
		if (flags.Contains(Bits::AllocationWithinBudget)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT;
		}
		if (flags.Contains(Bits::AllocationAliasAllowed)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_CAN_ALIAS_BIT;
		}
		if (flags.Contains(Bits::MinOffsetAllocation)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_STRATEGY_MIN_OFFSET_BIT;
		} else if (flags.Contains(Bits::BestFitAllocation)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_STRATEGY_BEST_FIT_BIT;
		} else if (flags.Contains(Bits::FirstFitAllocation)) {
			allocation_flags |= VMA_ALLOCATION_CREATE_STRATEGY_FIRST_FIT_BIT;
		}
		if (pool) {
			allocation_flags |= VMA_ALLOCATION_CREATE_UPPER_ADDRESS_BIT;
		}
		return {
		    .flags = allocation_flags,
		    .usage = flags.Contains(Bits::DeviceLocal) ? VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE :
		                                                 VMA_MEMORY_USAGE_AUTO,
		    .pool = pool
		};
	}
} // namespace

namespace fyuu_rhi {
	vulkan::Resource CreateBuffer<vulkan::LogicalDevice>::operator()(
	    std::size_t size_in_bytes,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		using Usage = vk::BufferUsageFlagBits;
		if (!logical_device) {
			throw std::logic_error("Cannot create a buffer on an empty Vulkan logical device");
		}

		auto LogValidationError = [this, size_in_bytes](
		                              std::string_view message,
		                              std::source_location const& location =
		                                  std::source_location::current()
		                          ) {
			logical_device.GetDevice().WriteLog(
			    log::Level::Error,
			    location,
			    "Vulkan buffer validation failed ({} bytes): {}",
			    size_in_bytes,
			    message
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
			Reject("Vulkan buffer size must be positive");
		}
		if (flags.Contains(Bits::AccelerationStructure)) {
			Reject("Use the dedicated BLAS or TLAS creation method");
		}

		vk::BufferUsageFlags usage{};
		auto AddUsage = [&](Bits flag, Usage bit) {
			if (flags.Contains(flag)) {
				usage |= bit;
			}
		};
		AddUsage(Bits::CopySRC, Usage::eTransferSrc);
		AddUsage(Bits::CopyDST, Usage::eTransferDst);
		AddUsage(Bits::UniformTexelBuffer, Usage::eUniformTexelBuffer);
		AddUsage(Bits::StorageTexelBuffer, Usage::eStorageTexelBuffer);
		AddUsage(Bits::UniformBuffer, Usage::eUniformBuffer);
		AddUsage(Bits::StorageBuffer, Usage::eStorageBuffer);
		AddUsage(Bits::IndexBuffer, Usage::eIndexBuffer);
		AddUsage(Bits::VertexBuffer, Usage::eVertexBuffer);
		AddUsage(Bits::IndirectBuffer, Usage::eIndirectBuffer);

		if (flags.Contains(Bits::AccelerationStructureInput)) {
			auto device = logical_device.GetDevice();
			auto physical = device.GetPhysicalDevice();
			if (!GetCapabilities<vulkan::PhysicalDevice>{physical}().acceleration_structure) {
				constexpr auto message =
				    "Vulkan acceleration structure buffers are unsupported by this device";
				LogValidationError(message);
				throw std::runtime_error(message);
			}
			usage |= Usage::eShaderDeviceAddress;
			usage |= Usage::eAccelerationStructureBuildInputReadOnlyKHR;
		}
		if (!usage) {
			Reject("A Vulkan buffer requires at least one buffer usage");
		}
		ValidateAllocationFlags(flags, Reject);

		auto CheckResult = [this, size_in_bytes](
		                       vk::Result result,
		                       std::string_view operation,
		                       char const* message,
		                       std::source_location const& location =
		                           std::source_location::current()
		                   ) {
			if (result != vk::Result::eSuccess) {
				vk::SystemError error{vk::make_error_code(result), message};
				logical_device.GetDevice().WriteLog(
				    log::Level::Error,
				    location,
				    "{} failed for a buffer ({} bytes, VkResult {}): {}",
				    operation,
				    size_in_bytes,
				    static_cast<int>(result),
				    error.what()
				);
				throw error;
			}
		};
		/** @brief WriteBuffer copies staged bytes into host-visible targets on the GPU. */
		auto const native_usage = flags.Contains(Bits::HostVisible) ?
		    usage | Usage::eTransferDst : usage;
		vk::BufferCreateInfo const buffer_info{{}, size_in_bytes, native_usage};
		::VmaPool pool{};
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			if (buffer_info.size > (vk::DeviceSize{1} << 63)) {
				constexpr auto message = "Upper-stack buffer block size exceeds 64 bits";
				LogValidationError(message);
				throw std::length_error(message);
			}
			auto const request = AllocationInfo(flags);
			std::uint32_t memory_type{};
			auto const result = static_cast<vk::Result>(vmaFindMemoryTypeIndexForBufferInfo(
			    logical_device.get(),
			    buffer_info,
			    &request,
			    &memory_type
			));
			CheckResult(
			    result,
			    "vmaFindMemoryTypeIndexForBufferInfo",
			    "VMA buffer memory type selection failed"
			);
			pool = logical_device.GetUpperPool(
			    vk::ObjectType::eBuffer,
			    memory_type,
			    buffer_info.size
			);
		}
		auto const allocation_info = AllocationInfo(flags, pool);

		::VkBuffer buffer{};
		::VmaAllocation allocation{};
		auto Allocate = [&](VmaAllocationCreateInfo const& info) {
			return static_cast<vk::Result>(vmaCreateBuffer(
			    logical_device.get(),
			    buffer_info,
			    &info,
			    &buffer,
			    &allocation,
			    nullptr
			));
		};

		bool const large_upload = size_in_bytes >= 16u * 1024u * 1024u &&
		    usage == Usage::eTransferSrc && flags.Contains(Bits::HostVisible);
		constexpr VmaAllocationCreateFlags placement_flags =
		    VMA_ALLOCATION_CREATE_NEVER_ALLOCATE_BIT |
		    VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT | VMA_ALLOCATION_CREATE_CAN_ALIAS_BIT |
		    VMA_ALLOCATION_CREATE_STRATEGY_MASK;
		bool const explicit_placement =
		    allocation_info.pool || (allocation_info.flags & placement_flags);

		vk::Result result;
		if (large_upload && !explicit_placement) {
			/** @brief Prefer releasing large uploads without retaining a pool block.
			 * Keep the requested allocation policy intact for a retry under memory pressure.
			 */
			VmaAllocationCreateInfo const dedicated_info{
			    .flags = allocation_info.flags | VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT,
			    .usage = allocation_info.usage
			};
			result = Allocate(dedicated_info);
			if (result == vk::Result::eErrorOutOfDeviceMemory ||
			    result == vk::Result::eErrorOutOfHostMemory ||
			    result == vk::Result::eErrorTooManyObjects) {
				result = Allocate(allocation_info);
			}
		} else {
			result = Allocate(allocation_info);
		}
		CheckResult(result, "vmaCreateBuffer", "VMA buffer creation failed");
		boost::scope::scope_fail rollback{[&]() noexcept {
			vmaDestroyBuffer(logical_device.get(), buffer, allocation);
		}};
		return {vk::Buffer{buffer}, logical_device, allocation, {size_in_bytes, native_usage}};
	}

	std::uintptr_t GetBottomLevelAddress<vulkan::Resource>::operator()() const {
		if (!resource ||
		    resource.GetBuildInfo().GetType() !=
		        vk::AccelerationStructureTypeKHR::eBottomLevel) {
			throw std::logic_error("The Vulkan resource is not a BLAS");
		}
		auto const handle = std::visit(
		    []<class Handle>(Handle native) -> vk::AccelerationStructureKHR {
			    if constexpr (std::is_same_v<Handle, vk::AccelerationStructureKHR>) {
				    return native;
			    } else {
				    throw std::logic_error("Expected a Vulkan acceleration structure");
			    }
		    },
		    resource.get()
		);
		auto device = resource.GetLogicalDevice().GetDevice();
		auto const address = device->getAccelerationStructureAddressKHR(
		    vk::AccelerationStructureDeviceAddressInfoKHR{handle},
		    device.GetDispatcher()
		);
		if (!address) {
			throw std::logic_error("The resource has no BLAS address");
		}
		if (!std::in_range<std::uintptr_t>(address)) {
			throw std::overflow_error("The BLAS address exceeds uintptr_t");
		}
		return static_cast<std::uintptr_t>(address);
	}

	void MapResource<vulkan::Resource>::Unmap(
	    void* context,
	    ResourceDataRange range,
	    bool writable
	) noexcept {
		auto const* buffer = static_cast<vulkan::Resource*>(context);
		auto owner = buffer->GetLogicalDevice();
		auto const allocation = buffer->GetAllocation();
		if (writable) {
			auto const result = static_cast<vk::Result>(
			    vmaFlushAllocation(owner.get(), allocation, range.offset, range.size)
			);
			if (result != vk::Result::eSuccess) {
				owner.GetDevice().WriteLog(
				    log::Level::Error,
				    std::source_location::current(),
				    "vmaFlushAllocation failed at offset {} for {} bytes (VkResult {})",
				    range.offset,
				    range.size,
				    static_cast<int>(result)
				);
			}
		}
		vmaUnmapMemory(owner.get(), allocation);
	}

	ResourceMapping MapResource<vulkan::Resource>::operator()(ResourceDataRange range) const {
		if (!std::holds_alternative<vk::Buffer>(resource.get())) {
			throw std::invalid_argument("Map requires a Vulkan buffer");
		}
		auto const buffer_size = static_cast<std::size_t>(resource.GetBufferInfo().size);
		if (range.offset > buffer_size) {
			throw std::out_of_range("The mapped offset exceeds the Vulkan buffer size");
		}
		if (!range.size) {
			range.size = buffer_size - range.offset;
		}
		if (!range.size || range.size > buffer_size - range.offset ||
		    range.offset % fyuu_rhi::Resource::MapOffsetAlignment ||
		    range.size % fyuu_rhi::Resource::MapSizeAlignment) {
			throw std::invalid_argument(
			    "Map requires an aligned non-empty range within the Vulkan buffer"
			);
		}
		auto owner = resource.GetLogicalDevice();
		auto const allocation = resource.GetAllocation();
		void* data{};
		if (auto const result =
		        static_cast<vk::Result>(vmaMapMemory(owner.get(), allocation, &data));
		    result != vk::Result::eSuccess) {
			owner.GetDevice().LogAndThrow(result, "vmaMapMemory");
		}
		boost::scope::scope_fail rollback{[&]() noexcept {
			vmaUnmapMemory(owner.get(), allocation);
		}};
		if (auto const result = static_cast<vk::Result>(
		        vmaInvalidateAllocation(owner.get(), allocation, range.offset, range.size)
		    );
		    result != vk::Result::eSuccess) {
			owner.GetDevice().LogAndThrow(result, "vmaInvalidateAllocation");
		}
		return {
		    &resource,
		    {static_cast<std::byte*>(data) + range.offset, range.size},
		    range.offset,
		    true,
		    Unmap
		};
	}
} // namespace fyuu_rhi

namespace {
	/** @brief Sends portable and native build validation failures to the requesting device. */
	struct RejectAccelerationStructure {
		fyuu_rhi::vulkan::LogicalDevice const& logical_device;

		[[noreturn]] void operator()(
		    char const* message,
		    std::source_location const& location = std::source_location::current()
		) const {
			logical_device.GetDevice().WriteLog(
			    fyuu_rhi::log::Level::Error,
			    location,
			    "Vulkan acceleration structure validation failed: {}",
			    message
			);
			throw std::invalid_argument(message);
		}
	};

	/** @brief Checks the enabled device feature before querying extension-specific limits. */
	[[nodiscard]] vk::PhysicalDeviceAccelerationStructurePropertiesKHR AccelerationLimits(
	    fyuu_rhi::vulkan::LogicalDevice const& logical_device
	) {
		auto device = logical_device.GetDevice();
		auto physical = device.GetPhysicalDevice();
		if (!fyuu_rhi::GetCapabilities<fyuu_rhi::vulkan::PhysicalDevice>{physical}()
		         .acceleration_structure) {
			constexpr auto message =
			    "Vulkan acceleration structures are unsupported by this device";
			device.WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::runtime_error(message);
		}
		vk::PhysicalDeviceAccelerationStructurePropertiesKHR limits{};
		vk::PhysicalDeviceProperties2 properties{{}, &limits};
		physical.impl.getProperties2(&properties, physical.GetDispatcher());
		return limits;
	}

	/** @brief Sizes the build and allocates its destination and independently aligned scratch. */
	[[nodiscard]] fyuu_rhi::vulkan::Resource AllocateAccelerationStructure(
	    fyuu_rhi::vulkan::LogicalDevice const& logical_device,
	    std::uint32_t count,
	    std::uint32_t scratch_alignment,
	    fyuu_rhi::vulkan::Resource&& instance_input = {}
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		auto device = logical_device.GetDevice();
		auto const& dispatcher = device.GetDispatcher();
		fyuu_rhi::vulkan::AccelerationBuildInfo build{
		    .instance_input = std::move(instance_input),
		    .count = count
		};
		auto const type = build.GetType();
		if (!std::has_single_bit(scratch_alignment)) {
			RejectAccelerationStructure{
			    logical_device
			}("Invalid Vulkan acceleration build sizes or alignment");
		}
		auto key = std::tuple{device.GetDeviceID(), type, count};
		using Key = decltype(key);
		using Sizes = vk::AccelerationStructureBuildSizesInfoKHR;
		static thread_local fyuu_rhi::cache::QueryCache<Key, Sizes, 256u, boost::hash<Key>>
		    s_build_sizes;
		auto const CreateAccelerationBuildSizes = [&]() {
			auto const geometry = fyuu_rhi::vulkan::AccelerationGeometry(type, 0u, count);
			vk::AccelerationStructureBuildGeometryInfoKHR const query(
			    type,
			    vk::BuildAccelerationStructureFlagBitsKHR::ePreferFastTrace,
			    vk::BuildAccelerationStructureModeKHR::eBuild,
			    {},
			    {},
			    geometry
			);
			auto const result = device->getAccelerationStructureBuildSizesKHR(
			    vk::AccelerationStructureBuildTypeKHR::eDevice,
			    query,
			    count,
			    dispatcher
			);
			if (!result.accelerationStructureSize || !result.buildScratchSize) {
				RejectAccelerationStructure{
				    logical_device
				}("Invalid Vulkan acceleration build sizes or alignment");
			}
			return result;
		};
		auto const sizes = s_build_sizes.GetOrCreate(key, CreateAccelerationBuildSizes);
		auto const padding = scratch_alignment - 1u;
		if (!std::in_range<std::size_t>(sizes.accelerationStructureSize) ||
		    sizes.buildScratchSize > std::numeric_limits<std::size_t>::max() - padding) {
			constexpr auto message = "Vulkan acceleration structure sizes exceed the address space";
			device.WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::length_error(message);
		}
		auto const allocation_info = AllocationInfo(fyuu_rhi::ResourceFlags{Bits::DeviceLocal});
		vk::BufferCreateInfo const scratch_info{
		    {},
		    sizes.buildScratchSize + padding,
		    vk::BufferUsageFlagBits::eStorageBuffer | vk::BufferUsageFlagBits::eShaderDeviceAddress
		};
		::VkBuffer scratch{};
		::VmaAllocation scratch_allocation{};
		if (auto const result = static_cast<vk::Result>(vmaCreateBuffer(
		        logical_device.get(),
		        scratch_info,
		        &allocation_info,
		        &scratch,
		        &scratch_allocation,
		        nullptr
		    ));
		    result != vk::Result::eSuccess) {
			device.LogAndThrow(result, "vmaCreateBuffer for acceleration structure scratch");
		}
		{
			boost::scope::scope_fail release_scratch{[&]() noexcept {
				vmaDestroyBuffer(logical_device.get(), scratch, scratch_allocation);
			}};
			build.scratch = fyuu_rhi::vulkan::Resource{
			    vk::Buffer{scratch},
			    logical_device,
			    scratch_allocation,
			    {scratch_info.size, scratch_info.usage}
			};
		}
		vk::BufferCreateInfo const storage_info{
		    {},
		    sizes.accelerationStructureSize,
		    vk::BufferUsageFlagBits::eAccelerationStructureStorageKHR |
		        vk::BufferUsageFlagBits::eShaderDeviceAddress
		};
		::VkBuffer storage{};
		::VmaAllocation allocation{};
		if (auto const result = static_cast<vk::Result>(vmaCreateBuffer(
		        logical_device.get(),
		        storage_info,
		        &allocation_info,
		        &storage,
		        &allocation,
		        nullptr
		    ));
		    result != vk::Result::eSuccess) {
			device.LogAndThrow(result, "vmaCreateBuffer for acceleration structure storage");
		}
		boost::scope::scope_fail release_storage{[&]() noexcept {
			vmaDestroyBuffer(logical_device.get(), storage, allocation);
		}};
		build.storage = vk::Buffer{storage};
		vk::AccelerationStructureCreateInfoKHR const
		    info({}, build.storage, 0, sizes.accelerationStructureSize, type);
		vk::AccelerationStructureKHR native{};
		if (auto const result =
		        device->createAccelerationStructureKHR(&info, nullptr, &native, dispatcher);
		    result != vk::Result::eSuccess) {
			device.LogAndThrow(result, "createAccelerationStructureKHR");
		}
		boost::scope::scope_fail destroy_structure{[&]() noexcept {
			device->destroyAccelerationStructureKHR(native, nullptr, dispatcher);
		}};
		return {native, logical_device, allocation, std::move(build)};
	}
} // namespace

namespace fyuu_rhi {
	vulkan::Resource CreateBottomLevelAccelerationStructure<vulkan::LogicalDevice>::operator()(
	    std::uint32_t vertex_count
	) const {
		if (!logical_device) {
			throw std::logic_error("Cannot create a BLAS on an empty Vulkan logical device");
		}
		RejectAccelerationStructure const Reject{logical_device};
		ValidateBottomLevelAccelerationStructure(vertex_count, Reject);
		auto const count = vertex_count / 3u;
		auto const limits = AccelerationLimits(logical_device);
		if (count > limits.maxPrimitiveCount) {
			Reject("BLAS triangle count exceeds the Vulkan device limit");
		}
		return AllocateAccelerationStructure(
		    logical_device,
		    count,
		    limits.minAccelerationStructureScratchOffsetAlignment
		);
	}

	vulkan::Resource CreateTopLevelAccelerationStructure<vulkan::LogicalDevice>::operator()(
	    std::span<AccelerationStructureInstance const> instances
	) const {
		using Bits = ResourceFlagBits;
		if (!logical_device) {
			throw std::logic_error("Cannot create a TLAS on an empty Vulkan logical device");
		}
		RejectAccelerationStructure const Reject{logical_device};
		ValidateTopLevelAccelerationStructure(instances, Reject);
		auto const limits = AccelerationLimits(logical_device);
		if (instances.size() > limits.maxInstanceCount ||
		    instances.size() > std::numeric_limits<std::size_t>::max() /
		            sizeof(vk::AccelerationStructureInstanceKHR)) {
			Reject("TLAS instance count exceeds the Vulkan device or address space limit");
		}
		ResourceDataRange const range{
		    0u,
		    instances.size() * sizeof(vk::AccelerationStructureInstanceKHR)
		};
		auto input = CreateBuffer<vulkan::LogicalDevice>{
		    logical_device
		}(range.size, {Bits::HostVisible, Bits::AccelerationStructureInput});
		vulkan::UploadBuffer(input, range, [&](std::byte* destination) {
			for (auto const& instance : instances) {
				vk::AccelerationStructureInstanceKHR const entry{
				    vk::TransformMatrixKHR{
				        std::bit_cast<std::array<std::array<float, 4>, 3>>(instance.transform)
				    },
				    instance.instance_id,
				    instance.mask,
				    instance.hit_group_offset,
				    vk::GeometryInstanceFlagBitsKHR::eTriangleFacingCullDisable,
				    instance.bottom_level
				};
				std::memcpy(destination, &entry, sizeof(entry));
				destination += sizeof(entry);
			}
		});
		return AllocateAccelerationStructure(
		    logical_device,
		    static_cast<std::uint32_t>(instances.size()),
		    limits.minAccelerationStructureScratchOffsetAlignment,
		    std::move(input)
		);
	}

	vulkan::Resource CreateTexture<vulkan::LogicalDevice>::operator()(
	    std::size_t width,
	    std::size_t height,
	    std::size_t depth_or_array_layers,
	    std::size_t mip_levels,
	    ResourceFlags const& flags,
	    TextureClearValue const& clear_value
	) const {
		using Bits = ResourceFlagBits;
		using Usage = vk::ImageUsageFlagBits;
		if (!logical_device) {
			throw std::logic_error("Cannot create a texture on an empty Vulkan logical device");
		}
		auto device = logical_device.GetDevice();
		auto Reject = [&](char const* message,
		                  std::source_location const& location =
		                      std::source_location::current()) {
			device.WriteLog(
			    log::Level::Error,
			    location,
			    "Vulkan texture validation failed ({}x{}x{}, {} mip levels): {}",
			    width,
			    height,
			    depth_or_array_layers,
			    mip_levels,
			    message
			);
			throw std::invalid_argument(message);
		};
		if (!width || !height || !depth_or_array_layers || !mip_levels) {
			Reject("Vulkan texture dimensions and mip count must be positive");
		}
		if (std::max({width, height, depth_or_array_layers, mip_levels}) >
		    std::numeric_limits<std::uint32_t>::max()) {
			Reject("Vulkan texture dimensions and mip count must fit in 32 bits");
		}
		ValidateTextureFlags(flags, Reject);

		auto const image_type = flags.Contains(Bits::Texture1D) ? vk::ImageType::e1D :
		    flags.Contains(Bits::Texture2D)                     ? vk::ImageType::e2D :
		                                                          vk::ImageType::e3D;
		if (image_type == vk::ImageType::e1D && height != 1) {
			Reject("A Vulkan 1D texture requires a height of one");
		}
		bool const volume = image_type == vk::ImageType::e3D;
		auto const depth_or_layers = static_cast<std::uint32_t>(depth_or_array_layers);
		vk::Extent3D const extent{
		    static_cast<std::uint32_t>(width),
		    static_cast<std::uint32_t>(height),
		    volume ? depth_or_layers : 1u
		};
		if (mip_levels >
		    std::bit_width(std::max({extent.width, extent.height, extent.depth}))) {
			Reject("Vulkan mip count exceeds the texture extent");
		}
		vk::ImageCreateFlags image_flags{};
		bool const cube =
		    flags.Contains(Bits::TextureViewCube) || flags.Contains(Bits::TextureViewCubeArray);
		if (cube) {
			if (image_type != vk::ImageType::e2D || width != height || depth_or_layers < 6) {
				Reject("A Vulkan cube view requires at least six square 2D layers");
			}
			image_flags |= vk::ImageCreateFlagBits::eCubeCompatible;
		}
		if (flags.Contains(Bits::AllocationAliasAllowed)) {
			image_flags |= vk::ImageCreateFlagBits::eAlias;
		}
		auto const format = vulkan::TextureFormat(flags, Reject);
		bool const depth_stencil =
		    vk::hasDepthComponent(format) || vk::hasStencilComponent(format);
		bool const linear =
		    flags.Contains(Bits::HostVisible) || flags.Contains(Bits::DeviceReadback);
		auto const samples = vulkan::SampleCount(flags);
		if (samples != vk::SampleCountFlagBits::e1) {
			if (image_type != vk::ImageType::e2D || mip_levels != 1 || cube || linear) {
				Reject(
				    "Vulkan multisampling requires a non-cube, optimal 2D image with one mip "
				    "level"
				);
			}
			if (flags.Contains(Bits::StorageBinding)) {
				auto physical = device.GetPhysicalDevice();
				if (!physical.impl.getFeatures(physical.GetDispatcher())
				         .shaderStorageImageMultisample) {
					Reject("This Vulkan device does not support multisampled storage images");
				}
			}
		}

		vk::ImageUsageFlags usage{};
		auto AddUsage = [&](Bits flag, Usage bit) {
			if (flags.Contains(flag)) {
				usage |= bit;
			}
		};
		AddUsage(Bits::CopySRC, Usage::eTransferSrc);
		AddUsage(Bits::CopyDST, Usage::eTransferDst);
		AddUsage(Bits::TextureBinding, Usage::eSampled);
		AddUsage(Bits::StorageBinding, Usage::eStorage);
		AddUsage(Bits::StorageAttachment, Usage::eInputAttachment);
		bool const transient = flags.Contains(Bits::TransientAttachment);
		bool const attachment = flags.Contains(Bits::RenderAttachment) || transient;
		if (transient) {
			if (usage && usage != Usage::eInputAttachment) {
				Reject(
				    "Vulkan transient attachments cannot be copied, sampled or used for storage"
				);
			}
			usage |= Usage::eTransientAttachment;
		}
		if (attachment) {
			usage |= depth_stencil ? Usage::eDepthStencilAttachment : Usage::eColorAttachment;
		}
		if (!usage) {
			Reject("A Vulkan texture requires at least one image usage");
		}
		if (attachment || flags.Contains(Bits::StorageAttachment)) {
			::VkPhysicalDeviceProperties const* properties{};
			vmaGetPhysicalDeviceProperties(logical_device.get(), &properties);
			if (width > properties->limits.maxFramebufferWidth ||
			    height > properties->limits.maxFramebufferHeight) {
				Reject("Vulkan attachment extent exceeds the framebuffer limits");
			}
		}

		TextureClearValue attachment_clear;
		if (attachment) {
			std::visit(
			    [&]<class Clear>(Clear const& value) {
				    if constexpr (std::is_same_v<Clear, std::monostate>) {
					    if (depth_stencil) {
						    attachment_clear = DepthStencilClearValue{};
					    } else {
						    attachment_clear = ColorClearValue{};
					    }
				    } else if constexpr (std::is_same_v<Clear, ColorClearValue>) {
					    if (depth_stencil || !std::isfinite(value.red) ||
						    !std::isfinite(value.green) || !std::isfinite(value.blue) ||
						    !std::isfinite(value.alpha)) {
						    Reject("Invalid color attachment clear default");
					    }
					    attachment_clear = value;
				    } else {
					    if (!depth_stencil || !std::isfinite(value.depth) ||
						    value.depth < 0.0f || value.depth > 1.0f || value.stencil > 255u) {
						    Reject("Invalid depth/stencil attachment clear default");
					    }
					    attachment_clear = value;
				    }
			    },
			    clear_value
			);
		} else if (!std::holds_alternative<std::monostate>(clear_value)) {
			Reject("A clear default requires an attachment texture");
		}

		vk::ImageCreateInfo const info(
		    image_flags,
		    image_type,
		    format,
		    extent,
		    static_cast<std::uint32_t>(mip_levels),
		    volume ? 1u : depth_or_layers,
		    samples,
		    linear ? vk::ImageTiling::eLinear : vk::ImageTiling::eOptimal,
		    usage
		);
		auto CheckResult = [&](vk::Result result,
		                       std::string_view operation,
		                       char const* message,
		                       std::source_location const& location =
		                           std::source_location::current()) {
			if (result != vk::Result::eSuccess) {
				vk::SystemError error{vk::make_error_code(result), message};
				device.WriteLog(
				    log::Level::Error,
				    location,
				    "{} failed for a texture ({}x{}x{}, {} mip levels, format {}, {} samples, "
				    "VkResult {}): {}",
				    operation,
				    width,
				    height,
				    depth_or_array_layers,
				    mip_levels,
				    static_cast<int>(info.format),
				    static_cast<unsigned>(info.samples),
				    static_cast<int>(result),
				    error.what()
				);
				throw error;
			}
		};
		auto format_key = std::tuple{
		    device.GetDeviceID(),
		    info.format,
		    info.imageType,
		    info.tiling,
		    static_cast<std::uint32_t>(info.usage),
		    static_cast<std::uint32_t>(info.flags)
		};
		using FormatKey = decltype(format_key);
		static thread_local fyuu_rhi::cache::
		    QueryCache<FormatKey, vk::ImageFormatProperties, 64u, boost::hash<FormatKey>>
		        s_image_formats;
		auto const CreateImageFormatProperties = [&]() {
			auto const physical_device = device.GetPhysicalDevice();
			vk::ImageFormatProperties properties;
			CheckResult(
			    physical_device.impl.getImageFormatProperties(
			        info.format,
			        info.imageType,
			        info.tiling,
			        info.usage,
			        info.flags,
			        &properties,
			        physical_device.GetDispatcher()
			    ),
			    "getImageFormatProperties",
			    "Vulkan image format query failed"
			);
			return properties;
		};
		auto const limits = s_image_formats.GetOrCreate(format_key, CreateImageFormatProperties);
		if (info.extent.width > limits.maxExtent.width ||
		    info.extent.height > limits.maxExtent.height ||
		    info.extent.depth > limits.maxExtent.depth ||
		    info.arrayLayers > limits.maxArrayLayers || info.mipLevels > limits.maxMipLevels) {
			Reject("Vulkan texture extent, layers or mip count exceed the format limits");
		}
		if (!(limits.sampleCounts & info.samples)) {
			Reject("Vulkan sample count is unsupported for this texture");
		}

		::VmaPool pool{};
		if (flags.Contains(Bits::AllocationAtUpperAddress)) {
			auto const CreateImageAllocationSize = [&]() {
				auto const result = device.GetImageAllocationSize(info);
				if (!result || result > (vk::DeviceSize{1} << 63)) {
					Reject("Invalid Vulkan texture allocation size");
				}
				return result;
			};
			vk::DeviceSize size{};
			if (info.pNext || info.queueFamilyIndexCount) {
				size = CreateImageAllocationSize();
			} else {
				auto key = std::tuple_cat(
				    format_key,
				    std::tuple{
				        info.extent.width,
				        info.extent.height,
				        info.extent.depth,
				        info.mipLevels,
				        info.arrayLayers,
				        info.samples,
				        info.sharingMode,
				        info.initialLayout
				    }
				);
				using Key = decltype(key);
				static thread_local fyuu_rhi::cache::
				    QueryCache<Key, vk::DeviceSize, 256u, boost::hash<Key>>
				        s_image_sizes;
				size = s_image_sizes.GetOrCreate(key, CreateImageAllocationSize);
			}
			auto const request = AllocationInfo(flags);
			std::uint32_t memory_type{};
			auto const result = static_cast<vk::Result>(vmaFindMemoryTypeIndexForImageInfo(
			    logical_device.get(),
			    info,
			    &request,
			    &memory_type
			));
			CheckResult(
			    result,
			    "vmaFindMemoryTypeIndexForImageInfo",
			    "VMA image memory type selection failed"
			);
			pool = logical_device.GetUpperPool(vk::ObjectType::eImage, memory_type, size);
		}
		auto const allocation_info = AllocationInfo(flags, pool);

		::VkImage image{};
		::VmaAllocation allocation{};
		auto const result = static_cast<vk::Result>(vmaCreateImage(
		    logical_device.get(),
		    info,
		    &allocation_info,
		    &image,
		    &allocation,
		    nullptr
		));
		CheckResult(result, "vmaCreateImage", "VMA image creation failed");
		boost::scope::scope_fail rollback{[&]() noexcept {
			vmaDestroyImage(logical_device.get(), image, allocation);
		}};
		return {
		    vk::Image{image}, logical_device, allocation,
		    {attachment_clear, usage, extent, format, image_type, samples, info.tiling}
		};
	}

	vulkan::Sampler CreateSampler<vulkan::LogicalDevice>::operator()(
	    SamplerDescriptor const& descriptor
	) const {
		if (!logical_device) {
			throw std::logic_error("Cannot create a sampler on an empty Vulkan logical device");
		}

		auto device = logical_device.GetDevice();
		auto Reject = [&](char const* message,
		                  std::source_location const& location =
		                      std::source_location::current()) {
			device.WriteLog(
			    log::Level::Error,
			    location,
			    "Vulkan sampler validation failed (LOD [{}, {}], anisotropy {}): {}",
			    descriptor.min_lod,
			    descriptor.max_lod,
			    descriptor.max_anisotropy,
			    message
			);
			throw std::invalid_argument(message);
		};
		ValidateSamplerDescriptor(descriptor, Reject);

		float max_anisotropy = 1.0f;
		if (descriptor.max_anisotropy > 1u) {
			auto physical = device.GetPhysicalDevice();
			auto const& dispatcher = physical.GetDispatcher();
			if (physical.impl.getFeatures(dispatcher).samplerAnisotropy) {
				max_anisotropy = std::min(
				    static_cast<float>(descriptor.max_anisotropy),
				    physical.impl.getProperties(dispatcher).limits.maxSamplerAnisotropy
				);
			} else {
				device.WriteLog(
				    fyuu_rhi::log::Level::Warning,
				    std::source_location::current(),
				    "The Vulkan device does not support samplerAnisotropy, using isotropic "
				    "filtering"
				);
			}
		}
		vk::SamplerCreateInfo const sampler_info(
		    {},
		    SamplerFilter(descriptor.mag_filter),
		    SamplerFilter(descriptor.min_filter),
		    SamplerMipmapMode(descriptor.mipmap_filter),
		    SamplerAddressMode(descriptor.address_mode_u),
		    SamplerAddressMode(descriptor.address_mode_v),
		    SamplerAddressMode(descriptor.address_mode_w),
		    0.0f,
		    max_anisotropy > 1.0f,
		    max_anisotropy,
		    descriptor.compare_function != CompareFunction::Unknown,
		    SamplerComparisonOperation(descriptor.compare_function),
		    descriptor.min_lod,
		    descriptor.max_lod
		);
		vk::Sampler const native =
		    device->createSampler(sampler_info, nullptr, device.GetDispatcher());
		return vulkan::ShareDeviceObject(device, native);
	}
} // namespace fyuu_rhi

namespace {
	/** @brief Releases the native view if its Vulkan-Hpp control block cannot be created. */
	template <class Handle>
	[[nodiscard]] fyuu_rhi::vulkan::ViewHandle<Handle> ShareView(
	    fyuu_rhi::vulkan::Resource const& resource,
	    Handle handle
	) {
		boost::scope::scope_fail rollback{[&]() noexcept {
			fyuu_rhi::vulkan::ViewHeader::internalDestroy({resource}, handle);
		}};
		return {handle, resource};
	}

	/** @brief Routes view validation failures through the creating device. */
	struct RejectView {
		fyuu_rhi::vulkan::Device const& device;

		[[noreturn]] void operator()(
		    char const* message,
		    std::source_location const& location = std::source_location::current()
		) const {
			device.WriteLog(
			    fyuu_rhi::log::Level::Error,
			    location,
			    "Vulkan view validation failed: {}",
			    message
			);
			throw std::invalid_argument(message);
		}
	};

	/** @brief Selects the native handle after the public API has verified the resource kind. */
	template <class Handle>
	[[nodiscard]] Handle ViewResource(fyuu_rhi::vulkan::Resource const& resource) {
		return std::visit(
		    []<class Native>(Native native) -> Handle {
			    if constexpr (std::is_same_v<Native, Handle>) {
				    return native;
			    } else {
				    throw std::logic_error("Vulkan view and resource kinds do not match");
			    }
		    },
		    resource.get()
		);
	}

	/** @brief A buffer view inherits all texel usages of its buffer. */
	void ValidateTexelRange(
	    vk::BufferViewCreateInfo const& info,
	    bool uniform,
	    bool storage,
	    RejectView const& Reject
	) {
		using Feature = vk::FormatFeatureFlagBits;
		auto const physical = Reject.device.GetPhysicalDevice();
		auto const& dispatcher = physical.GetDispatcher();
		auto key = std::tuple{Reject.device.GetDeviceID(), info.format};
		using Key = decltype(key);
		static thread_local fyuu_rhi::cache::
		    QueryCache<Key, vk::FormatFeatureFlags, 64u, boost::hash<Key>>
		        s_buffer_features;
		auto const CreateFormatProperties = [&]() {
			return physical.impl.getFormatProperties(info.format, dispatcher).bufferFeatures;
		};
		auto const features = s_buffer_features.GetOrCreate(key, CreateFormatProperties);
		if ((uniform && !(features & Feature::eUniformTexelBuffer)) ||
		    (storage && !(features & Feature::eStorageTexelBuffer))) {
			Reject("The Vulkan format does not support the buffer's texel usages");
		}

		auto const properties = physical.impl.getProperties(dispatcher);
		vk::DeviceSize const stride = vk::blockSize(info.format);
		if (info.range % stride || info.range / stride > properties.limits.maxTexelBufferElements) {
			Reject("The Vulkan buffer view requires whole texels within the device limit");
		}
		if (info.offset % properties.limits.minTexelBufferOffsetAlignment == 0) {
			return;
		}
		/// @brief Vulkan 1.3 may allow smaller offsets for individual texel formats.
		if (physical.EffectiveApiVersion(properties) < vk::ApiVersion13) {
			Reject("The Vulkan buffer view offset is misaligned");
		}
		vk::PhysicalDeviceTexelBufferAlignmentProperties alignment{};
		vk::PhysicalDeviceProperties2 query{{}, &alignment};
		physical.impl.getProperties2(&query, dispatcher);
		auto Aligned = [&](vk::DeviceSize bytes, vk::Bool32 single_texel) {
			return info.offset % (single_texel ? std::min(bytes, stride) : bytes) == 0;
		};
		if ((uniform &&
		     !Aligned(
		         alignment.uniformTexelBufferOffsetAlignmentBytes,
		         alignment.uniformTexelBufferOffsetSingleTexelAlignment
		     )) ||
		    (storage &&
		     !Aligned(
		         alignment.storageTexelBufferOffsetAlignmentBytes,
		         alignment.storageTexelBufferOffsetSingleTexelAlignment
		     ))) {
			Reject("The Vulkan buffer view offset is misaligned");
		}
	}

	/** @brief Selects the requested aspect or all components of the image format. */
	[[nodiscard]] vk::ImageAspectFlags ImageAspect(
	    vk::Format format,
	    fyuu_rhi::ResourceFlags const& flags,
	    RejectView const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		using Aspect = vk::ImageAspectFlagBits;
		if (flags.HasMultipleInRange(
		        Bits::TextureViewAspectAll,
		        Bits::TextureViewAspectPlane2Only
		    )) {
			Reject("A Vulkan image view cannot specify multiple aspects");
		}
		if (flags.Contains(Bits::TextureViewAspectPlane0Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane1Only) ||
		    flags.Contains(Bits::TextureViewAspectPlane2Only)) {
			Reject("A Vulkan plane view requires a multiplanar image format");
		}
		vk::ImageAspectFlags aspects{};
		if (vk::hasDepthComponent(format)) {
			aspects |= Aspect::eDepth;
		}
		if (vk::hasStencilComponent(format)) {
			aspects |= Aspect::eStencil;
		}
		if (flags.Contains(Bits::TextureViewAspectDepthOnly)) {
			aspects &= Aspect::eDepth;
		} else if (flags.Contains(Bits::TextureViewAspectStencilOnly)) {
			aspects &= Aspect::eStencil;
		} else if (!aspects) {
			return Aspect::eColor;
		}
		if (!aspects) {
			Reject("The requested aspect is absent from the Vulkan image format");
		}
		return aspects;
	}

	/** @brief Selects the Vulkan image view type from the requested view flags. */
	[[nodiscard]] vk::ImageViewType ImageViewType(
	    fyuu_rhi::ResourceFlags const& flags,
	    std::size_t first_layer,
	    std::size_t layers,
	    RejectView const& Reject
	) {
		using Bits = fyuu_rhi::ResourceFlagBits;
		using Type = vk::ImageViewType;
		if (flags.HasMultipleInRange(Bits::TextureView1D, Bits::TextureView3D)) {
			Reject("A Vulkan image view cannot specify multiple dimensions");
		}
		bool const cube = flags.Contains(Bits::TextureViewCube);
		bool const cubes = flags.Contains(Bits::TextureViewCubeArray);
		bool const array = flags.Contains(Bits::TextureView2DArray);
		if (flags.Contains(Bits::TextureView3D)) {
			if (first_layer || layers != 1) {
				Reject("A Vulkan 3D view selects layer zero and covers the full mip depth");
			}
			return Type::e3D;
		}
		if (flags.Contains(Bits::TextureView1D)) {
			return layers == 1 ? Type::e1D : Type::e1DArray;
		}
		if (cube || cubes) {
			if (layers % 6 || (cube && layers != 6)) {
				Reject("A Vulkan cube view requires complete cubes");
			}
			return cube ? Type::eCube : Type::eCubeArray;
		}
		if (flags.Contains(Bits::TextureView2D) && layers != 1) {
			Reject("A Vulkan 2D view selects a single array layer");
		}
		return array || layers > 1 ? Type::e2DArray : Type::e2D;
	}
} // namespace

namespace fyuu_rhi {
	vulkan::View CreateBufferView<vulkan::Resource>::operator()(
	    std::size_t offset,
	    std::size_t range,
	    ResourceFlags const& flags
	) const {
		using Bits = ResourceFlagBits;
		auto const logical_device = resource.GetLogicalDevice();
		auto const device = logical_device.GetDevice();
		RejectView const Reject{device};
		bool const uniform =
		    flags.Contains(Bits::UniformTexelBuffer) || flags.Contains(Bits::TextureBinding);
		bool const storage =
		    flags.Contains(Bits::StorageTexelBuffer) || flags.Contains(Bits::StorageBinding);
		if (!uniform && !storage) {
			Reject("A Vulkan buffer view requires a texel buffer");
		}
		if (flags.Contains(Bits::RenderAttachment)) {
			Reject("A Vulkan buffer view cannot be a render attachment");
		}
		auto const format = vulkan::TextureFormat(flags, Reject);
		vk::BufferViewCreateInfo const
		    info{{}, ViewResource<vk::Buffer>(resource), format, offset, range};
		ValidateTexelRange(info, uniform, storage, Reject);
		vk::BufferView view;
		if (auto const result =
		        device->createBufferView(&info, nullptr, &view, device.GetDispatcher());
		    result != vk::Result::eSuccess) {
			device.LogAndThrow(result, "createBufferView");
		}
		return ShareView(resource, view);
	}

	vulkan::View CreateTextureView<vulkan::Resource>::operator()(
	    std::size_t base_mip_lvl,
	    std::size_t mip_lvl_cnt,
	    std::size_t base_arr_layer,
	    std::size_t arr_layer_cnt,
	    ResourceFlags const& flags
	) const {
		auto const logical_device = resource.GetLogicalDevice();
		auto const device = logical_device.GetDevice();
		RejectView const Reject{device};
		auto const format = vulkan::TextureFormat(flags, Reject);
		auto const type = ImageViewType(flags, base_arr_layer, arr_layer_cnt, Reject);
		if (type == vk::ImageViewType::eCubeArray) {
			auto const physical = device.GetPhysicalDevice();
			if (!physical.impl.getFeatures(physical.GetDispatcher()).imageCubeArray) {
				Reject("The Vulkan device does not support cube array views");
			}
		}
		vk::ImageSubresourceRange const range{
		    ImageAspect(format, flags, Reject),
		    static_cast<std::uint32_t>(base_mip_lvl),
		    static_cast<std::uint32_t>(mip_lvl_cnt),
		    static_cast<std::uint32_t>(base_arr_layer),
		    static_cast<std::uint32_t>(arr_layer_cnt)
		};
		vk::ImageViewCreateInfo const
		    info{{}, ViewResource<vk::Image>(resource), type, format, {}, range};
		vk::ImageView view;
		if (auto const result =
		        device->createImageView(&info, nullptr, &view, device.GetDispatcher());
		    result != vk::Result::eSuccess) {
			device.LogAndThrow(result, "createImageView");
		}
		return ShareView(resource, view);
	}
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
