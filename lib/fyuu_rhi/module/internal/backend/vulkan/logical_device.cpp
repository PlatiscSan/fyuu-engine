module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <vector>

#include <functional>

#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <unordered_map>

#include <atomic>

#include <mutex>

#include <optional>

#include <string_view>

#include <compare>
#include <source_location>

#include <span>

#include <format>

#include <coroutine>
#endif // !defined(__cpp_lib_modules)
#include <boost/lockfree/queue.hpp>
#include <boost/scope/scope_fail.hpp>
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#undef None
#endif // defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vma/vk_mem_alloc.h>
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi:vulkan_logical_device;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :core;
import :execution;
import :cache_disk;
import :cache_lru;
import :instance_dispatching;
import :vulkan_instance;

namespace fyuu_rhi::vulkan {

	enum class CommandQueueType : std::uint8_t {
		None = 0u,
		Graphics = 1u << 0u,
		Compute = 1u << 1u,
		Copy = 1u << 2u,
	};

	constexpr CommandQueueType operator|(CommandQueueType lhs, CommandQueueType rhs) noexcept {
		return static_cast<CommandQueueType>(
		    static_cast<std::uint8_t>(lhs) | static_cast<std::uint8_t>(rhs)
		);
	}

	constexpr CommandQueueType operator&(CommandQueueType lhs, CommandQueueType rhs) noexcept {
		return static_cast<CommandQueueType>(
		    static_cast<std::uint8_t>(lhs) & static_cast<std::uint8_t>(rhs)
		);
	}

	constexpr CommandQueueType& operator|=(CommandQueueType& lhs, CommandQueueType rhs) noexcept {
		return lhs = lhs | rhs;
	}

	/// @brief Identifies one immutable queue slot created with the logical device.
	struct QueueIdentifier {
		std::uint32_t family;
		std::uint32_t index;
	};

	/** @brief A queue is available exactly while its descriptor is in the device pool. */
	struct CommandQueueInfo {
		QueueIdentifier identifier;
		std::size_t submitted_work; ///< Cumulative work submitted to this queue.
		std::size_t completed_work; ///< Cumulative work last observed as complete.
		float priority;
		CommandQueueType capabilities;
	};

	static_assert(std::is_trivial_v<CommandQueueInfo>);

	/** @brief Retains the physical device and dispatcher required to destroy the Vulkan device. */
	struct DeviceHeader {
		inline static std::atomic_uint64_t s_next_device_id{1};

		PhysicalDevice physical_device; ///< Keeps the instance and its debug messenger alive.
		mutable cache::DiskCache disk_cache;
		vk::detail::DispatchLoaderDynamic
		    dispatcher; ///< Used by Vulkan-Hpp during device destruction.
		std::size_t queue_count;
		mutable boost::lockfree::queue<CommandQueueInfo> queues{queue_count};
		/// @brief Identifies this device across all copies of its shared handle.
		std::uint64_t const device_id = s_next_device_id.fetch_add(1, std::memory_order_relaxed);

		/** @brief Unbinds device diagnostics and destroys the device while its parent is alive. */
		static void internalDestroy(DeviceHeader const& header, vk::Device device) noexcept;
	};

	/** @brief Shares one disk cache across all references to the same Vulkan device. */
	class Device final : public vk::SharedHandleBase<vk::Device, DeviceHeader, DeviceHeader> {
		using Base = vk::SharedHandleBase<vk::Device, DeviceHeader, DeviceHeader>;

	public:
		using Base::Base;

		/// @brief Identifies device-specific cache entries independently of handle reuse.
		[[nodiscard]] std::uint64_t GetDeviceID() const noexcept {
			return getHeader().device_id;
		}

		[[nodiscard]] cache::DiskCache& GetDiskCache() const noexcept;

		/** @brief Carries the pool owner and metadata needed to return a borrowed handle. */
		template <class Handle> class PoolDeleter;

	private:
		/** @brief Each borrowed queue leaves one reserved slot for its return. */
		void ReturnQueue(CommandQueueInfo const& info) const noexcept;

	public:
		[[nodiscard]] PhysicalDevice GetPhysicalDevice() const noexcept;

		[[nodiscard]] vk::detail::DispatchLoaderDynamic const& GetDispatcher() const noexcept;

		/** @brief Routes diagnostics to this device's sinks at the original failure site. */
		template <class... Args>
		void WriteLog(
		    log::Level level,
		    std::source_location const& location,
		    std::format_string<Args...> format,
		    Args&&... args
		) const noexcept {
			if (auto instance = GetInstance(getHeader().physical_device.parent)) {
				try {
					instance.GetSinkSystem().WriteLog(
					    SinkSystem::DeviceKey(get()),
					    level,
					    std::format(format, std::forward<Args>(args)...),
					    location
					);
				} catch (...) {
					/// @brief A logging failure must preserve the original device error.
				}
			}
		}

