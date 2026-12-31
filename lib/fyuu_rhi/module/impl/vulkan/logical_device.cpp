module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#include <set>
#include <vector>

#include <functional>

#include <string>

#include <cstdint>
#include <type_traits>

#include <chrono>

#include <atomic>
#include <mutex>
#include <thread>

#if defined(__linux__) && !defined(__ANDROID__)
#include <variant>
#endif

#include <string_view>

#include <source_location>

#include <span>

#include <bit>

#include <format>

#include <semaphore>
#include <stop_token>

#include <coroutine>
#endif // !defined(__cpp_lib_modules)
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#undef None
#endif
#include <vma/vk_mem_alloc.h>
#include <boost/lockfree/queue.hpp>
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/scope_fail.hpp>
#include <tbb/concurrent_hash_map.h>
#include <tbb/concurrent_queue.h>
#include <tbb/task_arena.h>
#include <tbb/task_group.h>
#endif

module fyuu_rhi;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__) && !defined(FYUU_RHI_MEASURE_STORAGE)
#if defined(__cpp_lib_modules)
import std;
#endif
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif
import :core;
import :execution;
import :cache_disk;
import :instance_dispatching;
import :vulkan_instance;
import :vulkan_logical_device;
import :cache_lru;
import :vulkan_utility;

namespace fyuu_rhi::vulkan {
	cache::DiskCache& Device::GetDiskCache() const noexcept {
		return getHeader().disk_cache;
	}

	void Device::ReturnQueue(CommandQueueInfo const& info) const noexcept {
		if (!getHeader().queues.bounded_push(info)) {
			std::terminate();
		}
	}

	PhysicalDevice Device::GetPhysicalDevice() const noexcept {
		return getHeader().physical_device;
	}

	vk::detail::DispatchLoaderDynamic const& Device::GetDispatcher() const noexcept {
		return getHeader().dispatcher;
	}

	[[noreturn]] void Device::LogAndThrow(
	    vk::Result result,
	    std::string_view operation,
	    std::source_location const& location
	) const {
		vk::SystemError error{vk::make_error_code(result), std::string{operation}};
		WriteLog(
		    log::Level::Error,
		    location,
		    "Vulkan (VkResult {}): {}",
		    static_cast<int>(result),
		    error.what()
		);
		throw error;
	}

	vk::DeviceSize Device::GetImageAllocationSize(vk::ImageCreateInfo const& info) const {
		auto const device = get();
		auto const& header = getHeader();
		auto const& dispatcher = header.dispatcher;
		vk::DeviceImageMemoryRequirements const query{&info};
		auto const& physical = header.physical_device;
		auto const& instance_dispatcher = physical.GetDispatcher();
		auto const properties = physical.impl.getProperties(instance_dispatcher);
		auto const version = physical.EffectiveApiVersion(properties);
		bool const core = version >= vk::ApiVersion13;
		if (core ||
		    (version >= vk::ApiVersion11 &&
		     physical.QueryExtensionSupport(properties)
		         .Has(vk::KHRMaintenance4ExtensionName))) {
			vk::PhysicalDeviceMaintenance4Features maintenance{};
			vk::PhysicalDeviceFeatures2 features{{}, &maintenance};
			physical.impl.getFeatures2(&features, instance_dispatcher);
			if (maintenance.maintenance4) {
				return core ? device.getImageMemoryRequirements(query, dispatcher)
				                  .memoryRequirements.size :
				              device.getImageMemoryRequirementsKHR(query, dispatcher)
				                  .memoryRequirements.size;
			}
		}

		/** @brief Without maintenance4 the driver needs an unbound image for this query. */
		vk::Image image;
		auto const result = device.createImage(&info, nullptr, &image, dispatcher);
		if (result != vk::Result::eSuccess) {
			vk::SystemError error{
			    vk::make_error_code(result),
			    "Vulkan image size query failed"
			};
			WriteLog(
			    log::Level::Error,
			    std::source_location::current(),
			    "Creating an unbound image for a memory query failed (VkResult {}): {}",
			    static_cast<int>(result),
			    error.what()
			);
			throw error;
		}
		boost::scope::scope_exit destroy_image{[&]() noexcept {
			device.destroyImage(image, nullptr, dispatcher);
		}};
		return device.getImageMemoryRequirements(image, dispatcher).size;
	}

	void Device::PoolDeleter<vk::Queue>::ReturnQueue() noexcept {
		if (m_device) {
			auto device = std::move(m_device);
			device.ReturnQueue(m_info);
		}
	}

	void Device::PoolDeleter<vk::Queue>::destroy(vk::Queue) noexcept {
		ReturnQueue();
	}

	Device::PoolDeleter<vk::Queue>::PoolDeleter(
	    Device const& device,
	    CommandQueueInfo const& info
	) noexcept : m_device(device), m_info(info) {
	}

	Device::PoolDeleter<vk::Queue>& Device::PoolDeleter<vk::Queue>::operator=(
	    PoolDeleter&& other
	) noexcept {
		if (this != &other) {
			ReturnQueue();
			m_device = std::move(other.m_device);
			m_info = other.m_info;
		}
		return *this;
	}

	Device::PoolDeleter<vk::Queue>::~PoolDeleter() noexcept {
		ReturnQueue();
	}

	CommandQueueInfo const& Device::PoolDeleter<vk::Queue>::GetInfo() const noexcept {
		return m_info;
	}

	void Device::PoolDeleter<vk::Queue>::UpdateWorkload(
	    std::size_t submitted,
	    std::size_t completed
	) {
		if (submitted < m_info.submitted_work || completed < m_info.completed_work ||
		    completed > submitted) {
			throw std::invalid_argument("Invalid cumulative Vulkan queue workload");
		}
		m_info.submitted_work = submitted;
		m_info.completed_work = completed;
	}

	void SurfaceHeader::internalDestroy(
	    SurfaceHeader const& header,
	    vk::SurfaceKHR surface
	) noexcept {
		header.instance->destroySurfaceKHR(surface, nullptr, header.instance.GetDispatcher());
	}

	void SwapChainHeader::internalDestroy(
	    SwapChainHeader const& header,
	    vk::SwapchainKHR chain
	) noexcept {
		header.device->destroySwapchainKHR(chain, nullptr, header.device.GetDispatcher());
	}

	Surface SwapChain::GetSurface() const noexcept {
		return getHeader().surface;
	}

