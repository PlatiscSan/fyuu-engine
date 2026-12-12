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

#include <cstdint>

#include <optional>
#endif // !defined(__cpp_lib_modules)
#if defined(_WIN32)
#include <D3D12MemAlloc.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl.h>
#endif // defined(_WIN32)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_data;
#if !defined(__EMSCRIPTEN__)
#if defined(_WIN32)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :execution;
import :lru;
import :cache;
import :log;
import :pipeline;
import :d3d12_descriptor_allocator;
import :d3d12_device_removal_tracker;

namespace fyuu_rhi::d3d12 {

	struct Instance {
		/// @brief Diagnostics; declared first so it outlives every member that reports through it.
		fyuu_rhi::log::LoggerHandle log;
		/// @brief Cache; declared first so it outlives every member that uses it.
		cache::CacheHandle cache;
		Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
	};

	struct PhysicalDevice {
		/// @brief Diagnostics borrowed from the owning instance.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
	};

	struct LogicalDevice {
		/// @brief Diagnostics borrowed from the owning instance; outlives the teardown paths.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		DeviceRemovalTracker rm_tracker;
		Microsoft::WRL::ComPtr<D3D12MA::Allocator> memory_allocator;
		DescriptorAllocator resource_descriptors;
		DescriptorAllocator render_target_descriptors;
		DescriptorAllocator depth_stencil_descriptors;
		DescriptorAllocator sampler_descriptors;
		Microsoft::WRL::ComPtr<ID3D12CommandSignature> multidraw;
		Microsoft::WRL::ComPtr<ID3D12CommandSignature> multidraw_indexed;
		Microsoft::WRL::ComPtr<ID3D12CommandSignature> dispatch_indirect;
		/// @brief Non-shader-visible storage for View descriptors copied into GPU tables.
		DescriptorAllocator resource_descriptor_storage;
		/// @brief Non-shader-visible storage for Sampler descriptors copied into GPU tables.
		DescriptorAllocator sampler_descriptor_storage;
	};

	struct PresentationContext {
		struct BackBuffer {
			Microsoft::WRL::ComPtr<ID3D12Resource> resource;
			std::uint64_t fence_value;
		};

		/** @brief Owns the swapchain and releases exclusive fullscreen before destroying it. */
		class SwapChain {
		public:
			std::vector<BackBuffer> m_back_buffers;
			Microsoft::WRL::ComPtr<IDXGISwapChain3> m_impl;
			bool m_tearing_supported = false;

			SwapChain() = default;
			SwapChain(SwapChain&&) noexcept = default;
			SwapChain& operator=(SwapChain&& other) noexcept {
				m_back_buffers.swap(other.m_back_buffers);
				m_impl.Swap(other.m_impl);
				std::swap(m_tearing_supported, other.m_tearing_supported);
				return *this;
			}

			~SwapChain() {
				BOOL fullscreen = FALSE;
				if (m_impl && SUCCEEDED(m_impl->GetFullscreenState(&fullscreen, nullptr)) && fullscreen) {
					m_impl->SetFullscreenState(FALSE, nullptr);
				}
			}
		};

		/// @brief Bounded map from a window handle to its swapchain; least recent is evicted.
		fyuu_rhi::LRUCache<HWND, SwapChain, 32u, std::hash<HWND>> cache;
		std::mutex mutex;
	};

	struct QueueContext final : std::enable_shared_from_this<QueueContext> {
		using PresentationContext = d3d12::PresentationContext;

		/** @brief Retires submitted work before recycling its native command list. */
		class ManagedCommandList {
		public:
			std::shared_ptr<QueueContext> m_owner;
			Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> m_impl;
			std::vector<ManagedDescriptorRange> m_descriptors;
			std::uint64_t m_fence_value = 0u;
			bool m_is_open = false;
			/// @brief Recent graph demand used only to retain already-retired lists.
			std::size_t m_retention_demand = 1u;

			ManagedCommandList(
				std::shared_ptr<QueueContext> const& owner,
				Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList>&& impl,
				std::uint64_t fence_value,
				bool is_open
			) noexcept
				: m_owner(owner),
				m_impl(std::move(impl)),
				m_fence_value(fence_value),
				m_is_open(is_open) {
			}

			ManagedCommandList(ManagedCommandList const&) = delete;
			ManagedCommandList& operator=(ManagedCommandList const&) = delete;
			ManagedCommandList(ManagedCommandList&& other) noexcept
				: m_owner(std::move(other.m_owner)),
				m_impl(std::move(other.m_impl)),
				m_descriptors(std::move(other.m_descriptors)),
				m_fence_value(std::exchange(other.m_fence_value, 0u)),
				m_is_open(std::exchange(other.m_is_open, false)),
				m_retention_demand(std::exchange(other.m_retention_demand, 0u)) {
			}
			ManagedCommandList& operator=(ManagedCommandList&& other) noexcept;
			~ManagedCommandList() noexcept;
		};

