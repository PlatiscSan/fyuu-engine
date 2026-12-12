module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <deque>
#include <exception>
#include <memory>
#include <utility>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <string>

#include <limits>

#include <cstdint>
#include <array>
#include <unordered_set>
#include <mutex>

#include <optional>
#include <variant>
#include <string_view>

#elif defined(__linux__) && defined(__clang__)
#include <memory>
#endif // !defined(__cpp_lib_modules)
#if !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif // !defined(__APPLE__) && defined(FYUU_RHI_USE_VULKAN_HEADER)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:vulkan_data;
#if !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif // !defined(FYUU_RHI_USE_VULKAN_HEADER)
import :lru;
import :cache;
import :log;
import :memory_pressure;
import :pipeline;
import :execution;
import :resource;
import :vulkan_memory_allocator;
import :vulkan_queue_allocator;

namespace fyuu_rhi::vulkan {

	struct Instance {
		/// @brief Diagnostics; declared first so it outlives every member that reports through it.
		fyuu_rhi::log::LoggerHandle log;
		/// @brief Cache; declared first so it outlives every member that uses it.
		cache::CacheHandle cache;
		std::unordered_set<std::string_view> enabled_extensions;
		std::unordered_set<std::string_view> enabled_layers;
		std::shared_ptr<vk::detail::DispatchLoaderDynamic> dispatcher;
		vk::SharedInstance impl;
		vk::SharedDebugUtilsMessengerEXT debug_messenger;
	};

	/// Instance extensions that were actually enabled, needed to gate device
	/// extensions that depend on an instance-level extension (e.g. swapchain
	/// maintenance). The VkInstance handle itself is recoverable from impl via
	/// getDestructorType(), so only the enabled names are retained here.
	struct PhysicalDevice {
		/// @brief Diagnostics borrowed from the owning instance; outlives every reporting member.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		vk::SharedPhysicalDevice impl;
		std::shared_ptr<vk::detail::DispatchLoaderDynamic> dispatcher;
		std::vector<std::string_view> enabled_instance_extensions;
	};

	struct LogicalDevice {
		/// @brief Diagnostics borrowed from the owning instance; outlives the teardown paths.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		vk::SharedPhysicalDevice physical_device;
		QueueAllocator queue_alloc;
		vk::SharedDevice impl;
		std::shared_ptr<vk::detail::DispatchLoaderDynamic> dispatcher;
		MemoryAllocator memory_allocator;
		/// Feature structs that actually got enabled; runtime code branches on these.
		std::vector<vk::StructureType> enabled_features;
		/// Core 1.0 features the created device asked for. getFeatures2 leaves only the
		/// supported ones set, so these are exactly the enabled capabilities.
		vk::PhysicalDeviceFeatures core_features{};
		/// Device limit for VkSamplerCreateInfo::maxAnisotropy.
		float max_sampler_anisotropy = 1.0f;
	};

	struct TimelineCompletion {
		vk::SharedSemaphore semaphore;
		std::uint64_t value;
	};

	/// Either a timeline wait (semaphore and value) or a plain fence. The fence alternative is
	/// the fence itself rather than a single-field wrapper around it.
	using CompletionPoint = std::variant<std::monostate, TimelineCompletion, vk::SharedFence>;