	void SwapChain::Invalidate() const noexcept {
		getHeader().out_of_date.store(true);
	}

	bool SwapChain::IsOutOfDate() const noexcept {
		return getHeader().out_of_date.load();
	}

#if defined(__linux__) && !defined(__ANDROID__)
	std::size_t PlatformHandleHash::operator()(
	    execution::PlatformHandle const& target
	) const noexcept {
		return std::visit(
		    []<class Target>(Target const& handle) {
			    auto const Combine = []<class A, class B>(A first, B second) {
				    auto const seed = std::hash<A>{}(first);
				    return seed ^
				        (std::hash<B>{}(second) + 0x9e3779b9u + (seed << 6u) + (seed >> 2u));
			    };
			    if constexpr (std::is_same_v<Target, execution::X11PlatformHandle>) {
				    return Combine(handle.display, handle.window);
			    } else if constexpr (std::is_same_v<Target, execution::WaylandPlatformHandle>) {
				    return Combine(handle.display, handle.surface);
			    } else {
				    return Combine(handle.master_fd, handle.crtc_id);
			    }
		    },
		    target
		);
	}
#endif

	void LogicalDeviceHeader::internalDestroy(
	    LogicalDeviceHeader const& header,
	    ::VmaAllocator allocator
	) noexcept {
		for (auto const& entry : header.upper_pool_cache.pools) {
			vmaDestroyPool(allocator, entry.pool);
		}
		vmaDestroyAllocator(allocator);
	}

	LogicalDeviceHeader::~LogicalDeviceHeader() noexcept {
		auto const& dispatcher = device.GetDispatcher();
		vk::Fence fence;
		while (fences.pop(fence)) {
			device->destroyFence(fence, nullptr, dispatcher);
		}
		SemaphoreEntry semaphore{};
		while (semaphores.pop(semaphore)) {
			device->destroySemaphore(semaphore.native, nullptr, dispatcher);
		}
		for (auto& [_, pools] : command_pools) {
			vk::CommandPool pool;
			while (pools.pop(pool)) {
				device->destroyCommandPool(pool, nullptr, dispatcher);
			}
		}
	}

	LogicalDevice::LogicalDevice(
	    ::VmaAllocator allocator,
	    Device const& logical_device,
	    decltype(LogicalDeviceHeader::command_pools)&& command_pools
	) : Base(allocator, logical_device, std::move(command_pools)) {
	}

	Device LogicalDevice::GetDevice() const noexcept {
		return getHeader().device;
	}

	void LogicalDevice::ReturnCommandPool(
	    ReturnCommandPoolPassKey,
	    std::uint32_t family,
	    vk::CommandPool pool
	) const noexcept {
		if (!getHeader().command_pools.at(family).bounded_push(pool)) {
			std::terminate();
		}
	}

	void LogicalDevice::ReturnSemaphore(
	    ReturnSemaphorePassKey,
	    SemaphoreEntry const& semaphore
	) const noexcept {
		if (!getHeader().semaphores.bounded_push(semaphore)) {
			std::terminate();
		}
	}

	void LogicalDevice::ReturnFence(ReturnFencePassKey, vk::Fence fence) const noexcept {
		if (!getHeader().fences.bounded_push(fence)) {
			std::terminate();
		}
	}

	CommandQueue LogicalDevice::AllocateQueue(
	    CommandQueueType required,
	    std::size_t workload
	) const {
		return SelectQueue(workload, [required](CommandQueueInfo const& info) {
			return (info.capabilities & required) == required;
		});
	}

	CommandQueue LogicalDevice::AllocatePresentQueue(vk::SurfaceKHR surface) const {
		if (!surface) {
			return {};
		}
		auto const physical = getHeader().device.GetPhysicalDevice();
		auto const& dispatcher = physical.GetDispatcher();
		return SelectQueue(1, [&](CommandQueueInfo const& info) {
			vk::Bool32 supported{};
			auto const result = physical.impl.getSurfaceSupportKHR(
			    info.identifier.family,
			    surface,
			    &supported,
			    dispatcher
			);
			if (result != vk::Result::eSuccess) {
				GetInstance(physical.parent)
				    .LogAndThrow(result, "vkGetPhysicalDeviceSurfaceSupportKHR");
			}
			return supported != 0;
		});
	}

	SwapChainCache& LogicalDevice::GetSwapChainCache() const noexcept {
		return getHeader().swap_chains;
	}

	::VmaPool LogicalDevice::GetUpperPool(
	    vk::ObjectType type,
	    std::uint32_t memory_type,
	    vk::DeviceSize size
	) const {
		constexpr vk::DeviceSize minimum_block_size = 64ull * 1024 * 1024;
		auto const block_size =
		    size <= minimum_block_size ? minimum_block_size : std::bit_ceil(size);
		auto const& header = getHeader();
		vk::Result result;
		{
			std::lock_guard lock(header.upper_pool_cache.mutex);
			for (auto const& entry : header.upper_pool_cache.pools) {
				if (entry.type == type && entry.memory_type == memory_type &&
				    entry.block_size == block_size) {
					return entry.pool;
				}
			}

			VmaPoolCreateInfo const info{
			    .memoryTypeIndex = memory_type,
			    .flags = VMA_POOL_CREATE_LINEAR_ALGORITHM_BIT,
			    .blockSize = block_size,
			    .maxBlockCount = 1
			};
			::VmaPool pool{};
			result = static_cast<vk::Result>(vmaCreatePool(get(), &info, &pool));
			if (result == vk::Result::eSuccess) {
				boost::scope::scope_fail rollback{[&]() noexcept {
					vmaDestroyPool(get(), pool);
				}};
				header.upper_pool_cache.pools.push_back({pool, block_size, memory_type, type});
				return pool;
			}
		}

		vk::SystemError error{vk::make_error_code(result), "VMA linear pool creation failed"};
		header.device.WriteLog(
		    log::Level::Error,
		    std::source_location::current(),
		    "vmaCreatePool failed for an upper {} pool ({} bytes, memory type {}, "
		    "VkResult {}): {}",
		    type == vk::ObjectType::eBuffer ? "buffer" : "image",
		    block_size,
		    memory_type,
		    static_cast<int>(result),
		    error.what()
		);
		throw error;
	}