		/** @brief Logs the failed operation at the call site and throws the corresponding Vulkan error. */
		[[noreturn]] void LogAndThrow(
		    vk::Result result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) const;

		/** @brief Sizes an upper-address pool using the driver's actual image requirements. */
		[[nodiscard]] vk::DeviceSize GetImageAllocationSize(vk::ImageCreateInfo const& info) const;
	};

	template <class Handle> using PoolDeleter = Device::PoolDeleter<Handle>;

	/** @brief Returns the queue's updated work counters to its logical device. */
	template <> class Device::PoolDeleter<vk::Queue> {
		Device m_device;
		CommandQueueInfo m_info{};

		/** @brief Consume the loan even when the native queue is a null placeholder. */
		void ReturnQueue() noexcept;

	protected:
		void destroy(vk::Queue) noexcept;

	public:
		PoolDeleter() = default;

		PoolDeleter(Device const& device, CommandQueueInfo const& info) noexcept;

		PoolDeleter(PoolDeleter const&) = delete;
		PoolDeleter& operator=(PoolDeleter const&) = delete;
		PoolDeleter(PoolDeleter&&) noexcept = default;

		PoolDeleter& operator=(PoolDeleter&& other) noexcept;

		~PoolDeleter() noexcept;

		/** @brief Inspect at most one pool rotation, returning rejected loans immediately. */
		template <class Rank>
		[[nodiscard]] static std::optional<PoolDeleter> Select(
		    Device const& device,
		    Rank const& GetRank
		) {
			auto const& header = device.getHeader();
			std::optional<PoolDeleter> best;
			std::optional<std::pair<bool, double>> best_rank;
			for (std::size_t i = 0; i < header.queue_count; ++i) {
				CommandQueueInfo info;
				if (!header.queues.pop(info)) {
					break;
				}
				PoolDeleter candidate{device, info};
				auto const rank = GetRank(info);
				if (rank && (!best_rank || *rank < *best_rank)) {
					best = std::move(candidate);
					best_rank = rank;
				}
			}
			return best;
		}

		/** @brief Reads the metadata of the borrowed queue. */
		[[nodiscard]] CommandQueueInfo const& GetInfo() const noexcept;

		/** @brief Updates both cumulative work counters without changing queue identity. */
		void UpdateWorkload(std::size_t submitted, std::size_t completed);
	};

} // namespace fyuu_rhi::vulkan

/** @brief Overrides Vulkan-Hpp's dummy queue deleter only for pooled queues. */
template <> class vk::UniqueHandleTraits<vk::Queue, fyuu_rhi::vulkan::PoolDeleter<vk::Queue>> {
public:
	using deleter = fyuu_rhi::vulkan::PoolDeleter<vk::Queue>;
};

/** @brief Return command pools to their queue family on release. */
template <>
class vk::UniqueHandleTraits<vk::CommandPool, fyuu_rhi::vulkan::PoolDeleter<vk::CommandPool>> {
public:
	using deleter = fyuu_rhi::vulkan::PoolDeleter<vk::CommandPool>;
};

template <>
class vk::UniqueHandleTraits<vk::CommandBuffer, fyuu_rhi::vulkan::PoolDeleter<vk::CommandBuffer>> {
public:
	using deleter = fyuu_rhi::vulkan::PoolDeleter<vk::CommandBuffer>;
};

/** @brief Return pooled semaphores to their device context on release. */
template <>
class vk::UniqueHandleTraits<vk::Semaphore, fyuu_rhi::vulkan::PoolDeleter<vk::Semaphore>> {
public:
	using deleter = fyuu_rhi::vulkan::PoolDeleter<vk::Semaphore>;
};

/** @brief Return pooled fences to their device context on release. */
template <> class vk::UniqueHandleTraits<vk::Fence, fyuu_rhi::vulkan::PoolDeleter<vk::Fence>> {
public:
	using deleter = fyuu_rhi::vulkan::PoolDeleter<vk::Fence>;
};

namespace fyuu_rhi::vulkan {

	/** @brief Transfer the loan without invoking Vulkan-Hpp's copying deleter constructor. */
	template <class Handle>
	class PooledHandle final : public vk::UniqueHandle<Handle, PoolDeleter<Handle>> {
	public:
		PooledHandle() = default;