	class BinaryCompletionPointAllocator final
	    : public std::enable_shared_from_this<BinaryCompletionPointAllocator> {
	public:
		/** @brief Retires one submission fence and returns its consumed semaphores to their pool. */
		class ManagedBinaryCompletionPoint {
		public:
			std::shared_ptr<BinaryCompletionPointAllocator> m_owner;
			vk::SharedFence m_fence;
			std::vector<vk::SharedSemaphore> m_consumed_semaphores;
			bool m_submitted = false;
			/// @brief Published resource completions keep this fence signaled until their references expire.
			bool m_fence_published = false;

			ManagedBinaryCompletionPoint(
			    std::shared_ptr<BinaryCompletionPointAllocator> const& owner,
			    vk::SharedFence const& fence,
			    std::vector<vk::SharedSemaphore>&& consumed_semaphores
			) noexcept :
			    m_owner(owner), m_fence(fence), m_consumed_semaphores(std::move(consumed_semaphores)) {
			}

			ManagedBinaryCompletionPoint(ManagedBinaryCompletionPoint const&) = delete;
			ManagedBinaryCompletionPoint& operator=(ManagedBinaryCompletionPoint const&) = delete;
			ManagedBinaryCompletionPoint(ManagedBinaryCompletionPoint&& other) noexcept :
			    m_owner(std::move(other.m_owner)), m_fence(std::move(other.m_fence)),
			    m_consumed_semaphores(std::move(other.m_consumed_semaphores)),
			    m_submitted(std::exchange(other.m_submitted, false)),
			    m_fence_published(std::exchange(other.m_fence_published, false)) {
			}

			ManagedBinaryCompletionPoint& operator=(ManagedBinaryCompletionPoint&& other) noexcept {
				if (this != &other) {
					/// @brief Retire the previous submission before releasing any of its native objects.
					ManagedBinaryCompletionPoint previous(std::move(*this));
					m_owner = std::move(other.m_owner);
					m_fence = std::move(other.m_fence);
					m_consumed_semaphores = std::move(other.m_consumed_semaphores);
					m_submitted = std::exchange(other.m_submitted, false);
					m_fence_published = std::exchange(other.m_fence_published, false);
				}
				return *this;
			}

			~ManagedBinaryCompletionPoint() noexcept {
				if (!m_owner || !m_fence || !m_submitted) {
					return;
				}
				try {
					(void)m_owner->m_device->waitForFences(
					    *m_fence,
					    true,
					    (std::numeric_limits<std::uint64_t>::max)(),
					    *m_owner->m_dispatcher
					);
					if (!m_fence_published) {
						m_owner->m_device->resetFences(*m_fence, *m_owner->m_dispatcher);
					}
					std::unique_lock<std::mutex> lock(m_owner->m_mutex);
					auto fence_limit =
					    fyuu_rhi::details::WorkingSetRetentionLimit(m_owner->m_fence_retention_demand);
					auto semaphore_limit =
					    fyuu_rhi::details::WorkingSetRetentionLimit(m_owner->m_semaphore_retention_demand);
					/// @brief Consumer completion permits recycling; published fences remain signaled.
					while (m_owner->m_fences.size() > fence_limit) {
						m_owner->m_fences.pop_back();
					}
					while (m_owner->m_semaphores.size() > semaphore_limit) {
						m_owner->m_semaphores.pop_back();
					}
					if (!m_fence_published && m_owner->m_fences.size() < fence_limit) {
						m_owner->m_fences.emplace_back(std::move(m_fence));
					}
					for (auto& semaphore : m_consumed_semaphores) {
						if (m_owner->m_semaphores.size() >= semaphore_limit) {
							break;
						}
						m_owner->m_semaphores.emplace_back(std::move(semaphore));
					}
				} catch (...) {
					/// @brief Device loss or teardown prevents recycling these native objects.
				}
			}
		};

		vk::SharedDevice m_device;
		std::shared_ptr<vk::detail::DispatchLoaderDynamic> m_dispatcher;
		std::deque<vk::SharedFence> m_fences;
		std::deque<vk::SharedSemaphore> m_semaphores;
		std::mutex m_mutex;
		/// @brief Latest graph demand, used only to limit already-retired synchronization objects.
		std::size_t m_fence_retention_demand = 1u;
		std::size_t m_semaphore_retention_demand = 0u;

		ManagedBinaryCompletionPoint AllocateCompletionPoint(std::size_t consumed_semaphore_count) {
			vk::SharedFence fence;
			std::vector<vk::SharedSemaphore> consumed_semaphores;
			consumed_semaphores.reserve(consumed_semaphore_count);
			{
				std::unique_lock<std::mutex> lock(m_mutex);
				if (!m_fences.empty()) {
					fence = std::move(m_fences.front());
					m_fences.pop_front();
				}
				while (!m_semaphores.empty() && consumed_semaphores.size() < consumed_semaphore_count) {
					consumed_semaphores.emplace_back(std::move(m_semaphores.front()));
					m_semaphores.pop_front();
				}
			}
			if (!fence) {
				auto native_fence = m_device->createFence(vk::FenceCreateInfo{}, nullptr, *m_dispatcher);
				fence = vk::SharedFence(native_fence, m_device, {nullptr, *m_dispatcher});
			}
			while (consumed_semaphores.size() < consumed_semaphore_count) {
				auto native_semaphore =
				    m_device->createSemaphore(vk::SemaphoreCreateInfo{}, nullptr, *m_dispatcher);
				vk::SharedSemaphore semaphore(native_semaphore, m_device, {nullptr, *m_dispatcher});
				consumed_semaphores.emplace_back(std::move(semaphore));
			}
			return ManagedBinaryCompletionPoint(
			    shared_from_this(), fence, std::move(consumed_semaphores)
			);
		}
	};