		Microsoft::WRL::ComPtr<ID3D12CommandQueue> impl;
		Microsoft::WRL::ComPtr<ID3D12Fence> fence;
		std::uint64_t next_fence_value = 1u;
		std::unique_ptr<PresentationContext> presentation_context;
		std::deque<Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList>> command_lists;
		std::mutex command_lists_mutex;
		std::mutex submission_mutex;

		/** @brief Reports a detected removal once per native device across all its queues. */
		void ReportRemoval() noexcept;
	};

	struct CompletionToken {
		std::vector<QueueContext::ManagedCommandList> command_lists;
		std::exception_ptr exception;
		bool is_cancelled;
	};

	struct CommandSchedulerContext {
		using Queues = std::unordered_map<
			execution::QueueType,
			std::shared_ptr<QueueContext>
		>;

		Queues queues;
	};

	struct Resource {
		DescriptorAllocator resource_descriptors;
		DescriptorAllocator render_target_descriptors;
		DescriptorAllocator depth_stencil_descriptors;
		Microsoft::WRL::ComPtr<D3D12MA::Allocation> allocation;
		/// @brief Creation default used only by attachment ClearDefault operations.
		TextureClearValue default_clear_value{};
		/// @brief Marks the buffer as a build input: BLAS vertex data or packed TLAS instances.
		bool acceleration_input = false;
		/// @brief Marks the buffer as acceleration structure scratch storage.
		bool acceleration_scratch = false;
		/** @brief Acceleration structure level and build parameters of a buffer backing one. */
		struct AccelerationState {
			/// @brief Bottom level is built from triangles; top level from packed instances.
			D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE type;
			/// @brief Triangle count for a BLAS and instance count for a TLAS.
			std::uint32_t count;
			/// @brief Scratch bytes the build of this structure requires.
			std::uint64_t scratch_size;
			/// @brief Packed instance buffer address a TLAS build must consume.
			D3D12_GPU_VIRTUAL_ADDRESS instance_input;
		};
		/// @brief Engaged only while this buffer backs an acceleration structure.
		std::optional<AccelerationState> acceleration;
	};

	struct View {
		enum class Type : std::uint8_t {
			ShaderResource,
			UnorderedAccess,
			RenderTarget,
			DepthStencil
		};
		std::array<ManagedDescriptorHandle, 4> descriptors;
		std::uint32_t base_mip_level = 0u;
		std::uint32_t mip_level_count = 1u;
		std::uint32_t base_array_layer = 0u;
		std::uint32_t array_layer_count = 1u;
		DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;
	};

	struct Sampler {
		ManagedDescriptorHandle descriptor;
	};

	struct Pipeline {
		struct ConstantRange {
			std::uint32_t abi_slot;
			std::uint32_t abi_space;
			std::uint32_t root_parameter;
			std::uint32_t size;
		};

		DescriptorAllocator resource_descriptors;
		DescriptorAllocator sampler_descriptors;
		Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
		Microsoft::WRL::ComPtr<ID3D12PipelineState> impl;
		std::vector<pipeline::BindingMetadata> bindings;
		std::vector<ConstantRange> constant_ranges;
		D3D_PRIMITIVE_TOPOLOGY primitive_topology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
		bool compute = false;
		/// @brief Marks a mesh pipeline, which dispatches mesh groups instead of vertices.
		bool mesh = false;
		/** @brief Ray tracing state object and shader binding table of a ray tracing pipeline. */
		struct RayTracingState {
			Microsoft::WRL::ComPtr<ID3D12StateObject> pipeline;
			/// @brief Shader binding table storage consumed by DispatchRays.
			Microsoft::WRL::ComPtr<ID3D12Resource> shader_table;
			/// @brief Shader table regions; Width, Height, and Depth are set per dispatch.
			D3D12_DISPATCH_RAYS_DESC tables{};
		};
		/// @brief Engaged only on ray tracing pipelines.
		std::optional<RayTracingState> ray_tracing;
	};

	struct PipelineResourceGroup {
		struct Table {
			std::uint32_t root_parameter = 0u;
			ManagedDescriptorRange descriptors;
		};
		struct DynamicBuffer {
			std::size_t table;
			std::size_t descriptor;
			Microsoft::WRL::ComPtr<ID3D12Resource> resource;
			std::size_t base_offset;
			std::size_t size;
			std::size_t capacity;
			bool uniform;
			/// @brief Marks a storage buffer binding the shader writes.
			bool writable = false;
		};

		std::uint32_t space = 0u;
		Microsoft::WRL::ComPtr<ID3D12RootSignature> root_signature;
		ManagedDescriptorHeap resource_heap;
		ManagedDescriptorHeap sampler_heap;
		DescriptorAllocator resource_descriptors;
		std::vector<Table> tables;
		std::vector<DynamicBuffer> dynamic_buffers;
	};

	void QueueContext::ReportRemoval() noexcept {
		Microsoft::WRL::ComPtr<ID3D12Device> device;
		if (SUCCEEDED(impl->GetDevice(IID_PPV_ARGS(&device)))) {
			d3d12::ReportDeviceRemoval(device.Get());
		}
	}

} // namespace fyuu_rhi::d3d12::data
#endif // defined(_WIN32)
#endif // !defined(__EMSCRIPTEN__)