		PooledHandle(Handle handle, PoolDeleter<Handle>&& loan) noexcept {
			static_cast<PoolDeleter<Handle>&>(*this) = std::move(loan);
			this->get() = handle;
		}
	};

	/** @brief The coroutine owns the device and signal until the poller unlinks this wait. */
	struct PendingWait {
		Device const& device;
		vk::Fence fence;
		vk::Semaphore semaphore;
		std::uint64_t point{};
		std::coroutine_handle<> continuation{};
		PendingWait* next{};
		vk::Result status{vk::Result::eNotReady};
		bool core_timeline{};

		[[nodiscard]] bool await_ready() noexcept;
		void await_suspend(std::coroutine_handle<> parent) noexcept;
		[[nodiscard]] vk::Result await_resume() const noexcept;
	};

	using CommandQueue = PooledHandle<vk::Queue>;
	using CommandPool = PooledHandle<vk::CommandPool>;
	using CommandBuffer = PooledHandle<vk::CommandBuffer>;
	using Semaphore = PooledHandle<vk::Semaphore>;
	using Fence = PooledHandle<vk::Fence>;

	static_assert(!std::is_copy_constructible_v<CommandQueue>);
	static_assert(!std::is_copy_assignable_v<CommandQueue>);
	static_assert(std::is_nothrow_move_constructible_v<CommandQueue>);
	static_assert(std::is_nothrow_move_assignable_v<CommandQueue>);

	/** @brief Retains the custom shared parent and its per-device dispatcher for Vulkan-Hpp. */
	struct DeviceObjectHeader {
		Device device;

		template <class Handle>
		static void internalDestroy(DeviceObjectHeader const& header, Handle handle) noexcept {
			header.device->destroy(handle, nullptr, header.device.GetDispatcher());
		}
	};

	/** @brief Shares a native object with its creating device. */
	template <class Handle>
	class DeviceObject final
	    : public vk::SharedHandleBase<Handle, DeviceObjectHeader, DeviceObjectHeader> {
		using Base = vk::SharedHandleBase<Handle, DeviceObjectHeader, DeviceObjectHeader>;

	public:
		using Base::Base;

		[[nodiscard]] Device GetDevice() const noexcept {
			return this->getHeader().device;
		}
	};

	/** @brief Rolls back native creation if allocation of the shared control block fails. */
	template <class Handle>
	[[nodiscard]] DeviceObject<Handle> ShareDeviceObject(Device const& device, Handle handle) {
		boost::scope::scope_fail rollback{[&]() noexcept {
			DeviceObjectHeader::internalDestroy({device}, handle);
		}};
		return {handle, device};
	}

	/** @brief Keep the instance alive for the entire surface lifetime. */
	struct SurfaceHeader {
		InstanceHandle instance;

		static void internalDestroy(SurfaceHeader const& header, vk::SurfaceKHR surface) noexcept;
	};

	using Surface = vk::SharedHandleBase<vk::SurfaceKHR, SurfaceHeader, SurfaceHeader>;

	/** @brief Retain the surface even when an in-flight swapchain leaves the cache. */
	struct SwapChainHeader {
		Device device;
		Surface surface;
		mutable std::atomic_bool out_of_date{};

		static void internalDestroy(SwapChainHeader const& header, vk::SwapchainKHR chain) noexcept;
	};

	class SwapChain final
	    : public vk::SharedHandleBase<vk::SwapchainKHR, SwapChainHeader, SwapChainHeader> {
		using Base = vk::SharedHandleBase<vk::SwapchainKHR, SwapChainHeader, SwapChainHeader>;

	public:
		using Base::Base;

		[[nodiscard]] Surface GetSurface() const noexcept;

		void Invalidate() const noexcept;

		[[nodiscard]] bool IsOutOfDate() const noexcept;
	};

	struct CachedSwapChain {
		SwapChain native;
		std::vector<vk::Image> back_buffers;
		/** @brief Reacquiring an image orders reuse of its binary present semaphore. */
		std::vector<DeviceObject<vk::Semaphore>> present_ready;
		vk::Extent2D extent{};
		vk::SurfaceFormatKHR format{};
		vk::PresentModeKHR present_mode = vk::PresentModeKHR::eFifo;
		std::uint32_t image_count{};
		/** @brief Sorted family indices for concurrent sharing, both ignored for exclusive sharing. */
		std::array<std::uint32_t, 2> sharing_families{
		    VK_QUEUE_FAMILY_IGNORED,
		    VK_QUEUE_FAMILY_IGNORED
		};
	};

#if defined(__linux__) && !defined(__ANDROID__)
	struct PlatformHandleHash {
		std::size_t operator()(execution::PlatformHandle const& target) const noexcept;
	};
#else
	using PlatformHandleHash = std::hash<execution::PlatformHandle>;
#endif