	struct PlatformHandleHash {
		std::size_t operator()(execution::PlatformHandle const& value) const noexcept {
#if defined(__linux__) && !defined(__ANDROID__)
			auto const Combine = [](std::size_t first, std::size_t second) {
				return first ^ (second + 0x9e3779b9u + (first << 6u) + (first >> 2u));
			};
			if (auto const* x11 = std::get_if<execution::X11PlatformHandle>(&value)) {
				return Combine(std::hash<decltype(x11->display)>{}(x11->display),
				               std::hash<decltype(x11->window)>{}(x11->window));
			}
			if (auto const* wayland = std::get_if<execution::WaylandPlatformHandle>(&value)) {
				return Combine(std::hash<decltype(wayland->display)>{}(wayland->display),
				               std::hash<decltype(wayland->surface)>{}(wayland->surface));
			}
			return std::hash<std::uint32_t>{}(std::get<execution::DrmPlatformHandle>(value).crtc_id);
#else
			return std::hash<execution::PlatformHandle>{}(value);
#endif
		}
	};

	/// One native command pool and the buffers recycled from it.
	///
	/// A batch leases a whole pool, so two batches recording concurrently always use different
	/// pools; Vulkan only requires that two buffers from *one* pool not be recorded at the same
	/// time. A pool is free to lease again once its in-flight buffer has been recycled.
	struct CommandPoolContext {
		vk::SharedCommandPool impl;
		/// Buffers this pool has finished with, ready to be handed out again.
		std::deque<vk::CommandBuffer> command_buffers;
		/// @brief Recent family demand, used only after all leased commands retire.
		std::size_t retention_demand = 1u;
	};

	/// One native command pool and the buffers recycled from it.
	///
	/// A batch leases a whole pool, so two batches recording concurrently always use different
	/// pools; Vulkan only requires that two buffers from *one* pool not be recorded at the same
	/// time. A pool is free to lease again once its in-flight buffer has been recycled.
	struct PresentationContext {
		struct BackBufferSynchronization {
			vk::SharedSemaphore acquire_semaphore;
			vk::SharedFence fence;
			std::uint64_t presentation_id;
		};