	void Device::PoolDeleter<vk::CommandPool>::destroy(vk::CommandPool pool) noexcept {
		auto context = std::move(m_context);
		context.ReturnCommandPool({}, m_family, pool);
	}

	Device::PoolDeleter<vk::CommandPool>::PoolDeleter(
	    LogicalDevice const& context,
	    std::uint32_t family
	) noexcept : m_context(context), m_family(family) {
	}

	void Device::PoolDeleter<vk::CommandPool>::FreeCommandBuffer(
	    this CommandPool const& pool,
	    FreeCommandBufferPassKey,
	    vk::CommandBuffer commands
	) noexcept {
		auto const device = pool.m_context.GetDevice();
		device->freeCommandBuffers(pool.get(), commands, device.GetDispatcher());
	}

	void Device::PoolDeleter<vk::CommandBuffer>::destroy(vk::CommandBuffer commands) noexcept {
		m_pool.FreeCommandBuffer({}, commands);
	}

	Device::PoolDeleter<vk::CommandBuffer>::PoolDeleter(CommandPool&& pool) noexcept :
	    m_pool(std::move(pool)) {
	}

	void Device::PoolDeleter<vk::Semaphore>::destroy(vk::Semaphore handle) noexcept {
		auto context = std::move(m_context);
		context.ReturnSemaphore({}, {handle, m_time});
	}

	Device::PoolDeleter<vk::Semaphore>::PoolDeleter(
	    LogicalDevice const& context,
	    std::uint64_t time
	) noexcept : m_context(context), m_time(time) {
	}

	bool Device::PoolDeleter<vk::Semaphore>::IsTimeline() const noexcept {
		return m_context && m_time != SemaphoreEntry::s_binary;
	}

	std::uint64_t Device::PoolDeleter<vk::Semaphore>::Signal() {
		if (!IsTimeline()) {
			throw std::logic_error("Signal requires a borrowed Vulkan timeline semaphore");
		}
		if (m_time == SemaphoreEntry::s_binary - 1) {
			throw std::overflow_error("Vulkan semaphore timeline exhausted");
		}
		return ++m_time;
	}

	void Device::PoolDeleter<vk::Fence>::destroy(vk::Fence fence) noexcept {
		auto context = std::move(m_context);
		context.ReturnFence({}, fence);
	}

	Device::PoolDeleter<vk::Fence>::PoolDeleter(LogicalDevice const& context) noexcept :
	    m_context(context) {
	}

	CommandBuffer Device::PoolDeleter<vk::CommandPool>::AllocateCommandBuffer(
	    this CommandPool&& pool
	) {
		if (!pool.get()) {
			throw std::logic_error("Cannot allocate a command buffer from an empty Vulkan pool");
		}
		auto const device = pool.m_context.GetDevice();
		vk::CommandBufferAllocateInfo const info{pool.get(), vk::CommandBufferLevel::ePrimary, 1};
		auto const commands = device->allocateCommandBuffers(info, device.GetDispatcher()).front();
		return CommandBuffer{commands, Device::PoolDeleter<vk::CommandBuffer>{std::move(pool)}};
	}

	CommandPool LogicalDevice::AllocateCommandPool(CommandQueueInfo const& queue) const {
		if (!get()) {
			throw std::logic_error("Cannot borrow a command pool from an empty Vulkan device");
		}
		auto const family = queue.identifier.family;
		auto const& header = getHeader();
		auto& pools = header.command_pools.at(family);
		auto const& device = header.device;
		auto const& dispatcher = device.GetDispatcher();
		vk::CommandPool pool;
		if (pools.pop(pool)) {
			CommandPool loan{pool, PoolDeleter<vk::CommandPool>{*this, family}};
			device->resetCommandPool(pool, {}, dispatcher);
			return loan;
		}

		vk::CommandPoolCreateInfo const info{vk::CommandPoolCreateFlagBits::eTransient, family};
		pool = device->createCommandPool(info, nullptr, dispatcher);
		boost::scope::scope_fail rollback{[&]() noexcept {
			device->destroyCommandPool(pool, nullptr, dispatcher);
		}};
		pools.reserve(1);
		return CommandPool{pool, PoolDeleter<vk::CommandPool>{*this, family}};
	}

	Semaphore LogicalDevice::AllocateSemaphore() const {
		if (!get()) {
			throw std::logic_error("Cannot borrow a semaphore from an empty Vulkan device");
		}
		auto const& header = getHeader();
		SemaphoreEntry semaphore{};
		if (!header.semaphores.pop(semaphore)) {
			auto const& device = header.device;
			auto const physical = device.GetPhysicalDevice();
			auto const& instance_dispatcher = physical.GetDispatcher();
			auto const properties = physical.impl.getProperties(instance_dispatcher);
			vk::PhysicalDeviceTimelineSemaphoreFeatures support{};
			vk::PhysicalDeviceFeatures2 features{{}, &support};
			auto const instance = GetInstance(physical.parent);
			auto const& capabilities = instance.GetCapabilities();
			if (capabilities.properties2 &&
			    (physical.EffectiveApiVersion(properties) >= vk::ApiVersion12 ||
			     physical.QueryExtensionSupport(properties)
			         .Has(vk::KHRTimelineSemaphoreExtensionName))) {
				if (capabilities.api_version >= vk::ApiVersion11) {
					physical.impl.getFeatures2(&features, instance_dispatcher);
				} else {
					physical.impl.getFeatures2KHR(&features, instance_dispatcher);
				}
			}
			vk::SemaphoreTypeCreateInfo const timeline{vk::SemaphoreType::eTimeline, 0};
			vk::SemaphoreCreateInfo info;
			if (support.timelineSemaphore) {
				info.setPNext(&timeline);
			} else {
				semaphore.time = SemaphoreEntry::s_binary;
			}
			auto const& dispatcher = device.GetDispatcher();
			semaphore.native = device->createSemaphore(info, nullptr, dispatcher);
			boost::scope::scope_fail rollback{[&]() noexcept {
				device->destroySemaphore(semaphore.native, nullptr, dispatcher);
			}};
			header.semaphores.reserve(1);
		}
		return Semaphore{semaphore.native, PoolDeleter<vk::Semaphore>{*this, semaphore.time}};
	}