	using SwapChainCache =
	    cache::LRUCache<execution::PlatformHandle, CachedSwapChain, 32u, PlatformHandleHash>;

	/** @brief Pooled binary or timeline semaphore borrowed by one submitter at a time. */
	struct SemaphoreEntry {
		static constexpr auto s_binary = (std::numeric_limits<std::uint64_t>::max)();

		vk::Semaphore native;
		std::uint64_t time; ///< Last reserved timeline point, or s_binary for binary semaphores.
	};

	/** @brief Retains the Vulkan device and its memory and synchronization pools. */
	struct LogicalDeviceHeader {
		struct UpperPool {
			::VmaPool pool;
			vk::DeviceSize block_size;
			std::uint32_t memory_type;
			vk::ObjectType type;
		};

		/** @brief Synchronizes access to the device's shared upper pools. */
		struct UpperPoolCache {
			/// @brief Protects @ref pools during lookup and insertion.
			mutable std::mutex mutex;
			/// @brief Pools matching each requested type, memory type, and block size.
			mutable std::vector<UpperPool> pools;
		};

		Device device;
		mutable std::unordered_map<std::uint64_t, boost::lockfree::queue<vk::CommandPool>>
		    command_pools;
		mutable SwapChainCache swap_chains;
		UpperPoolCache upper_pool_cache;
		mutable boost::lockfree::queue<SemaphoreEntry> semaphores{0};
		mutable boost::lockfree::queue<vk::Fence> fences{0};

		/** @brief Destroys the upper pools before releasing their VMA allocator. */
		static void internalDestroy(
		    LogicalDeviceHeader const& header,
		    ::VmaAllocator allocator
		) noexcept;

		/** @brief Destroys pooled Vulkan handles while the shared device is still alive. */
		~LogicalDeviceHeader() noexcept;
	};

	/** @brief Owns the VMA allocator and keeps the Vulkan device alive through its destruction. */
	class LogicalDevice final
	    : public vk::SharedHandleBase<::VmaAllocator, LogicalDeviceHeader, LogicalDeviceHeader> {
		using Base = vk::SharedHandleBase<::VmaAllocator, LogicalDeviceHeader, LogicalDeviceHeader>;

		/** @brief Prefer the lowest projected pressure, using zero-priority queues last. */
		template <class Filter>
		[[nodiscard]] CommandQueue SelectQueue(std::size_t workload, Filter const& Accept) const {
			auto Rank =
			    [&](CommandQueueInfo const& info) -> std::optional<std::pair<bool, double>> {
				if (!Accept(info)) {
					return std::nullopt;
				}
				auto const pending = info.submitted_work - info.completed_work;
				auto const projected = static_cast<double>(pending) + static_cast<double>(workload);
				bool const fallback = info.priority == 0.0f;
				return std::pair{fallback, fallback ? projected : projected / info.priority};
			};
			auto const& device = getHeader().device;
			auto loan = PoolDeleter<vk::Queue>::Select(device, Rank);
			if (!loan) {
				return {};
			}
			auto const [family, index] = loan->GetInfo().identifier;
			auto const queue = device->getQueue(family, index, device.GetDispatcher());
			return CommandQueue{queue, std::move(*loan)};
		}

	public:
		LogicalDevice() = default;

		LogicalDevice(
		    ::VmaAllocator allocator,
		    Device const& logical_device,
		    decltype(LogicalDeviceHeader::command_pools)&& command_pools
		);

		[[nodiscard]] Device GetDevice() const noexcept;

		/** @brief Only a command pool loan may return a pool to its family. */
		class ReturnCommandPoolPassKey {
			friend class Device::PoolDeleter<vk::CommandPool>;

			ReturnCommandPoolPassKey() noexcept = default;
			ReturnCommandPoolPassKey(ReturnCommandPoolPassKey const&) = delete;
		};

		void ReturnCommandPool(
		    ReturnCommandPoolPassKey,
		    std::uint32_t family,
		    vk::CommandPool pool
		) const noexcept;

		/** @brief Borrow an exclusive command pool until its submitted work completes. */
		[[nodiscard]] CommandPool AllocateCommandPool(CommandQueueInfo const& queue) const;

		/** @brief Only a semaphore loan may return its native handle and last reserved point. */
		class ReturnSemaphorePassKey {
			friend class Device::PoolDeleter<vk::Semaphore>;

			ReturnSemaphorePassKey() noexcept = default;
			ReturnSemaphorePassKey(ReturnSemaphorePassKey const&) = delete;
		};

		void ReturnSemaphore(
		    ReturnSemaphorePassKey,
		    SemaphoreEntry const& semaphore
		) const noexcept;

		/** @brief Borrow a semaphore until all GPU operations using it have completed. */
		[[nodiscard]] Semaphore AllocateSemaphore() const;

		/** @brief Only the fence loan may return its handle to the pool. */
		class ReturnFencePassKey {
			friend class Device::PoolDeleter<vk::Fence>;

			ReturnFencePassKey() noexcept = default;
			ReturnFencePassKey(ReturnFencePassKey const&) = delete;
		};

		void ReturnFence(ReturnFencePassKey, vk::Fence fence) const noexcept;

		/** @brief Borrow an unsignaled fence and retain it until its submission completes. */
		[[nodiscard]] Fence AllocateFence() const;

		/** @brief Borrow a queue supporting all requested capabilities without waiting. */
		[[nodiscard]] CommandQueue AllocateQueue(
		    CommandQueueType required,
		    std::size_t workload
		) const;

		/** @brief Borrow a queue whose family supports presentation to this surface. */
		[[nodiscard]] CommandQueue AllocatePresentQueue(vk::SurfaceKHR surface) const;

		/** @brief A target retains one swapchain across changes of presentation queue. */
		[[nodiscard]] SwapChainCache& GetSwapChainCache() const noexcept;

		/** @brief Borrows a linear pool that remains valid for the allocator's lifetime. */
		[[nodiscard]] ::VmaPool GetUpperPool(
		    vk::ObjectType type,
		    std::uint32_t memory_type,
		    vk::DeviceSize size
		) const;
	};