		struct SwapChain {
			vk::SharedSurfaceKHR surface;
			vk::SharedSwapchainKHR impl;
			std::vector<vk::Image> back_buffers;
			std::vector<BackBufferSynchronization> synchronization;
			std::size_t current_back_buffer_index;
			std::size_t last_back_buffer_index;
			std::uint64_t next_presentation_id;
			std::uint32_t present_family = vk::QueueFamilyIgnored;
			vk::Format format = vk::Format::eUndefined;
			vk::Extent2D extent{0u, 0u};
			std::uint32_t buffer_count = 0u;
			vk::PresentModeKHR present_mode = vk::PresentModeKHR::eFifo;
			bool exclusive = false;
			bool out_of_date = false;
			bool swapchain_maintenance1_supported = false;
			bool fifo_latest_ready_supported = false;
			bool present_id_supported = false;
		};

		/// @brief Bounded map from a platform handle to its swapchain; least recent is evicted.
		fyuu_rhi::LRUCache<execution::PlatformHandle, SwapChain, 32u, PlatformHandleHash> cache;
		std::mutex mutex;
	};

	/** @brief Owns exclusively leased command pools and the mutexes protecting their scheduling state. */
	struct CommandSchedulerContext {
		using TimelineMap = std::unordered_map<QueueIdentifier, TimelineCompletion>;

		vk::SharedPhysicalDevice physical_device;
		vk::SharedDevice device;
		std::shared_ptr<vk::detail::DispatchLoaderDynamic> dispatcher;
		QueueAllocator queue_allocator;
		/// Per queue family, the IDLE pools. A batch takes one out on lease and the command buffer
		/// puts it back when recycled, so membership of this deque is the whole free/leased state.
		/// std::deque because both ends move constantly and the front is the reuse end: an O(1)
		/// pop_front, where a vector would shift the rest on every lease.
		std::unordered_map<std::uint32_t, std::deque<CommandPoolContext>> command_pools;
		std::mutex command_pools_mutex;
		std::variant<std::monostate, std::shared_ptr<BinaryCompletionPointAllocator>, TimelineMap>
		    completion_points;
		std::mutex completion_points_mutex;
		std::unordered_map<std::uint32_t, PresentationContext> presentations;
		std::mutex presentations_mutex;
		bool timeline_semaphore_supported = false;
		bool synchronization2_supported = false;
		bool dynamic_rendering_supported = false;
		/// @brief Actual device enablement; physical-device support alone cannot authorize present fences.
		bool swapchain_maintenance1_enabled = false;
	};

	/** @brief Keeps submitted work alive until its command buffers and presentation fences retire. */
	class CompletionToken {
	public:
		/** @brief Waits for one command buffer before returning its exclusively leased pool. */
		class ManagedCommandBuffer {
		public:
			std::shared_ptr<execution::CommandSchedulerContext> m_owner;
			CommandSchedulerContext* m_context;
			/// @brief The leased pool stays outside its family's idle deque until this buffer retires.
			CommandPoolContext m_pool;
			/// @brief Family whose idle deque receives the retired pool.
			std::uint32_t m_family;
			vk::CommandBuffer m_impl;
			CompletionPoint m_completion;

			ManagedCommandBuffer(
			    std::shared_ptr<execution::CommandSchedulerContext> const& owner,
			    CommandSchedulerContext* context,
			    std::uint32_t family,
			    CommandPoolContext&& pool,
			    vk::CommandBuffer impl
			) noexcept :
			    m_owner(owner), m_context(context), m_pool(std::move(pool)), m_family(family), m_impl(impl) {
			}

			ManagedCommandBuffer(ManagedCommandBuffer const&) = delete;
			ManagedCommandBuffer& operator=(ManagedCommandBuffer const&) = delete;
			ManagedCommandBuffer(ManagedCommandBuffer&& other) noexcept :
			    m_owner(std::move(other.m_owner)), m_context(std::exchange(other.m_context, nullptr)),
			    m_pool(std::move(other.m_pool)), m_family(other.m_family),
			    m_impl(std::exchange(other.m_impl, nullptr)),
			    m_completion(std::move(other.m_completion)) {
			}