	Fence LogicalDevice::AllocateFence() const {
		if (!get()) {
			throw std::logic_error("Cannot borrow a fence from an empty Vulkan device");
		}
		auto const& header = getHeader();
		auto const& device = header.device;
		auto const& dispatcher = device.GetDispatcher();
		vk::Fence fence;
		if (header.fences.pop(fence)) {
			Fence loan{fence, PoolDeleter<vk::Fence>{*this}};
			device->resetFences(fence, dispatcher);
			return loan;
		}

		fence = device->createFence(vk::FenceCreateInfo{}, nullptr, dispatcher);
		boost::scope::scope_fail rollback{[&]() noexcept {
			device->destroyFence(fence, nullptr, dispatcher);
		}};
		header.fences.reserve(1);
		return Fence{fence, PoolDeleter<vk::Fence>{*this}};
	}
} // namespace fyuu_rhi::vulkan

/** @brief Hashes the queue family and index as a single device-local identifier. */
template <> struct std::hash<fyuu_rhi::vulkan::QueueIdentifier> {
	std::size_t operator()(fyuu_rhi::vulkan::QueueIdentifier const& id) const noexcept {
		return std::hash<std::uint64_t>{}((std::uint64_t{id.family} << 32u) | id.index);
	}
};

namespace fyuu_rhi {
	void RebindSinks<vulkan::LogicalDevice>::operator()(std::span<log::Sink* const> sinks) const {
		auto const device = native.GetDevice();
		auto instance = vulkan::GetInstance(device.GetPhysicalDevice().parent);
		if (!instance) {
			throw std::logic_error("Cannot rebind sinks without a Vulkan instance");
		}
		instance.GetSinkSystem().Rebind(device.get(), sinks);
	}
} // namespace fyuu_rhi

namespace {
	/** @brief The registry accessor pins these borrows until the device is unregistered. */
	struct FaultTarget {
		vk::Device device;
		vk::detail::DispatchLoaderDynamic const& dispatcher;
		fyuu_rhi::vulkan::SinkSystem const& sinks;
	};

	using FaultRegistry = tbb::concurrent_hash_map<std::uint64_t, FaultTarget>;
	FaultRegistry s_fault_devices;

	std::counting_semaphore<> s_poll_changed{0};

	using fyuu_rhi::vulkan::PendingWait;
	std::atomic<PendingWait*> s_waiters{};

	/** @brief Resume outside the polling loop after the wait has been detached. */
	struct ResumeWait {
		std::coroutine_handle<> continuation;

		void operator()() const noexcept {
			continuation.resume();
		}
	};

	tbb::concurrent_queue<std::set<std::uint64_t>::node_type> s_new_devices;
	std::atomic_flag s_batch_pending{};
	/** @brief Only the single outstanding TBB batch accesses this iteration index. */
	std::set<std::uint64_t> s_fault_keys;

	/** @brief Drain available reports without blocking a worker. */
	void WriteFaultReports(FaultTarget const& target) {
		auto const& [device, dispatcher, sinks] = target;
		auto const key = fyuu_rhi::vulkan::SinkSystem::DeviceKey(device);
		using Flags = vk::DeviceFaultFlagBitsKHR;
		for (;;) {
			vk::DeviceFaultInfoKHR report;
			std::uint32_t count = 1;
			auto const result = device.getFaultReportsKHR(0, &count, &report, dispatcher);
			if (result == vk::Result::eTimeout) {
				return;
			}
			if (result != vk::Result::eSuccess && result != vk::Result::eIncomplete) {
				sinks.WriteLog(
				    key,
				    fyuu_rhi::log::Level::Error,
				    std::format("getFaultReportsKHR failed (VkResult {})", static_cast<int>(result))
				);
				return;
			}
			if (!count) {
				return;
			}
			auto const level = report.flags & Flags::eFlagDeviceLost ?
			    fyuu_rhi::log::Level::Error :
			    fyuu_rhi::log::Level::Warning;
			sinks.WriteLog(
			    key,
			    level,
			    std::format(
			        "GPU fault group {} (flags {:#x}): {}",
			        report.groupId,
			        static_cast<std::uint32_t>(report.flags),
			        report.description.data()
			    )
			);
			if (report.flags & Flags::eFlagMemoryAddress) {
				auto const& address = report.faultAddressInfo;
				sinks.WriteLog(
				    key,
				    level,
				    std::format(
				        "GPU memory access type {} at {:#x}, precision {}",
				        static_cast<int>(address.addressType),
				        address.reportedAddress,
				        address.addressPrecision
				    )
				);
			}
			if (report.flags & Flags::eFlagInstructionAddress) {
				auto const& address = report.instructionAddressInfo;
				sinks.WriteLog(
				    key,
				    level,
				    std::format(
				        "GPU instruction type {} at {:#x}, precision {}",
				        static_cast<int>(address.addressType),
				        address.reportedAddress,
				        address.addressPrecision
				    )
				);
			}
			if (report.flags & Flags::eFlagVendor) {
				auto const& vendor = report.vendorInfo;
				sinks.WriteLog(
				    key,
				    level,
				    std::format(
				        "GPU vendor: {} (code {:#x}, data {:#x})",
				        vendor.description.data(),
				        vendor.vendorFaultCode,
				        vendor.vendorFaultData
				    )
				);
			}
			if (result != vk::Result::eIncomplete) {
				return;
			}
		}
	}

	/** @brief Apply registrations without traversing a concurrently modified hash map. */
	void PollFaultReports() noexcept {
		std::set<std::uint64_t>::node_type node;
		while (s_new_devices.try_pop(node)) {
			s_fault_keys.insert(std::move(node));
		}
		for (auto it = s_fault_keys.begin(); it != s_fault_keys.end();) {
			try {
				FaultRegistry::const_accessor entry;
				if (!s_fault_devices.find(entry, *it)) {
					it = s_fault_keys.erase(it);
					continue;
				}
				WriteFaultReports(entry->second);
			} catch (...) {
				/// @brief A failing sink must not interrupt other devices.
			}
			++it;
		}
		s_batch_pending.clear();
	}