	/** @brief Retains the context and family that own the borrowed command pool. */
	template <> class Device::PoolDeleter<vk::CommandPool> {
		LogicalDevice m_context;
		std::uint32_t m_family{};

	protected:
		void destroy(vk::CommandPool pool) noexcept;

	public:
		PoolDeleter() = default;
		PoolDeleter(LogicalDevice const& context, std::uint32_t family) noexcept;

		/** @brief Transfer this pool loan to its primary command buffer. */
		[[nodiscard]] CommandBuffer AllocateCommandBuffer(this CommandPool&& pool);

		class FreeCommandBufferPassKey {
			friend class Device::PoolDeleter<vk::CommandBuffer>;

			FreeCommandBufferPassKey() noexcept = default;
			FreeCommandBufferPassKey(FreeCommandBufferPassKey const&) = delete;
		};

		void FreeCommandBuffer(
		    this CommandPool const& pool,
		    FreeCommandBufferPassKey,
		    vk::CommandBuffer commands
		) noexcept;
	};

	/** @brief Keep the pool on loan until its command buffer has been freed. */
	template <> class Device::PoolDeleter<vk::CommandBuffer> {
		CommandPool m_pool;

	protected:
		void destroy(vk::CommandBuffer commands) noexcept;

	public:
		PoolDeleter() = default;
		explicit PoolDeleter(CommandPool&& pool) noexcept;
	};

	/** @brief Keeps the pool alive and preserves the timeline across successive loans. */
	template <> class Device::PoolDeleter<vk::Semaphore> {
	protected:
		LogicalDevice m_context;
		std::uint64_t m_time = SemaphoreEntry::s_binary;

		void destroy(vk::Semaphore handle) noexcept;

	public:
		PoolDeleter() = default;
		PoolDeleter(LogicalDevice const& context, std::uint64_t time) noexcept;

		[[nodiscard]] bool IsTimeline() const noexcept;

		/** @brief Reserve the next point for a GPU signal operation at queue submission. */
		[[nodiscard]] std::uint64_t Signal();
	};

	/** @brief Keeps the fence pool alive until the loan is returned. */
	template <> class Device::PoolDeleter<vk::Fence> {
	protected:
		LogicalDevice m_context;

		void destroy(vk::Fence fence) noexcept;

	public:
		PoolDeleter() = default;
		explicit PoolDeleter(LogicalDevice const& context) noexcept;
	};

} // namespace fyuu_rhi::vulkan

namespace fyuu_rhi {

	template <> struct RebindSinks<vulkan::LogicalDevice> {
		vulkan::LogicalDevice& native;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	/** @brief Creates the Vulkan device, requests its queues, and initializes VMA. */
	template <> struct CreateLogicalDevice<vulkan::PhysicalDevice> {
		vulkan::PhysicalDevice const& physical_device;

		[[nodiscard]] vulkan::LogicalDevice operator()(
		    std::span<log::Sink* const> sinks = {}
		) const;
	};

} // namespace fyuu_rhi
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