			ManagedCommandBuffer& operator=(ManagedCommandBuffer&& other) noexcept {
				if (this != &other) {
					/// @brief Retire the previous buffer while its pool and scheduler are still owned.
					ManagedCommandBuffer previous(std::move(*this));
					m_owner = std::move(other.m_owner);
					m_context = std::exchange(other.m_context, nullptr);
					m_pool = std::move(other.m_pool);
					m_family = other.m_family;
					m_impl = std::exchange(other.m_impl, nullptr);
					m_completion = std::move(other.m_completion);
				}
				return *this;
			}

			~ManagedCommandBuffer() noexcept {
				if (!m_owner || !m_impl) {
					return;
				}
				try {
					/// @brief Destruction must wait even when the caller never polls the token.
					if (auto timeline = std::get_if<TimelineCompletion>(&m_completion)) {
						vk::Semaphore semaphore = *timeline->semaphore;
						std::uint64_t value = timeline->value;
						vk::SemaphoreWaitInfo wait_info(vk::SemaphoreWaitFlags{}, 1u, &semaphore, &value);
						(void)m_context->device->waitSemaphores(
						    wait_info,
						    (std::numeric_limits<std::uint64_t>::max)(),
						    *m_context->dispatcher
						);
					} else if (auto binary = std::get_if<vk::SharedFence>(&m_completion)) {
						(void)m_context->device->waitForFences(
						    **binary,
						    true,
						    (std::numeric_limits<std::uint64_t>::max)(),
						    *m_context->dispatcher
						);
					}
					(void)m_impl.reset(vk::CommandBufferResetFlags{}, *m_context->dispatcher);
					/// @brief Return the buffer to its pool before publishing the pool as idle.
					auto limit = fyuu_rhi::details::WorkingSetRetentionLimit(m_pool.retention_demand);
					std::unique_lock<std::mutex> pools_lock(m_context->command_pools_mutex);
					auto& idle = m_context->command_pools[m_family];
					while (idle.size() > limit) {
						idle.pop_back();
					}
					if (idle.size() < limit) {
						m_pool.command_buffers.emplace_back(m_impl);
						idle.emplace_back(std::move(m_pool));
					}
				} catch (...) {
					/// @brief Device loss prevents recycling this command buffer.
				}
			}
		};

		std::shared_ptr<execution::CommandSchedulerContext> m_owner;
		CommandSchedulerContext* m_context;
		std::vector<vk::SharedRenderPass> m_render_passes;
		std::vector<vk::SharedFramebuffer> m_framebuffers;
		std::vector<vk::SharedSemaphore> m_presentation_semaphores;
		std::vector<vk::SharedFence> m_presentation_fences;
		std::vector<TimelineCompletion> m_timeline_completions;
		std::vector<BinaryCompletionPointAllocator::ManagedBinaryCompletionPoint>
		    m_binary_completions;
		std::vector<ManagedCommandBuffer> m_command_buffers;
		std::vector<QueueWorkToken> m_work_tokens;
		std::exception_ptr m_exception;
		bool m_is_cancelled = false;

		explicit CompletionToken(
		    std::shared_ptr<execution::CommandSchedulerContext> const& owner,
		    CommandSchedulerContext* context
		) noexcept : m_owner(owner), m_context(context) {
		}

		CompletionToken(CompletionToken const&) = delete;
		CompletionToken& operator=(CompletionToken const&) = delete;

		CompletionToken(CompletionToken&& other) noexcept :
		    m_owner(std::move(other.m_owner)), m_context(std::exchange(other.m_context, nullptr)),
		    m_render_passes(std::move(other.m_render_passes)),
		    m_framebuffers(std::move(other.m_framebuffers)),
		    m_presentation_semaphores(std::move(other.m_presentation_semaphores)),
		    m_presentation_fences(std::move(other.m_presentation_fences)),
		    m_timeline_completions(std::move(other.m_timeline_completions)),
		    m_binary_completions(std::move(other.m_binary_completions)),
		    m_command_buffers(std::move(other.m_command_buffers)),
		    m_work_tokens(std::move(other.m_work_tokens)), m_exception(std::move(other.m_exception)),
		    m_is_cancelled(std::exchange(other.m_is_cancelled, false)) {
		}