	/** @brief One timer services all suspended waits and device fault reports. */
	void RunFaultPolling(std::stop_token stop) {
		using Clock = std::chrono::steady_clock;
		std::stop_callback wake{
		    stop,
		    std::bind_front(&std::counting_semaphore<>::release, &s_poll_changed, 1)
		};
		auto next_fault = Clock::now();
		auto next_wait = Clock::now();
		PendingWait* pending = nullptr;
		tbb::task_group batch;
		while (!stop.stop_requested()) {
			auto const faults = !s_fault_devices.empty() || !s_new_devices.empty();
			auto const waiting = pending || s_waiters.load() != nullptr;
			if (!faults && !waiting) {
				s_poll_changed.acquire();
				continue;
			}
			auto const deadline =
			    waiting && (!faults || next_wait < next_fault) ? next_wait : next_fault;
			auto const now = Clock::now();
			if (now < deadline) {
				static_cast<void>(s_poll_changed.try_acquire_until(deadline));
				continue;
			}
			if (waiting && now >= next_wait) {
				auto* incoming = s_waiters.exchange(nullptr);
				while (incoming) {
					auto* wait = incoming;
					incoming = wait->next;
					wait->next = pending;
					pending = wait;
				}
				for (auto link = &pending; *link;) {
					auto* wait = *link;
					if (!wait->await_ready()) {
						link = &wait->next;
						continue;
					}
					*link = wait->next;
					auto const continuation = wait->continuation;
					try {
						tbb::this_task_arena::enqueue(ResumeWait{continuation});
					} catch (...) {
						continuation.resume();
					}
				}
				next_wait = Clock::now() + std::chrono::milliseconds{1};
			}
			if (faults && now >= next_fault) {
				next_fault = now + std::chrono::milliseconds{100};
				if (!s_batch_pending.test_and_set()) {
					try {
						tbb::this_task_arena::enqueue(batch.defer(&PollFaultReports));
					} catch (...) {
						PollFaultReports();
					}
				}
			}
		}
		batch.wait();
	}
} // namespace

namespace fyuu_rhi::vulkan {
	void DeviceHeader::internalDestroy(
	    DeviceHeader const& header,
	    vk::Device device
	) noexcept {
		auto const key = SinkSystem::DeviceKey(device);
		s_fault_devices.erase(key);
		if (auto instance = GetInstance(header.physical_device.parent)) {
			instance.GetSinkSystem().Unbind(device);
		}
		device.destroy(nullptr, header.dispatcher);
	}

	bool PendingWait::await_ready() noexcept {
		auto const& dispatcher = device.GetDispatcher();
		try {
			if (fence) {
				status = device->getFenceStatus(fence, dispatcher);
			} else {
				std::uint64_t value{};
				status = core_timeline ?
				    device->getSemaphoreCounterValue(semaphore, &value, dispatcher) :
				    device->getSemaphoreCounterValueKHR(semaphore, &value, dispatcher);
				if (status == vk::Result::eSuccess && value < point) {
					status = vk::Result::eNotReady;
				}
			}
		} catch (vk::SystemError const& error) {
			status = static_cast<vk::Result>(error.code().value());
		} catch (...) {
			status = vk::Result::eErrorUnknown;
		}
		return status != vk::Result::eNotReady;
	}

	void PendingWait::await_suspend(std::coroutine_handle<> parent) noexcept {
		continuation = parent;
		auto* head = s_waiters.load();
		do {
			next = head;
		} while (!s_waiters.compare_exchange_weak(head, this));
		if (!head) {
			s_poll_changed.release();
		}
	}

	vk::Result PendingWait::await_resume() const noexcept {
		return status;
	}
} // namespace fyuu_rhi::vulkan

