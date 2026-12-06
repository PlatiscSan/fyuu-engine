module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <variant>
#include <span>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__)
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vma/vk_mem_alloc.h>
#endif // !defined(__APPLE__)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:vulkan_memory_allocator;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :log;
import :resource;

namespace fyuu_rhi::vulkan {

	struct MemoryAllocatorState;

	class ManagedAllocation;

	/// Copyable allocator handle. Every copy and every outstanding allocation
	/// shares the same VMA allocator and Vulkan device lifetime.
	class MemoryAllocator final {
	private:
		std::shared_ptr<MemoryAllocatorState> m_impl;

	public:
		MemoryAllocator(
		    vk::SharedDevice const& device,
		    VmaAllocator impl,
		    fyuu_rhi::log::Logger* log
		);

		ManagedAllocation AllocateBuffer(vk::BufferCreateInfo const& resource_info, ResourceFlags const& flags) const;

		ManagedAllocation AllocateImage(vk::ImageCreateInfo const& resource_info, ResourceFlags const& flags) const;
	};

	/// Move-only ownership returned by MemoryAllocator. It keeps the allocator
	/// alive and destroys the paired Vulkan object and VMA allocation together.
	class ManagedAllocation final {
	private:
		std::shared_ptr<MemoryAllocatorState> m_allocator;
		std::variant<VkBuffer, VkImage> m_resource;
		VmaAllocation m_allocation;

		/**
		 * @brief Allows only successful VMA buffer creation to establish paired ownership.
		 * @note The private constructor must receive the exact allocator, buffer and allocation
		 * returned together by VMA; public adoption would allow mismatched or duplicate owners.
		 */
		friend ManagedAllocation MemoryAllocator::AllocateBuffer(
		    vk::BufferCreateInfo const&, ResourceFlags const&
		) const;

		/**
		 * @brief Allows only successful VMA image creation to establish paired ownership.
		 * @note Normal allocation operations cannot adopt arbitrary images; this creation
		 * function alone knows the matching allocator and VMA allocation at construction.
		 */
		friend ManagedAllocation MemoryAllocator::AllocateImage(
		    vk::ImageCreateInfo const&, ResourceFlags const&
		) const;

		ManagedAllocation(std::shared_ptr<MemoryAllocatorState> const& allocator, VkBuffer resource, VmaAllocation allocation) noexcept;

		ManagedAllocation(std::shared_ptr<MemoryAllocatorState> const& allocator, VkImage resource, VmaAllocation allocation) noexcept;

		void Destroy() noexcept;

	public:
		ManagedAllocation(ManagedAllocation const&) = delete;
		ManagedAllocation& operator=(ManagedAllocation const&) = delete;

		ManagedAllocation(ManagedAllocation&& other) noexcept;

		ManagedAllocation& operator=(ManagedAllocation&& other) noexcept;

		~ManagedAllocation() noexcept;

		VkBuffer GetBuffer() const noexcept;

		VkImage GetImage() const noexcept;

		vk::SharedDevice GetLogicalDevice() const noexcept;

		std::byte* Map(std::size_t offset, std::size_t size, bool writable) const;

		void Unmap(std::size_t offset, std::size_t size, bool writable) const noexcept;

		void Write(std::size_t offset, std::span<std::byte const> data) const;
	};

} // namespace fyuu_rhi::vulkan
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