		~CompletionToken() noexcept {
			if (!m_owner) {
				return;
			}
			try {
				for (auto const& fence : m_presentation_fences) {
					(void)m_context->device->waitForFences(
					    *fence,
					    true,
					    (std::numeric_limits<std::uint64_t>::max)(),
					    *m_context->dispatcher
					);
				}
			} catch (...) {
				/// @brief Polling reports device loss; destruction still releases all retained resources.
			}
		}
	};

	struct Resource {
		std::shared_ptr<vk::detail::DispatchLoaderDynamic> dispatcher;
		ManagedAllocation allocation;
		/// @brief Actual graph-terminal owner; subsequent graphs transfer only when the family changes.
		std::uint32_t owner_family = vk::QueueFamilyIgnored;
		CompletionPoint completion;
		/// @brief Creation default used only by attachment ClearDefault operations.
		TextureClearValue default_clear_value{};
		/** @brief Acceleration structure ownership and build parameters of a buffer backing one. */
		struct AccelerationState {
			vk::SharedAccelerationStructureKHR structure;
			/// @brief Bottom level is built from triangles; top level from packed instances.
			vk::AccelerationStructureTypeKHR type;
			/// @brief Triangle count for a BLAS and instance count for a TLAS.
			std::uint32_t count;
			/// @brief Packed instance buffer a TLAS build must consume.
			vk::Buffer instance_input{};
			/// @brief Scratch bytes and alignment the build of this structure requires.
			vk::DeviceSize scratch_size;
			std::uint32_t scratch_alignment;
		};
		/// @brief Engaged only while this buffer backs an acceleration structure.
		std::optional<AccelerationState> acceleration;
	};

	struct View {
		std::variant<vk::SharedBufferView, vk::SharedImageView> impl;
		vk::Format format;
		vk::ImageSubresourceRange subresource_range;
	};

	struct Sampler {
		vk::SharedSampler impl;
	};

	/** @brief One descriptor page shared by live resource groups of a pipeline space. */
	struct DescriptorPoolPage {
		vk::SharedDevice device;
		std::shared_ptr<vk::detail::DispatchLoaderDynamic> dispatcher;
		vk::SharedDescriptorPool impl;
		std::uint32_t space;
		std::uint32_t capacity;
		std::uint32_t used = 0u;
		/// @brief External synchronization for allocation and freeing in this pool only.
		std::mutex mutex;
	};

	struct Pipeline {
		struct ConstantRange {
			std::uint32_t abi_slot;
			std::uint32_t abi_space;
			std::uint32_t offset;
			std::uint32_t size;
			vk::ShaderStageFlags stages;
		};

		std::shared_ptr<vk::detail::DispatchLoaderDynamic> dispatcher;
		vk::PipelineBindPoint bind_point = vk::PipelineBindPoint::eGraphics;
		std::vector<vk::SharedDescriptorSetLayout> descriptor_set_layouts;
		std::vector<pipeline::BindingMetadata> bindings;
		std::vector<ConstantRange> constant_ranges;
		vk::SharedPipelineLayout layout;
		vk::SharedRenderPass compatible_render_pass;
		std::vector<vk::Format> color_formats;
		vk::Format depth_stencil_format = vk::Format::eUndefined;
		vk::SampleCountFlagBits samples = vk::SampleCountFlagBits::e1;
		/** @brief Mesh or task workgroup dispatch limits; a zero total marks a non-mesh pipeline. */
		struct MeshLimits {
			std::uint32_t total = 0u;
			std::array<std::uint32_t, 3> group_count{};
		};
		/// @brief Mesh workgroup limits; stays zero for vertex pipelines.
		MeshLimits mesh_limits{};
		vk::SharedPipeline impl;
		/** @brief Shader binding table storage and dispatch limits of a ray tracing pipeline. */
		struct RayTracingState {
			std::optional<ManagedAllocation> shader_table;
			vk::StridedDeviceAddressRegionKHR raygen_table{};
			vk::StridedDeviceAddressRegionKHR miss_table{};
			vk::StridedDeviceAddressRegionKHR hit_table{};
			vk::StridedDeviceAddressRegionKHR callable_table{};
			/// @brief TraceRays validation limits queried from ray tracing and compute properties.
			std::uint32_t max_dispatch_invocations = 0u;
			std::array<std::uint32_t, 3> max_dispatch_size{};
		};
		/// @brief Engaged only on ray tracing pipelines.
		std::optional<RayTracingState> ray_tracing;
		/// @brief Weak page references do not retain empty native pools.
		std::vector<std::weak_ptr<DescriptorPoolPage>> descriptor_pages;
	};