namespace fyuu_rhi {
	vulkan::LogicalDevice CreateLogicalDevice<vulkan::PhysicalDevice>::operator()(
	    std::span<log::Sink* const> sinks
	) const {
		auto instance = vulkan::GetInstance(physical_device.parent);
		if (!instance || !physical_device.impl) {
			constexpr auto message =
			    "Cannot create a Vulkan device from an empty physical device";
			instance.WriteLog(
			    log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::logic_error(message);
		}

		auto const& instance_dispatcher = instance.GetDispatcher();
		auto const properties = physical_device.impl.getProperties(instance_dispatcher);
		auto const support = physical_device.QueryExtensionSupport(properties);
		auto const version = support.api_version;
		if (!support.Has(vk::KHRSwapchainExtensionName)) {
			auto const message = std::format(
			    "Vulkan adapter '{}' does not support {}",
			    properties.deviceName.data(),
			    vk::KHRSwapchainExtensionName
			);
			instance.WriteLog(
			    log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::runtime_error(message);
		}

		/** @brief Keep each feature in the same chain from the support query through creation. */
		vk::PhysicalDeviceFeatures2 features;
		std::vector<char const*> enabled_extensions{vk::KHRSwapchainExtensionName};
		auto Chain = [&](auto& feature) {
			feature.pNext = features.pNext;
			features.pNext = &feature;
		};
		auto Enable = [&](char const* name, auto&... feature) {
			if (!support.Has(name)) {
				instance.WriteLog(
				    log::Level::Warning,
				    std::source_location::current(),
				    "Optional Vulkan device extension '{}' is unavailable on '{}'",
				    name,
				    properties.deviceName.data()
				);
				return false;
			}
			enabled_extensions.push_back(name);
			(Chain(feature), ...);
			return true;
		};

		vk::PhysicalDeviceFaultFeaturesKHR fault_khr;
		vk::PhysicalDeviceFaultFeaturesEXT fault_ext;
		auto EnableFaultReporting = [&](char const* name, auto& fault) {
			if (!support.instance.properties2 || !support.Has(name)) {
				return false;
			}
			vk::PhysicalDeviceFeatures2 query;
			query.pNext = &fault;
			if (support.instance.api_version >= vk::ApiVersion11) {
				physical_device.impl.getFeatures2(&query, instance_dispatcher);
			} else {
				physical_device.impl.getFeatures2KHR(&query, instance_dispatcher);
			}
			return fault.deviceFault && Enable(name, fault);
		};
		if (!EnableFaultReporting(vk::KHRDeviceFaultExtensionName, fault_khr)) {
			EnableFaultReporting(vk::EXTDeviceFaultExtensionName, fault_ext);
		}

		/** @brief Vulkan 1.2 introduced both aggregate feature structures. */
		vk::PhysicalDeviceVulkan11Features vulkan11;
		vk::PhysicalDeviceVulkan12Features vulkan12;
		vk::PhysicalDeviceVulkan13Features vulkan13;
		vk::PhysicalDeviceVulkan14Features vulkan14;
		vk::PhysicalDeviceShaderDrawParametersFeatures draw_parameters;
		vk::PhysicalDeviceMultiviewFeatures multiview;
		vk::PhysicalDeviceTimelineSemaphoreFeatures timeline;
		vk::PhysicalDeviceDescriptorIndexingFeatures indexing;
		vk::PhysicalDeviceBufferDeviceAddressFeatures address;
		vk::PhysicalDeviceHostQueryResetFeatures host_reset;
		vk::PhysicalDeviceShaderSubgroupExtendedTypesFeatures subgroup_types;
		if (version >= vk::ApiVersion12) {
			Chain(vulkan11);
			Chain(vulkan12);
		} else if (support.instance.properties2) {
			if (version >= vk::ApiVersion11) {
				Chain(draw_parameters);
				Chain(multiview);
				Enable(vk::KHRBufferDeviceAddressExtensionName, address);
				Enable(vk::KHRShaderSubgroupExtendedTypesExtensionName, subgroup_types);
			}
			if (version >= vk::ApiVersion11 ||
			    (support.Has(vk::EXTDescriptorIndexingExtensionName) &&
			     Enable(vk::KHRMaintenance3ExtensionName))) {
				Enable(vk::EXTDescriptorIndexingExtensionName, indexing);
			}
			Enable(vk::KHRTimelineSemaphoreExtensionName, timeline);
			Enable(vk::EXTHostQueryResetExtensionName, host_reset);
		}

		/** @brief Dynamic rendering and fragment shading rate share the render pass dependency. */
		bool const wants_render_pass = support.Has(vk::KHRFragmentShadingRateExtensionName) ||
		    support.Has(vk::KHRDynamicRenderingExtensionName);
		bool const render_pass2 = version >= vk::ApiVersion12 ||
		    (version >= vk::ApiVersion11 && wants_render_pass &&
			 Enable(vk::KHRCreateRenderpass2ExtensionName));
		vk::PhysicalDeviceDynamicRenderingFeatures dynamic_rendering;
		vk::PhysicalDeviceSynchronization2Features synchronization2;
		vk::PhysicalDeviceMaintenance4Features maintenance4;
		vk::PhysicalDevicePipelineCreationCacheControlFeatures cache_control;
		vk::PhysicalDevicePrivateDataFeatures private_data;
		vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT dynamic_state;
		vk::PhysicalDeviceExtendedDynamicState2FeaturesEXT dynamic_state2;
		bool has_dynamic_rendering = version >= vk::ApiVersion13;
		if (has_dynamic_rendering) {
			Chain(vulkan13);
		} else {
			Enable(vk::EXTPipelineCreationFeedbackExtensionName);
			if (support.instance.properties2) {
				if (render_pass2 && support.Has(vk::KHRDynamicRenderingExtensionName) &&
				    (version >= vk::ApiVersion12 ||
				     Enable(vk::KHRDepthStencilResolveExtensionName))) {
					has_dynamic_rendering =
					    Enable(vk::KHRDynamicRenderingExtensionName, dynamic_rendering);
				}
				if (version >= vk::ApiVersion11) {
					Enable(vk::KHRMaintenance4ExtensionName, maintenance4);
				}
				Enable(vk::KHRSynchronization2ExtensionName, synchronization2);
				Enable(vk::EXTExtendedDynamicStateExtensionName, dynamic_state);
				Enable(vk::EXTExtendedDynamicState2ExtensionName, dynamic_state2);
				Enable(vk::EXTPipelineCreationCacheControlExtensionName, cache_control);
				Enable(vk::EXTPrivateDataExtensionName, private_data);
			}
		}
		if (version >= vk::ApiVersion14) {
			Chain(vulkan14);
		}

		vk::PhysicalDeviceSwapchainMaintenance1FeaturesKHR swapchain_maintenance;
		vk::PhysicalDevicePresentIdFeaturesKHR present_id;
		vk::PhysicalDevicePresentWaitFeaturesKHR present_wait;
		vk::PhysicalDevicePresentModeFifoLatestReadyFeaturesKHR fifo_latest_ready;
		if (support.instance.properties2) {
			if (support.instance.surface_maintenance1_khr &&
			    support.Has(vk::KHRSwapchainMaintenance1ExtensionName)) {
				Enable(vk::KHRSwapchainMaintenance1ExtensionName, swapchain_maintenance);
			} else if (support.instance.surface_maintenance1_ext) {
				Enable(vk::EXTSwapchainMaintenance1ExtensionName, swapchain_maintenance);
			}
			if (Enable(vk::KHRPresentIdExtensionName, present_id)) {
				Enable(vk::KHRPresentWaitExtensionName, present_wait);
			}
			if (support.instance.surface_capabilities2) {
#if defined(_WIN32)
				Enable(vk::EXTFullScreenExclusiveExtensionName);
#endif // defined(_WIN32)
				Enable(vk::KHRPresentModeFifoLatestReadyExtensionName, fifo_latest_ready);
			}
		}

		/** @brief Mesh shading and both ray tracing paths require SPIR-V 1.4. */
		vk::PhysicalDeviceAccelerationStructureFeaturesKHR acceleration;
		vk::PhysicalDeviceRayTracingPipelineFeaturesKHR ray_pipeline;
		vk::PhysicalDeviceRayQueryFeaturesKHR ray_query;
		vk::PhysicalDeviceFragmentShadingRateFeaturesKHR shading_rate;
		vk::PhysicalDeviceMeshShaderFeaturesEXT mesh;
		bool const acceleration_supported = support.SupportsAccelerationStructure();
		if (acceleration_supported) {
			Enable(vk::KHRDeferredHostOperationsExtensionName);
			Enable(vk::KHRAccelerationStructureExtensionName, acceleration);
		}
		if (render_pass2) {
			Enable(vk::KHRFragmentShadingRateExtensionName, shading_rate);
		}
		if (support.SupportsSpirv14() &&
		    (support.Has(vk::EXTMeshShaderExtensionName) ||
		     (acceleration_supported &&
		      (support.Has(vk::KHRRayTracingPipelineExtensionName) ||
		       support.Has(vk::KHRRayQueryExtensionName))))) {
			if (version < vk::ApiVersion12) {
				Enable(vk::KHRShaderFloatControlsExtensionName);
				Enable(vk::KHRSpirv14ExtensionName);
			}
			Enable(vk::EXTMeshShaderExtensionName, mesh);
			if (acceleration_supported) {
				Enable(vk::KHRRayTracingPipelineExtensionName, ray_pipeline);
				Enable(vk::KHRRayQueryExtensionName, ray_query);
			}
		}

		vk::PhysicalDeviceMemoryPriorityFeaturesEXT memory_priority;
		vk::PhysicalDeviceShaderObjectFeaturesEXT shader_object;
		vk::PhysicalDevicePipelineExecutablePropertiesFeaturesKHR pipeline_executable;
		bool const memory_budget_enabled =
		    support.instance.properties2 && Enable(vk::EXTMemoryBudgetExtensionName);
		if (support.instance.properties2) {
			Enable(vk::EXTMemoryPriorityExtensionName, memory_priority);
			Enable(vk::KHRPipelineExecutablePropertiesExtensionName, pipeline_executable);
			if (has_dynamic_rendering) {
				Enable(vk::EXTShaderObjectExtensionName, shader_object);
			}
		}

		if (support.instance.api_version >= vk::ApiVersion11) {
			physical_device.impl.getFeatures2(&features, instance_dispatcher);
		} else if (support.instance.properties2) {
			physical_device.impl.getFeatures2KHR(&features, instance_dispatcher);
		} else {
			features.features = physical_device.impl.getFeatures(instance_dispatcher);
		}

		/** @brief Report recoverable faults without making them fatal. */
		fault_khr.deviceFaultDeviceLostOnMasked = false;

		/** @brief The KHR commands require pushDescriptor when Vulkan 1.4 features are chained. */
		if (support.instance.properties2 &&
		    (version < vk::ApiVersion14 || vulkan14.pushDescriptor)) {
			Enable(vk::KHRPushDescriptorExtensionName);
		}

		/** @brief Preserve robust access on devices that cannot update bound buffer descriptors. */
		auto ResolveBufferUpdates = [&](auto& descriptors) {
			if (!features.features.robustBufferAccess ||
			    !(descriptors.descriptorBindingUniformBufferUpdateAfterBind ||
			      descriptors.descriptorBindingStorageBufferUpdateAfterBind ||
			      descriptors.descriptorBindingUniformTexelBufferUpdateAfterBind ||
			      descriptors.descriptorBindingStorageTexelBufferUpdateAfterBind)) {
				return;
			}
			vk::PhysicalDeviceDescriptorIndexingProperties limits;
			vk::PhysicalDeviceProperties2 query{{}, &limits};
			if (support.instance.api_version >= vk::ApiVersion11) {
				physical_device.impl.getProperties2(&query, instance_dispatcher);
			} else {
				physical_device.impl.getProperties2KHR(&query, instance_dispatcher);
			}
			if (!limits.robustBufferAccessUpdateAfterBind) {
				descriptors.descriptorBindingUniformBufferUpdateAfterBind = false;
				descriptors.descriptorBindingStorageBufferUpdateAfterBind = false;
				descriptors.descriptorBindingUniformTexelBufferUpdateAfterBind = false;
				descriptors.descriptorBindingStorageTexelBufferUpdateAfterBind = false;
			}
		};
		if (version >= vk::ApiVersion12) {
			ResolveBufferUpdates(vulkan12);
		} else {
			ResolveBufferUpdates(indexing);
		}

		/** @brief Remove dependent features whose prerequisites were not reported. */
		bool const address_enabled =
		    vulkan12.bufferDeviceAddress || address.bufferDeviceAddress;
		if (!address_enabled) {
			acceleration = vk::PhysicalDeviceAccelerationStructureFeaturesKHR{
			    {},
			    {},
			    {},
			    {},
			    {},
			    acceleration.pNext
			};
		}
		if (!acceleration.accelerationStructure) {
			ray_pipeline = vk::PhysicalDeviceRayTracingPipelineFeaturesKHR{
			    {},
			    {},
			    {},
			    {},
			    {},
			    ray_pipeline.pNext
			};
			ray_query.rayQuery = false;
		}
		if (!shading_rate.primitiveFragmentShadingRate) {
			mesh.primitiveFragmentShadingRateMeshShader = false;
		}
		if (!vulkan11.multiview && !multiview.multiview) {
			mesh.multiviewMeshShader = false;
		}
		if (!present_id.presentId) {
			present_wait.presentWait = false;
		}
		if (!vulkan13.dynamicRendering && !dynamic_rendering.dynamicRendering) {
			shader_object.shaderObject = false;
		}

		auto const queue_families =
		    physical_device.impl.getQueueFamilyProperties(instance_dispatcher);
		std::vector<std::vector<float>> queue_priorities;
		queue_priorities.reserve(queue_families.size());
		std::vector<vk::DeviceQueueCreateInfo> queue_create_infos;
		queue_create_infos.reserve(queue_families.size());
		decltype(vulkan::LogicalDeviceHeader::command_pools) command_pools;
		command_pools.reserve(queue_families.size());
		std::size_t total_queues = 0;
		for (std::size_t family = 0u; family < queue_families.size(); ++family) {
			auto const queue_count = queue_families[family].queueCount;
			if (queue_count == 0u) {
				continue;
			}
			total_queues += queue_count;
			command_pools.try_emplace(family, 0u);
			auto& priorities = queue_priorities.emplace_back(queue_count, 1.0f);
			if (priorities.size() > 1u) {
				auto const last = static_cast<float>(priorities.size() - 1u);
				for (std::size_t queue = 1u; queue < priorities.size(); ++queue) {
					priorities[queue] -= static_cast<float>(queue) / last;
				}
			}
			queue_create_infos.emplace_back(
			    vk::DeviceQueueCreateFlags{},
			    static_cast<std::uint32_t>(family),
			    priorities
			);
		}
		if (queue_create_infos.empty()) {
			constexpr auto message = "The Vulkan physical device exposes no usable queues";
			instance.WriteLog(
			    log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::runtime_error(message);
		}

		instance.WriteLog(
		    log::Level::Debug,
		    std::source_location::current(),
		    "Requesting Vulkan device extensions on '{}' [{}]",
		    properties.deviceName.data(),
		    vulkan::FormatExtensions(enabled_extensions)
		);
		instance.WriteLog(
		    log::Level::Debug,
		    std::source_location::current(),
		    "Vulkan device features (timelineSemaphore={}, synchronization2={}, "
		    "dynamicRendering={}, meshShader={}, taskShader={}, accelerationStructure={}, "
		    "rayTracingPipeline={}, rayQuery={}, shaderObject={})",
		    vulkan12.timelineSemaphore || timeline.timelineSemaphore,
		    vulkan13.synchronization2 || synchronization2.synchronization2,
		    vulkan13.dynamicRendering || dynamic_rendering.dynamicRendering,
		    bool(mesh.meshShader),
		    bool(mesh.taskShader),
		    bool(acceleration.accelerationStructure),
		    bool(ray_pipeline.rayTracingPipeline),
		    bool(ray_query.rayQuery),
		    bool(shader_object.shaderObject)
		);
		vk::DeviceCreateInfo const create_info(
		    {},
		    queue_create_infos,
		    {},
		    enabled_extensions,
		    support.instance.properties2 ? nullptr : &features.features,
		    support.instance.properties2 ? &features : nullptr
		);
		auto dispatcher = instance_dispatcher;
		vk::Device device;
		if (auto const result = physical_device.impl.createDevice(
		        &create_info,
		        nullptr,
		        &device,
		        instance_dispatcher
		    );
		    result != vk::Result::eSuccess) {
			instance.LogAndThrow(result, "vkCreateDevice");
		}
		dispatcher.init(device);
		boost::scope::scope_fail destroy_device{[&]() noexcept {
			device.destroy(nullptr, dispatcher);
		}};
		vulkan::Device logical_device{
		    device,
		    physical_device,
		    cache::DiskCache{instance.GetCacheDirectory()},
		    dispatcher,
		    total_queues
		};
		destroy_device.set_active(false);
		instance.GetSinkSystem().Rebind(logical_device.get(), sinks);
		static std::jthread s_timer{RunFaultPolling};
		if (fault_khr.deviceFault) {
			auto const key = vulkan::SinkSystem::DeviceKey(device);
			s_fault_devices.emplace(
			    key,
			    FaultTarget{device, logical_device.GetDispatcher(), instance.GetSinkSystem()}
			);
			/// @brief Allocate the index node during creation so the polling task cannot fail allocation.
			std::set<std::uint64_t> registration{key};
			s_new_devices.push(registration.extract(registration.begin()));
			s_poll_changed.release();
		}
		for (auto const& info : queue_create_infos) {
			auto const family = info.queueFamilyIndex;
			auto const flags = queue_families[family].queueFlags;
			using Type = vulkan::CommandQueueType;
			auto capabilities = Type::None;
			if (flags & vk::QueueFlagBits::eGraphics) {
				capabilities |= Type::Graphics;
			}
			if (flags & vk::QueueFlagBits::eCompute) {
				capabilities |= Type::Compute;
			}
			/** @brief Graphics and compute families implicitly support transfer operations. */
			if (capabilities != Type::None || (flags & vk::QueueFlagBits::eTransfer)) {
				capabilities |= Type::Copy;
			}
			for (std::uint32_t index = 0; index < info.queueCount; ++index) {
				vulkan::CommandQueueInfo const queue{
				    .identifier = {family, index},
				    .submitted_work = 0,
				    .completed_work = 0,
				    .priority = info.pQueuePriorities[index],
				    .capabilities = capabilities
				};
				/// @brief Return each initial queue to the preallocated pool.
				vulkan::PoolDeleter<vk::Queue> initial_queue{logical_device, queue};
			}
		}
		logical_device.WriteLog(
		    log::Level::Info,
		    std::source_location::current(),
		    "Created Vulkan logical device on '{}' (API {}.{}.{}, {} extensions, {} queues in "
		    "{} families)",
		    properties.deviceName.data(),
		    vk::apiVersionMajor(version),
		    vk::apiVersionMinor(version),
		    vk::apiVersionPatch(version),
		    enabled_extensions.size(),
		    total_queues,
		    queue_create_infos.size()
		);

		VmaVulkanFunctions const vulkan_functions{
		    .vkGetInstanceProcAddr = instance.GetDispatcher().vkGetInstanceProcAddr,
		    .vkGetDeviceProcAddr = logical_device.GetDispatcher().vkGetDeviceProcAddr
		};
		VmaAllocatorCreateFlags allocator_flags{};
		if (memory_budget_enabled) {
			allocator_flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
		}
		if (address_enabled) {
			allocator_flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
		}
		if (memory_priority.memoryPriority) {
			allocator_flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_PRIORITY_BIT;
		}
		if (maintenance4.maintenance4) {
			allocator_flags |= VMA_ALLOCATOR_CREATE_KHR_MAINTENANCE4_BIT;
		}
		VmaAllocatorCreateInfo const allocator_info{
		    .flags = allocator_flags,
		    .physicalDevice = static_cast<VkPhysicalDevice>(physical_device.impl),
		    .device = static_cast<VkDevice>(logical_device.get()),
		    .pVulkanFunctions = &vulkan_functions,
		    .instance = static_cast<VkInstance>(instance.get()),
		    .vulkanApiVersion = version
		};

		::VmaAllocator native_allocator = nullptr;
		auto const allocator_result =
		    static_cast<vk::Result>(vmaCreateAllocator(&allocator_info, &native_allocator));
		if (allocator_result != vk::Result::eSuccess || !native_allocator) {
			if (native_allocator) {
				vmaDestroyAllocator(native_allocator);
			}
			auto const message = std::format(
			    "VMA allocator creation failed ({})",
			    allocator_result == vk::Result::eSuccess ? "null allocator" :
			                                               vk::to_string(allocator_result)
			);
			logical_device.WriteLog(
			    log::Level::Error,
			    std::source_location::current(),
			    "{}",
			    message
			);
			throw std::runtime_error(message);
		}
		boost::scope::scope_fail destroy_allocator{[&]() noexcept {
			vmaDestroyAllocator(native_allocator);
		}};

		logical_device.WriteLog(
		    log::Level::Info,
		    std::source_location::current(),
		    "Created VMA allocator (memoryBudget={}, memoryPriority={}, "
		    "bufferDeviceAddress={}, maintenance4={})",
		    memory_budget_enabled,
		    bool(memory_priority.memoryPriority),
		    address_enabled,
		    vulkan13.maintenance4 || maintenance4.maintenance4
		);
		return vulkan::LogicalDevice{
		    native_allocator,
		    logical_device,
		    std::move(command_pools)
		};
	}
} // namespace fyuu_rhi
#endif
