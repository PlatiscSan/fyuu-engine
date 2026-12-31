module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <cstdint>

#include <variant>

#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vma/vk_mem_alloc.h>
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi:vulkan_resource;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :core;
import :logical_device_dispatching;
import :resource;
import :resource_dispatching;
import :vulkan_logical_device;

namespace fyuu_rhi::vulkan {
	/// @brief Vulkan-Hpp clears the native handle with nullptr on move.
	using ResourceHandle =
	    std::variant<std::nullptr_t, vk::Buffer, vk::Image, vk::AccelerationStructureKHR>;

	struct ResourceHeader;
	struct AccelerationBuildInfo;

	/** @brief Uses identical geometry for build sizing and recording. */
	[[nodiscard]] vk::AccelerationStructureGeometryKHR AccelerationGeometry(
	    vk::AccelerationStructureTypeKHR type,
	    vk::DeviceAddress address,
	    std::uint32_t count
	) noexcept;

	/** @brief The declared buffer size excludes any padding in its VMA allocation. */
	struct BufferInfo {
		vk::DeviceSize size;
		vk::BufferUsageFlags usage;
	};

	struct ImageInfo {
		TextureClearValue clear_value;
		vk::ImageUsageFlags usage;
		vk::Extent3D extent;
		vk::Format format;
		vk::ImageType type;
		vk::SampleCountFlagBits samples;
		vk::ImageTiling tiling;
	};

	/** @brief Shares a native Vulkan handle together with its backing allocation. */
	class Resource final
	    : private vk::SharedHandleBase<ResourceHandle, ResourceHeader, ResourceHeader> {
		using Base = vk::SharedHandleBase<ResourceHandle, ResourceHeader, ResourceHeader>;

	public:
		Resource() noexcept = default;

		Resource(
		    vk::Buffer buffer,
		    LogicalDevice const& device,
		    ::VmaAllocation allocation,
		    BufferInfo const& info
		);

		Resource(
		    vk::Image image,
		    LogicalDevice const& device,
		    ::VmaAllocation allocation,
		    ImageInfo const& info
		);

		Resource(
		    vk::AccelerationStructureKHR structure,
		    LogicalDevice const& device,
		    ::VmaAllocation allocation,
		    AccelerationBuildInfo&& build
		);

		using Base::get;

		explicit operator bool() const noexcept;

		[[nodiscard]] LogicalDevice GetLogicalDevice() const noexcept;
		[[nodiscard]] ::VmaAllocation GetAllocation() const noexcept;
		[[nodiscard]] BufferInfo GetBufferInfo() const;
		[[nodiscard]] vk::ImageUsageFlags GetImageUsage() const;
		[[nodiscard]] ImageInfo GetImageInfo() const;
		[[nodiscard]] TextureClearValue GetClearValue() const noexcept;
		[[nodiscard]] AccelerationBuildInfo GetBuildInfo() const;
	};

	/** @brief Retains build buffers until the last acceleration structure handle is released. */
	struct AccelerationBuildInfo {
		vk::Buffer storage;
		Resource scratch;
		Resource instance_input;
		std::uint32_t count; ///< Triangle count for a BLAS or instance count for a TLAS.

		[[nodiscard]] vk::AccelerationStructureTypeKHR GetType() const noexcept;
	};

	/** @brief Keeps the allocator alive until VMA has destroyed the resource and its allocation. */
	struct ResourceHeader {
		LogicalDevice logical_device;
		::VmaAllocation allocation;
		std::variant<BufferInfo, ImageInfo, AccelerationBuildInfo> metadata;

		/** @brief Destroy an acceleration structure before releasing its VMA storage buffer. */
		static void internalDestroy(
		    ResourceHeader const& header,
		    ResourceHandle const& resource
		) noexcept;
	};

	/** @brief Retains the source allocation until the last view reference is released. */
	struct ViewHeader {
		Resource resource;

		template <class Handle>
		static void internalDestroy(ViewHeader const& header, Handle view) noexcept {
			auto device = header.resource.GetLogicalDevice().GetDevice();
			device->destroy(view, nullptr, device.GetDispatcher());
		}
	};

	/** @brief Shares a Vulkan buffer or image view with its source resource. */
	template <class Handle>
	class ViewHandle final : public vk::SharedHandleBase<Handle, ViewHeader, ViewHeader> {
		using Base = vk::SharedHandleBase<Handle, ViewHeader, ViewHeader>;

	public:
		using Base::Base;

		[[nodiscard]] Resource GetResource() const noexcept {
			return this->getHeader().resource;
		}
	};

	using View = std::variant<ViewHandle<vk::BufferView>, ViewHandle<vk::ImageView>>;

	/// @brief Shares the sampler and retains its creating device.
	using Sampler = DeviceObject<vk::Sampler>;

} // namespace fyuu_rhi::vulkan

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	/** @brief Creates a bound Vulkan buffer whose shared owner retains the VMA allocator. */
	template <> struct CreateBuffer<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Resource operator()(
		    std::size_t size_in_bytes,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct GetBottomLevelAddress<vulkan::Resource> {
		vulkan::Resource const& resource;

		[[nodiscard]] std::uintptr_t operator()() const;
	};

	/** @brief Invalidates CPU reads and flushes CPU writes for non-coherent VMA allocations. */
	template <> struct MapResource<vulkan::Resource> {
		vulkan::Resource& resource;

		static void Unmap(void* context, ResourceDataRange range, bool writable) noexcept;

		[[nodiscard]] ResourceMapping operator()(ResourceDataRange range) const;
	};

	/** @brief Allocates a triangle BLAS and reserves room to align its scratch device address. */
	template <> struct CreateBottomLevelAccelerationStructure<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Resource operator()(std::uint32_t vertex_count) const;
	};

	template <> struct CreateTopLevelAccelerationStructure<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Resource operator()(
		    std::span<AccelerationStructureInstance const> instances
		) const;
	};

	/** @brief Creates an image and shares its VMA allocation with the owning logical device. */
	template <> struct CreateTexture<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Resource operator()(
		    std::size_t width,
		    std::size_t height,
		    std::size_t depth_or_array_layers,
		    std::size_t mip_levels,
		    ResourceFlags const& flags,
		    TextureClearValue const& clear_value
		) const;
	};

	/** @brief Creates an immutable Vulkan sampler. */
	template <> struct CreateSampler<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::Sampler operator()(SamplerDescriptor const& descriptor) const;
	};

	template <> struct CreateBufferView<vulkan::Resource> {
		vulkan::Resource const& resource;

		[[nodiscard]] vulkan::View operator()(
		    std::size_t offset,
		    std::size_t range,
		    ResourceFlags const& flags
		) const;
	};

	template <> struct CreateTextureView<vulkan::Resource> {
		vulkan::Resource const& resource;

		[[nodiscard]] vulkan::View operator()(
		    std::size_t base_mip_lvl,
		    std::size_t mip_lvl_cnt,
		    std::size_t base_arr_layer,
		    std::size_t arr_layer_cnt,
		    ResourceFlags const& flags
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