	/** @brief Exclusively owns one descriptor set and retains all objects referenced by that set. */
	class PipelineResourceGroup {
	public:
		struct DynamicBuffer {
			std::size_t maximum_offset;
		};

		std::uint32_t m_space;
		std::shared_ptr<DescriptorPoolPage> m_pool;
		vk::DescriptorSet m_set;
		vk::SharedPipelineLayout m_layout;
		std::vector<DynamicBuffer> m_dynamic_buffers;
		/// @brief Image views the descriptor set references; kept alive while the group lives.
		std::vector<vk::SharedImageView> m_image_views;
		/// @brief Samplers the descriptor set references; kept alive while the group lives.
		std::vector<vk::SharedSampler> m_samplers;

		PipelineResourceGroup(
		    std::uint32_t space,
		    std::shared_ptr<DescriptorPoolPage> const& pool,
		    vk::DescriptorSet set,
		    vk::SharedPipelineLayout const& layout,
		    std::vector<DynamicBuffer>&& dynamic_buffers
		) noexcept :
		    m_space(space), m_pool(pool), m_set(set), m_layout(layout),
		    m_dynamic_buffers(std::move(dynamic_buffers)) {
		}
		PipelineResourceGroup(PipelineResourceGroup const&) = delete;
		PipelineResourceGroup& operator=(PipelineResourceGroup const&) = delete;
		PipelineResourceGroup(PipelineResourceGroup&& other) noexcept :
		    m_space(std::exchange(other.m_space, 0u)), m_pool(std::move(other.m_pool)),
		    m_set(std::exchange(other.m_set, nullptr)), m_layout(std::move(other.m_layout)),
		    m_dynamic_buffers(std::move(other.m_dynamic_buffers)),
		    m_image_views(std::move(other.m_image_views)),
		    m_samplers(std::move(other.m_samplers)) {
		}

		PipelineResourceGroup& operator=(PipelineResourceGroup&& other) noexcept {
			if (this != &other) {
				/// @brief Release the previous set before its retained descriptor objects.
				PipelineResourceGroup previous(std::move(*this));
				m_space = std::exchange(other.m_space, 0u);
				m_pool = std::move(other.m_pool);
				m_set = std::exchange(other.m_set, nullptr);
				m_layout = std::move(other.m_layout);
				m_dynamic_buffers = std::move(other.m_dynamic_buffers);
				m_image_views = std::move(other.m_image_views);
				m_samplers = std::move(other.m_samplers);
			}
			return *this;
		}

		~PipelineResourceGroup() noexcept {
			if (!m_pool || !m_set) {
				return;
			}
			try {
				std::unique_lock lock(m_pool->mutex);
				m_pool->device->freeDescriptorSets(*m_pool->impl, m_set, *m_pool->dispatcher);
				--m_pool->used;
			} catch (...) {
			}
		}
	};

} // namespace fyuu_rhi::vulkan
#endif // !defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
