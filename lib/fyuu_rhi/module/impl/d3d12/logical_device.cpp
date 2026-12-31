module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

#include <vector>

#include <climits>
#include <cstdint>

#include <array>

#include <atomic>
#include <mutex>

#include <optional>
#include <variant>

#include <string_view>

#include <filesystem>

#include <source_location>

#include <span>

#include <coroutine>

#include <bit>

#include <format>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <directx/d3d12.h>
#if !defined(NDEBUG)
#include <directx/d3d12sdklayers.h>
#endif // !defined(NDEBUG)
#include <dxgi1_6.h>
#include <D3D12MemAlloc.h>
#define USING_DIRECTX_HEADERS
#include <DescriptorHeap.h>
#undef USING_DIRECTX_HEADERS
#include <wrl.h>
#include <boost/lockfree/queue.hpp>
#include <boost/scope/scope_fail.hpp>
#include <tbb/task_arena.h>
#include <winrt/base.h>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :execution;
import :d3d12_utility;
import :cache_disk;
import :cache_lru;
import :instance_dispatching;
import :d3d12_instance;
import :d3d12_logical_device;

namespace {
	/** @brief Preserve the continuation if event registration or thread pool setup fails. */
	struct Notification {
		fyuu_rhi::d3d12::ICommandQueue::Awaitable point;
		std::coroutine_handle<> continuation;
		mutable winrt::handle event;

		void operator()() const noexcept {
			if (event ? WaitForSingleObject(event.get(), 0) == WAIT_TIMEOUT :
			            !point.await_ready()) {
				tbb::this_task_arena::enqueue(Notification{point, continuation, std::move(event)});
				return;
			}
			continuation.resume();
		}
	};

	winrt::fire_and_forget Notify(Notification&& notification) {
		auto pending = std::move(notification);
		try {
			if (co_await winrt::resume_on_signal(pending.event.get())) {
				pending.continuation.resume();
				co_return;
			}
		} catch (...) {
			/// @brief Keep the registered event alive until the fence signals it.
		}
		tbb::this_task_arena::enqueue(std::move(pending));
	}

	/** @brief Holds the fence and submission value for one command queue. */
	class Queue final : public Microsoft::WRL::RuntimeClass<
	                        Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
	                        fyuu_rhi::d3d12::ICommandQueue> {
	private:
		Microsoft::WRL::ComPtr<ID3D12CommandQueue> m_queue;
		Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;
		/// @brief Last queued fence value. UINT64_MAX marks an in-flight Signal call.
		std::atomic_uint64_t m_signaled{};

	public:
		Queue(
		    Microsoft::WRL::ComPtr<ID3D12CommandQueue>&& queue,
		    Microsoft::WRL::ComPtr<ID3D12Fence>&& fence
		) noexcept : m_queue(std::move(queue)), m_fence(std::move(fence)) {
		}

		ID3D12CommandQueue* STDMETHODCALLTYPE GetNative() noexcept override {
			return m_queue.Get();
		}

		Submission STDMETHODCALLTYPE Submit(std::span<ID3D12CommandList* const> lists) override {
			if (lists.size() > UINT_MAX) {
				throw std::length_error("Too many D3D12 command lists");
			}
			auto sequence = m_signaled.load(std::memory_order_relaxed);
			do {
				while (sequence == UINT64_MAX) {
					YieldProcessor();
					sequence = m_signaled.load(std::memory_order_relaxed);
				}
				if (sequence == UINT64_MAX - 1) {
					throw std::overflow_error("D3D12 fence timeline exhausted");
				}
			} while (
			    !m_signaled.compare_exchange_weak(sequence, UINT64_MAX, std::memory_order_acquire)
			);
			if (!lists.empty()) {
				m_queue->ExecuteCommandLists(static_cast<UINT>(lists.size()), lists.data());
			}
			auto const status = m_queue->Signal(m_fence.Get(), sequence + 1);
			if (SUCCEEDED(status)) {
				++sequence;
			}
			m_signaled.store(sequence, std::memory_order_release);
			if (FAILED(status)) {
				throw fyuu_rhi::d3d12::FromCOMError(status);
			}
			return {m_fence, sequence};
		}
	};

	[[nodiscard]] Microsoft::WRL::ComPtr<fyuu_rhi::d3d12::ICommandQueue> CreateNativeQueue(
	    ID3D12Device* device,
	    D3D12_COMMAND_LIST_TYPE type,
	    fyuu_rhi::d3d12::ISinkSystem* sink_system,
	    HANDLE removal_event = nullptr
	) {
		auto Check = [&](HRESULT result,
		                 std::source_location const& location = std::source_location::current()) {
			if (FAILED(result)) {
				auto error = fyuu_rhi::d3d12::FromCOMError(result);
				sink_system->WriteLog(device, fyuu_rhi::log::Level::Error, error.what(), location);
				throw error;
			}
		};
		D3D12_COMMAND_QUEUE_DESC const desc{.Type = type};
		Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
		Check(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)));
		Microsoft::WRL::ComPtr<ID3D12Fence> fence;
		Check(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));
		if (removal_event) {
			/// @brief Normal timeline signals stop at UINT64_MAX - 1.
			Check(fence->SetEventOnCompletion(UINT64_MAX, removal_event));
		}
		auto result = Microsoft::WRL::Make<Queue>(std::move(queue), std::move(fence));
		if (!result) {
			throw std::bad_alloc{};
		}
		return result;
	}

	/** @brief Keeps callback state stable while logical-device handles move or share ownership. */
	class DeviceContext final : public Microsoft::WRL::RuntimeClass<
	                                Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
	                                fyuu_rhi::d3d12::ID3D12DeviceContext> {
		/// @brief Descriptor capacities in D3D12_DESCRIPTOR_HEAP_TYPE order.
		static constexpr std::array<UINT, D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES>
		    s_heap_capacities{65'536u, 2'048u, 256u, 64u};

		/// @brief Native heap type for each DescriptorType.
		static constexpr std::array s_heap_types{
		    D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
		    D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
		    D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
		    D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER,
		    D3D12_DESCRIPTOR_HEAP_TYPE_RTV,
		    D3D12_DESCRIPTOR_HEAP_TYPE_DSV
		};

		/** @brief Owns host heaps and recycles individual CPU handles. */
		struct DescriptorPool {
			std::mutex mutex;
			std::vector<DirectX::DescriptorHeap> heaps;
			std::vector<D3D12_CPU_DESCRIPTOR_HANDLE> free;
			std::size_t next = 0;
		};

		/** @brief D3D12MA suballocates the fixed shader-visible heap in descriptor units. */
		struct TablePool {
			std::mutex mutex;
			std::optional<DirectX::DescriptorHeap> heap;
			Microsoft::WRL::ComPtr<D3D12MA::VirtualBlock> slots;
		};

		/** @brief Synchronizes access to the logical device's upper pools. */
		struct UpperPoolCache {
			/// @brief Protects @ref pools during lookup and insertion.
			std::mutex mutex;
			/// @brief Pools matching the requested heap type, flags, and block size.
			std::vector<Microsoft::WRL::ComPtr<D3D12MA::Pool>> pools;
		};

		/** @brief Each queued pointer owns one COM reference. Boost requires trivial entries. */
		class CommandListPool {
			boost::lockfree::queue<ID3D12GraphicsCommandList*> m_lists{0};

		public:
			/** @brief Transfers one COM reference to the queue on successful insertion. */
			void Push(ID3D12GraphicsCommandList* list) {
				if (!m_lists.push(list)) {
					throw std::bad_alloc{};
				}
			}

			/** @brief Only closed lists whose execution has finished enter the pool. */
			[[nodiscard]] ID3D12GraphicsCommandList* TryPop(fyuu_rhi::d3d12::ID3D12DeviceContext*) {
				ID3D12GraphicsCommandList* list = nullptr;
				return m_lists.pop(list) ? list : nullptr;
			}

			~CommandListPool() noexcept {
				ID3D12GraphicsCommandList* list = nullptr;
				while (m_lists.pop(list)) {
					list->Release();
				}
			}
		};

		[[nodiscard]] static ID3D12GraphicsCommandList* CreateList(
		    fyuu_rhi::d3d12::ID3D12DeviceContext* context,
		    D3D12_COMMAND_LIST_TYPE type
		) {

			Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
			if (HRESULT const hr =
			        context->GetDevice()->CreateCommandAllocator(type, IID_PPV_ARGS(&allocator));
			    FAILED(hr)) {
				context->LogAndThrow(hr, "CreateCommandAllocator");
			}
			ID3D12GraphicsCommandList* commands = nullptr;
			if (HRESULT const hr = context->GetDevice()->CreateCommandList(
			        0,
			        type,
			        allocator.Get(),
			        nullptr,
			        IID_PPV_ARGS(&commands)
			    );
			    FAILED(hr)) {
				context->LogAndThrow(hr, "CreateCommandList");
			}
			boost::scope::scope_fail rollback([commands]() noexcept {
				commands->Release();
			});
			if (HRESULT const hr = commands->SetPrivateDataInterface(
			        __uuidof(ID3D12CommandAllocator),
			        allocator.Get()
			    );
			    FAILED(hr)) {
				context->LogAndThrow(hr, "SetPrivateDataInterface");
			}
			return commands;
		}

		static void ResetList(
		    fyuu_rhi::d3d12::ID3D12DeviceContext* context,
		    ID3D12GraphicsCommandList* commands
		) {

			Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator;
			UINT bytes = sizeof(ID3D12CommandAllocator*);
			if (HRESULT const hr = commands->GetPrivateData(
			        __uuidof(ID3D12CommandAllocator),
			        &bytes,
			        allocator.GetAddressOf()
			    );
			    FAILED(hr)) {
				context->LogAndThrow(hr, "GetPrivateData");
			}
			if (HRESULT const hr = allocator->Reset(); FAILED(hr)) {
				context->LogAndThrow(hr, "ID3D12CommandAllocator::Reset");
			}
			if (HRESULT const hr = commands->Reset(allocator.Get(), nullptr); FAILED(hr)) {
				context->LogAndThrow(hr, "ID3D12GraphicsCommandList::Reset");
			}
		}

		/** @brief Each back buffer retains the resources used by its last copy. */
		struct CachedSwapChain {
			struct Frame {
				Microsoft::WRL::ComPtr<ID3D12Resource> buffer;
				Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commands;
				Microsoft::WRL::ComPtr<D3D12MA::Allocation> source;
				std::optional<fyuu_rhi::d3d12::ICommandQueue::Awaitable> completion;
			};

			Microsoft::WRL::ComPtr<IDXGISwapChain3> chain;
			std::vector<Frame> frames{};

			/** @brief Keep every back buffer alive until its last submission completes. */
			[[nodiscard]] bool CanEvict() const noexcept {
				for (auto const& frame : frames) {
					if (frame.completion && !frame.completion->await_ready()) {
						return false;
					}
				}
				return true;
			}

			using Awaitable = fyuu_rhi::d3d12::ICommandQueue::Awaitable;

			/** @brief Returns a writable back buffer index or the submission preventing reuse. */
			[[nodiscard]] std::variant<UINT, Awaitable> Configure(
			    fyuu_rhi::d3d12::ID3D12DeviceContext*,
			    D3D12_RESOURCE_DESC const& texture,
			    fyuu_rhi::execution::Present const& command,
			    std::optional<Awaitable> const& completed
			) {
				/// @brief A concurrent presentation may have replaced the fence during suspension.
				if (completed) {
					for (auto& frame : frames) {
						if (frame.completion == completed) {
							frame.completion = std::nullopt;
							break;
						}
					}
				}

				fyuu_rhi::d3d12::Instance factory;
				UINT bytes = sizeof(IDXGIFactory2*);
				fyuu_rhi::d3d12::ThrowIfFailed(
				    chain->GetPrivateData(__uuidof(IDXGIFactory2), &bytes, factory.GetAddressOf())
				);
				DXGI_SWAP_CHAIN_DESC1 current{};
				if (HRESULT const hr = chain->GetDesc1(&current); FAILED(hr)) {
					fyuu_rhi::d3d12::InstanceLogAndThrow(factory.Get(), hr, "GetDesc1");
				}
				BOOL fullscreen = FALSE;
				if (HRESULT const hr = chain->GetFullscreenState(&fullscreen, nullptr);
				    FAILED(hr)) {
					fyuu_rhi::d3d12::InstanceLogAndThrow(factory.Get(), hr, "GetFullscreenState");
				}
				bool const exclusive =
				    command.mode == fyuu_rhi::execution::PresentationMode::FullScreen;
				bool const change = (fullscreen != FALSE) != exclusive;
				std::optional<DXGI_MODE_DESC> target;
				if (auto const& size = command.fullscreen_resolution) {
					Microsoft::WRL::ComPtr<IDXGIOutput> output;
					if (HRESULT const hr = chain->GetContainingOutput(&output); FAILED(hr)) {
						fyuu_rhi::d3d12::InstanceLogAndThrow(
						    factory.Get(),
						    hr,
						    "GetContainingOutput"
						);
					}
					DXGI_OUTPUT_DESC display{};
					if (HRESULT const hr = output->GetDesc(&display); FAILED(hr)) {
						fyuu_rhi::d3d12::InstanceLogAndThrow(factory.Get(), hr, "GetDesc");
					}
					auto const& rect = display.DesktopCoordinates;
					if (change || UINT(rect.right - rect.left) != size->width ||
					    UINT(rect.bottom - rect.top) != size->height) {
						DXGI_MODE_DESC const desired{
						    .Width = size->width,
						    .Height = size->height,
						    .Format = texture.Format
						};
						if (HRESULT const hr = output->FindClosestMatchingMode(
						        &desired,
						        &target.emplace(),
						        nullptr
						    );
						    FAILED(hr)) {
							fyuu_rhi::d3d12::InstanceLogAndThrow(
							    factory.Get(),
							    hr,
							    "FindClosestMatchingMode"
							);
						}
						if (target->Width != size->width || target->Height != size->height) {
							constexpr auto message = "Unsupported DXGI fullscreen resolution";
							fyuu_rhi::d3d12::InstanceWriteLog(
							    factory.Get(),
							    fyuu_rhi::log::Level::Error,
							    message
							);
							throw std::invalid_argument(message);
						}
					}
				}
				bool const resize = change || target || current.Width != texture.Width ||
				    current.Height != texture.Height || current.Format != texture.Format ||
				    current.BufferCount != command.buffer_count;
				if (resize) {
					for (auto const& frame : frames) {
						if (frame.completion) {
							return *frame.completion;
						}
					}
					frames.clear();
					if (change) {
						if (HRESULT const hr = chain->SetFullscreenState(exclusive, nullptr);
						    FAILED(hr)) {
							fyuu_rhi::d3d12::InstanceLogAndThrow(
							    factory.Get(),
							    hr,
							    "SetFullscreenState"
							);
						}
						if (HRESULT const hr = chain->GetFullscreenState(&fullscreen, nullptr);
						    FAILED(hr)) {
							fyuu_rhi::d3d12::InstanceLogAndThrow(
							    factory.Get(),
							    hr,
							    "GetFullscreenState"
							);
						}
						if ((fullscreen != FALSE) != exclusive) {
							constexpr auto message = "DXGI fullscreen transition did not complete";
							fyuu_rhi::d3d12::InstanceWriteLog(
							    factory.Get(),
							    fyuu_rhi::log::Level::Error,
							    message
							);
							throw std::runtime_error(message);
						}
					}
					if (target) {
						if (HRESULT const hr = chain->ResizeTarget(&*target); FAILED(hr)) {
							fyuu_rhi::d3d12::InstanceLogAndThrow(factory.Get(), hr, "ResizeTarget");
						}
					}
					if (HRESULT const hr = chain->ResizeBuffers(
					        command.buffer_count,
					        static_cast<UINT>(texture.Width),
					        texture.Height,
					        texture.Format,
					        current.Flags
					    );
					    FAILED(hr)) {
						fyuu_rhi::d3d12::InstanceLogAndThrow(factory.Get(), hr, "ResizeBuffers");
					}
				}

				frames.resize(command.buffer_count);
				auto const index = chain->GetCurrentBackBufferIndex();
				if (auto const& completion = frames.at(index).completion) {
					return *completion;
				}
				return index;
			}

			~CachedSwapChain() noexcept {
				BOOL fullscreen = FALSE;
				if (chain && SUCCEEDED(chain->GetFullscreenState(&fullscreen, nullptr)) &&
				    fullscreen) {
					chain->SetFullscreenState(FALSE, nullptr);
				}
			}
		};

		Microsoft::WRL::ComPtr<ID3D12Device> m_device;
		std::uint64_t const m_device_id;
		Microsoft::WRL::ComPtr<D3D12MA::Allocator> m_allocator;
		Microsoft::WRL::ComPtr<fyuu_rhi::d3d12::ISinkSystem> m_sink_system;
		winrt::handle m_event;
		fyuu_rhi::cache::DiskCache m_disk_cache;
		std::array<DescriptorPool, D3D12_DESCRIPTOR_HEAP_TYPE_NUM_TYPES> m_host_descriptor_pools;
		/// @brief One bindable heap each for resource and sampler descriptors.
		std::array<TablePool, 2> m_device_descriptor_pools;
		UpperPoolCache m_upper_pool_cache;
		std::array<CommandListPool, 3> m_command_list_pools;
		/// @brief Each entry owns one COM reference. Boost requires trivial elements.
		using CommandQueuePool = boost::lockfree::queue<fyuu_rhi::d3d12::ICommandQueue*>;
		Microsoft::WRL::ComPtr<fyuu_rhi::d3d12::ICommandQueue> m_present_queue;
		fyuu_rhi::cache::LRUCache<HWND, CachedSwapChain, 32u> m_swap_chains;
		std::array<CommandQueuePool, 3> m_command_queue_pools{
		    CommandQueuePool{0},
		    CommandQueuePool{0},
		    CommandQueuePool{0}
		};

	public:
		HANDLE wait;
#if !defined(NDEBUG)
		std::optional<DWORD> cookie;
#endif // !defined(NDEBUG)

		void STDMETHODCALLTYPE WriteLog(
		    HRESULT result,
		    std::source_location const& location = std::source_location::current()
		) noexcept override {
			m_sink_system->WriteLog(m_device.Get(), result, location);
		}

		void STDMETHODCALLTYPE WriteLog(
		    fyuu_rhi::log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) noexcept override {
			m_sink_system->WriteLog(m_device.Get(), level, message, location);
		}

		[[noreturn]] void STDMETHODCALLTYPE LogAndThrow(
		    HRESULT result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) override {
			auto error = fyuu_rhi::d3d12::FromCOMError(result);
			WriteLog(
			    fyuu_rhi::log::Level::Error,
			    std::format("{}: {}", operation, error.what()),
			    location
			);
			throw error;
		}

#if !defined(NDEBUG)
		static void CALLBACK OnMessage(
		    D3D12_MESSAGE_CATEGORY,
		    D3D12_MESSAGE_SEVERITY severity,
		    D3D12_MESSAGE_ID id,
		    LPCSTR description,
		    void* user_data
		) noexcept {
			using fyuu_rhi::log::Level;
			auto* context = static_cast<fyuu_rhi::d3d12::ID3D12DeviceContext*>(user_data);
			auto level = Level::Debug;
			switch (severity) {
				case D3D12_MESSAGE_SEVERITY_CORRUPTION:
				case D3D12_MESSAGE_SEVERITY_ERROR:
					level = Level::Error;
					break;
				case D3D12_MESSAGE_SEVERITY_WARNING:
					level = Level::Warning;
					break;
				case D3D12_MESSAGE_SEVERITY_INFO:
					level = Level::Info;
					break;
				default:
					break;
			}
			try {
				/// @brief Avoid reentering the D3D12 device from its debug message callback.
				context->WriteLog(
				    level,
				    std::format("D3D12 [{}] {}", static_cast<UINT>(id), description)
				);
			} catch (...) {
				context->WriteLog(level, description);
			}
		}
#endif // !defined(NDEBUG)

		static void CALLBACK OnRemoval(void* data, BOOLEAN) noexcept {
			auto* context = static_cast<DeviceContext*>(data);
			auto const reason = context->m_device->GetDeviceRemovedReason();
			if (FAILED(reason)) {
				context->WriteLog(reason);
			}
		}

	private:
		static std::size_t PoolIndex(D3D12_COMMAND_LIST_TYPE type) {
			switch (type) {
				case D3D12_COMMAND_LIST_TYPE_DIRECT:
					return 0;
				case D3D12_COMMAND_LIST_TYPE_COMPUTE:
					return 1;
				case D3D12_COMMAND_LIST_TYPE_COPY:
					return 2;
				default:
					throw std::invalid_argument("Unsupported D3D12 command list type");
			}
		}

		void STDMETHODCALLTYPE
		RecycleCommandQueue(fyuu_rhi::d3d12::ICommandQueue* queue) noexcept override {
			auto& pool = m_command_queue_pools[PoolIndex(queue->GetNative()->GetDesc().Type)];
			try {
				if (pool.push(queue)) {
					return;
				}
			} catch (std::bad_alloc const&) {
				/// @brief Releasing the queue is safe when a pool node cannot be allocated.
			}
			queue->Release();
		}

		void STDMETHODCALLTYPE
		RecycleCommandList(ID3D12GraphicsCommandList* list) noexcept override {
			try {
				m_command_list_pools[PoolIndex(list->GetType())].Push(list);
			} catch (...) {
				list->Release();
			}
		}

		/** @brief Returns the slot to its original device and heap type on the last release. */
		class DescriptorObject : public Microsoft::WRL::RuntimeClass<
		                             Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>,
		                             fyuu_rhi::d3d12::ID3D12Descriptor> {
			/// @brief Keeps the owning context alive until the descriptor is recycled.
			Microsoft::WRL::ComPtr<DeviceContext> m_owner;
			D3D12_CPU_DESCRIPTOR_HANDLE m_host;
			D3D12MA::VirtualAllocation m_table;
			fyuu_rhi::d3d12::DescriptorType m_type;

		public:
			DescriptorObject(
			    DeviceContext* owner,
			    D3D12_CPU_DESCRIPTOR_HANDLE host,
			    fyuu_rhi::d3d12::DescriptorType type,
			    D3D12MA::VirtualAllocation table
			) noexcept : m_owner(owner), m_host(host), m_table(table), m_type(type) {
			}

			~DescriptorObject() noexcept override {
				auto const heap_type = s_heap_types[static_cast<UINT>(m_type)];
				if (m_table.AllocHandle) {
					auto& pool = m_owner->m_device_descriptor_pools[heap_type];
					std::lock_guard lock(pool.mutex);
					pool.slots->FreeAllocation(m_table);
					return;
				}
				auto& pool = m_owner->m_host_descriptor_pools[heap_type];
				std::lock_guard lock(pool.mutex);
				pool.free.push_back(m_host);
			}

			bool STDMETHODCALLTYPE
			BelongsTo(fyuu_rhi::d3d12::ID3D12DeviceContext const* device) const noexcept override {
				return m_owner.Get() == device;
			}

			ID3D12Descriptor* STDMETHODCALLTYPE
			Find(fyuu_rhi::d3d12::DescriptorType type) noexcept override {
				return type == m_type ? this : nullptr;
			}

			D3D12_CPU_DESCRIPTOR_HANDLE STDMETHODCALLTYPE GetHostHandle() noexcept override {
				return m_host;
			}

			UINT STDMETHODCALLTYPE GetHandleIncrement() const noexcept override {
				auto const heap_type = s_heap_types[static_cast<UINT>(m_type)];
				return m_table.AllocHandle ?
				    m_owner->m_device_descriptor_pools[heap_type].heap->Increment() : 0u;
			}

			D3D12_GPU_DESCRIPTOR_HANDLE STDMETHODCALLTYPE GetDeviceHandle() noexcept override {
				if (!m_table.AllocHandle) {
					return {};
				}
				/// @brief A shader-visible pool keeps one fixed heap with identical CPU and GPU strides.
				auto const heap_type = s_heap_types[static_cast<UINT>(m_type)];
				auto const& heap = *m_owner->m_device_descriptor_pools[heap_type].heap;
				auto const offset = m_host.ptr - heap.GetFirstCpuHandle().ptr;
				return {heap.GetFirstGpuHandle().ptr + offset};
			}

			ID3D12DescriptorHeap* STDMETHODCALLTYPE GetDeviceHeap() noexcept override {
				auto const heap_type = s_heap_types[static_cast<UINT>(m_type)];
				return m_table.AllocHandle ?
				    m_owner->m_device_descriptor_pools[heap_type].heap->Heap() :
				    nullptr;
			}
		};

		/// @brief Only non-terminal descriptors store a link.
		class LinkedDescriptorObject final : public DescriptorObject {
			fyuu_rhi::d3d12::Descriptor m_next;

		public:
			LinkedDescriptorObject(
			    DeviceContext* owner,
			    D3D12_CPU_DESCRIPTOR_HANDLE host,
			    fyuu_rhi::d3d12::DescriptorType type,
			    fyuu_rhi::d3d12::Descriptor&& next
			) noexcept : DescriptorObject(owner, host, type, {}), m_next(std::move(next)) {
			}

			ID3D12Descriptor* STDMETHODCALLTYPE
			Find(fyuu_rhi::d3d12::DescriptorType type) noexcept override {
				if (auto* slot = DescriptorObject::Find(type)) {
					return slot;
				}
				return m_next->Find(type);
			}
		};

		/** @brief Checks the native allocation before DirectXTK takes a reference to the heap. */
		DirectX::DescriptorHeap CreateDescriptorHeap(
		    D3D12_DESCRIPTOR_HEAP_TYPE type,
		    D3D12_DESCRIPTOR_HEAP_FLAGS flags
		) {
			D3D12_DESCRIPTOR_HEAP_DESC const desc{
			    .Type = type,
			    .NumDescriptors = s_heap_capacities[type],
			    .Flags = flags
			};
			Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap;
			if (HRESULT const hr = m_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap));
			    FAILED(hr)) {
				LogAndThrow(hr, "CreateDescriptorHeap");
			}
			return DirectX::DescriptorHeap{heap.Get()};
		}

	private:
		[[nodiscard]] Microsoft::WRL::ComPtr<IDXGISwapChain3> CreateSwapChain(
		    HWND window,
		    D3D12_RESOURCE_DESC const& texture,
		    UINT buffer_count
		) {

			Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
			UINT bytes = sizeof(IDXGIAdapter1*);
			if (HRESULT const hr = m_device->GetPrivateData(
			        __uuidof(IDXGIAdapter1),
			        &bytes,
			        adapter.GetAddressOf()
			    );
			    FAILED(hr)) {
				LogAndThrow(hr, "GetPrivateData");
			}
			fyuu_rhi::d3d12::Instance factory;
			bytes = sizeof(IDXGIFactory2*);
			fyuu_rhi::d3d12::ThrowIfFailed(
			    adapter->GetPrivateData(__uuidof(IDXGIFactory2), &bytes, factory.GetAddressOf())
			);
			DXGI_SWAP_CHAIN_DESC1 const desc{
			    .Width = static_cast<UINT>(texture.Width),
			    .Height = texture.Height,
			    .Format = texture.Format,
			    .SampleDesc = {1, 0},
			    .BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
			    .BufferCount = buffer_count,
			    .Scaling = DXGI_SCALING_STRETCH,
			    .SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD,
			    .AlphaMode = DXGI_ALPHA_MODE_IGNORE,
			    .Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH
			};
			Microsoft::WRL::ComPtr<IDXGISwapChain1> base;
			if (HRESULT const hr = factory->CreateSwapChainForHwnd(
			        m_present_queue->GetNative(),
			        window,
			        &desc,
			        nullptr,
			        nullptr,
			        &base
			    );
			    FAILED(hr)) {
				fyuu_rhi::d3d12::InstanceLogAndThrow(
				    factory.Get(),
				    hr,
				    "CreateSwapChainForHwnd"
				);
			}
			if (HRESULT const hr =
			        base->SetPrivateDataInterface(__uuidof(IDXGIFactory2), factory.Get());
			    FAILED(hr)) {
				fyuu_rhi::d3d12::InstanceLogAndThrow(
				    factory.Get(),
				    hr,
				    "SetPrivateDataInterface"
				);
			}
			if (HRESULT const hr = factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER);
			    FAILED(hr)) {
				fyuu_rhi::d3d12::InstanceLogAndThrow(
				    factory.Get(),
				    hr,
				    "MakeWindowAssociation"
				);
			}
			Microsoft::WRL::ComPtr<IDXGISwapChain3> chain;
			if (HRESULT const hr = base.As(&chain); FAILED(hr)) {
				fyuu_rhi::d3d12::InstanceLogAndThrow(
				    factory.Get(),
				    hr,
				    "QueryInterface(IDXGISwapChain3)"
				);
			}
			return chain;
		}

		[[nodiscard]] fyuu_rhi::d3d12::ICommandQueue* STDMETHODCALLTYPE
		GetPresentQueue() noexcept override {
			return m_present_queue.Get();
		}

		[[nodiscard]] Presentation STDMETHODCALLTYPE Present(
		    HWND window,
		    D3D12MA::Allocation* source,
		    fyuu_rhi::execution::Present const& command
		) override {

			using fyuu_rhi::execution::PresentationMode;
			char const* invalid = nullptr;
			if (!window || !IsWindow(window)) {
				invalid = "Invalid D3D12 presentation window";
			} else if (
			    !source || !source->GetResource() || command.buffer_count < 2 ||
			    command.buffer_count > DXGI_MAX_SWAP_CHAIN_BUFFERS
			) {
				invalid = "Invalid DXGI presentation source or buffer count";
			} else if (
			    command.fullscreen_resolution &&
			    (command.mode != PresentationMode::FullScreen ||
				 !command.fullscreen_resolution->width || !command.fullscreen_resolution->height)
			) {
				invalid = "Invalid DXGI fullscreen resolution";
			}
			auto texture = invalid ? D3D12_RESOURCE_DESC{} : source->GetResource()->GetDesc();
			if (!invalid) {
				if (texture.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
				    texture.DepthOrArraySize != 1 || texture.MipLevels != 1 ||
				    texture.SampleDesc.Count != 1 || texture.SampleDesc.Quality != 0) {
					constexpr auto message =
					    "Presentation requires a single-sampled 2D texture with one mip";
					WriteLog(fyuu_rhi::log::Level::Error, message);
					throw std::invalid_argument(message);
				}
				auto& format = texture.Format;
				switch (format) {
					case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
						format = DXGI_FORMAT_R8G8B8A8_UNORM;
						break;
					case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
						format = DXGI_FORMAT_B8G8R8A8_UNORM;
						break;
					case DXGI_FORMAT_R8G8B8A8_UNORM:
					case DXGI_FORMAT_B8G8R8A8_UNORM:
					case DXGI_FORMAT_R10G10B10A2_UNORM:
					case DXGI_FORMAT_R16G16B16A16_FLOAT:
						break;
					default:
						invalid = "Unsupported DXGI flip model format";
				}
			}
			if (invalid) {
				Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
				UINT bytes = sizeof(IDXGIAdapter1*);
				fyuu_rhi::d3d12::ThrowIfFailed(m_device->GetPrivateData(
				    __uuidof(IDXGIAdapter1),
				    &bytes,
				    adapter.GetAddressOf()
				));
				fyuu_rhi::d3d12::Instance factory;
				bytes = sizeof(IDXGIFactory2*);
				fyuu_rhi::d3d12::ThrowIfFailed(
				    adapter->GetPrivateData(__uuidof(IDXGIFactory2), &bytes, factory.GetAddressOf())
				);
				fyuu_rhi::d3d12::InstanceWriteLog(
				    factory.Get(),
				    fyuu_rhi::log::Level::Error,
				    invalid
				);
				throw std::invalid_argument(invalid);
			}
			Microsoft::WRL::ComPtr<ID3D12Device> source_device;
			if (HRESULT const hr = source->GetResource()->GetDevice(IID_PPV_ARGS(&source_device));
			    FAILED(hr)) {
				LogAndThrow(hr, "GetDevice");
			}
			if (source_device.Get() != m_device.Get()) {
				constexpr auto message = "Presentation source belongs to another device";
				WriteLog(fyuu_rhi::log::Level::Error, message);
				throw std::invalid_argument(message);
			}

			using Awaitable = CachedSwapChain::Awaitable;
			std::optional<Awaitable> completed;
			std::optional<fyuu_rhi::d3d12::ICommandQueue::Submission> submitted;
			HRESULT status = S_OK;
			fyuu_rhi::d3d12::Instance factory;
			HRESULT factory_status = S_OK;
			std::exception_ptr signal_failure;
			while (!submitted) {
				std::optional<Awaitable> pending;
				m_swap_chains.WithOrCreate(
				    window,
				    [&] {
					    return CreateSwapChain(window, texture, command.buffer_count);
				    },
				    [&](CachedSwapChain& cached) {
					    auto result = cached.Configure(this, texture, command, completed);
					    if (auto* dependency = std::get_if<Awaitable>(&result)) {
						    pending = std::move(*dependency);
						    return;
					    }

					    auto const index = std::get<UINT>(result);
					    auto& frame = cached.frames.at(index);
					    if (!frame.buffer) {
						    if (HRESULT const hr =
							        cached.chain->GetBuffer(index, IID_PPV_ARGS(&frame.buffer));
							    FAILED(hr)) {
							    UINT bytes = sizeof(IDXGIFactory2*);
							    fyuu_rhi::d3d12::ThrowIfFailed(cached.chain->GetPrivateData(
							        __uuidof(IDXGIFactory2),
							        &bytes,
							        factory.GetAddressOf()
							    ));
							    fyuu_rhi::d3d12::InstanceLogAndThrow(
							        factory.Get(),
							        hr,
							        "GetBuffer"
							    );
						    }
					    }
					    if (!frame.commands) {
						    frame.commands.Attach(CreateList(this, D3D12_COMMAND_LIST_TYPE_DIRECT));
					    } else {
						    ResetList(this, frame.commands.Get());
					    }
					    frame.source = source;
					    D3D12_RESOURCE_BARRIER barrier{};
					    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
					    barrier.Transition = {
					        frame.buffer.Get(),
					        D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
					        D3D12_RESOURCE_STATE_PRESENT,
					        D3D12_RESOURCE_STATE_COPY_DEST
					    };
					    frame.commands->ResourceBarrier(1, &barrier);
					    frame.commands->CopyResource(frame.buffer.Get(), source->GetResource());
					    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
					    frame.commands->ResourceBarrier(1, &barrier);
					    if (HRESULT const hr = frame.commands->Close(); FAILED(hr)) {
						    LogAndThrow(hr, "Close");
					    }
					    ID3D12CommandList* lists[]{frame.commands.Get()};

					    submitted = m_present_queue->Submit(lists);
					    status = cached.chain->Present(command.vertical_sync ? 1u : 0u, 0);
					    try {
						    submitted = m_present_queue->Submit({});
					    } catch (...) {
						    /// @brief Keep the copy fence if the post-present signal fails.
						    signal_failure = std::current_exception();
					    }
					    frame.completion = submitted->ForCPU();
					    if (FAILED(status)) {
						    UINT bytes = sizeof(IDXGIFactory2*);
						    factory_status = cached.chain->GetPrivateData(
						        __uuidof(IDXGIFactory2),
						        &bytes,
						        factory.GetAddressOf()
						    );
					    }
				    }
				);
				if (pending) {
					if (HRESULT const hr = co_await *pending; FAILED(hr)) {
						LogAndThrow(hr, "ForCPU");
					}
					completed = std::move(pending);
				}
			}

			if (SUCCEEDED(status) && !signal_failure) {
				co_return std::move(*submitted);
			}

			/// @brief Drain the submitted copy before propagating the presentation error.
			auto const hr = co_await submitted->ForCPU();
			if (signal_failure) {
				std::rethrow_exception(signal_failure);
			}
			if (FAILED(hr)) {
				LogAndThrow(hr, "ForCPU");
			}
			fyuu_rhi::d3d12::ThrowIfFailed(factory_status);
			fyuu_rhi::d3d12::InstanceLogAndThrow(factory.Get(), status, "Present");
		}

	public:
		DeviceContext(
		    Microsoft::WRL::ComPtr<ID3D12Device> const& device,
		    std::uint64_t device_id,
		    Microsoft::WRL::ComPtr<D3D12MA::Allocator> const& allocator,
		    Microsoft::WRL::ComPtr<fyuu_rhi::d3d12::ISinkSystem> const& sink_system,
		    winrt::handle&& event,
		    std::filesystem::path const& cache_directory,
		    Microsoft::WRL::ComPtr<fyuu_rhi::d3d12::ICommandQueue>&& present_queue
		) :
		    m_device(device), m_device_id(device_id), m_allocator(allocator), m_sink_system(sink_system),
		    m_event(std::move(event)), m_disk_cache(cache_directory), m_host_descriptor_pools(),
		    m_device_descriptor_pools(), m_upper_pool_cache(),
		    m_present_queue(std::move(present_queue)), wait([this]() -> HANDLE {
			    HANDLE registration{};
			    if (!RegisterWaitForSingleObject(
			            &registration,
			            m_event.get(),
			            &OnRemoval,
			            this,
			            INFINITE,
			            WT_EXECUTEONLYONCE
			        )) {
				    auto const status = HRESULT_FROM_WIN32(GetLastError());
				    LogAndThrow(status, "RegisterWaitForSingleObject");
			    }
			    return registration;
		    }())
#if !defined(NDEBUG)
		    ,
		    cookie([this]() -> std::optional<DWORD> {
			    Microsoft::WRL::ComPtr<ID3D12InfoQueue1> queue;
			    if (FAILED(m_device.As(&queue))) {
				    return std::nullopt;
			    }
			    DWORD token{};
			    auto const result = queue->RegisterMessageCallback(
			        &OnMessage,
			        D3D12_MESSAGE_CALLBACK_FLAG_NONE,
			        static_cast<fyuu_rhi::d3d12::ID3D12DeviceContext*>(this),
			        &token
			    );
			    if (FAILED(result)) {
				    UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
				    LogAndThrow(result, "RegisterMessageCallback");
			    }
			    return token;
		    }())
#endif // !defined(NDEBUG)
		{
		}

		~DeviceContext() noexcept override {
			for (auto& pool : m_command_queue_pools) {
				fyuu_rhi::d3d12::ICommandQueue* queue = nullptr;
				while (pool.pop(queue)) {
					queue->Release();
				}
			}
			if (wait) {
				UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
			}
#if !defined(NDEBUG)
			Microsoft::WRL::ComPtr<ID3D12InfoQueue1> queue;
			if (cookie && SUCCEEDED(m_device.As(&queue))) {
				auto const result = queue->UnregisterMessageCallback(*cookie);
				if (FAILED(result)) {
					WriteLog(result);
				}
			}
#endif // !defined(NDEBUG)
			m_sink_system->Unbind(m_device.Get());
		}

		CommandQueue STDMETHODCALLTYPE AcquireCommandQueue(D3D12_COMMAND_LIST_TYPE type) override {
			auto& pool = m_command_queue_pools[PoolIndex(type)];
			fyuu_rhi::d3d12::ICommandQueue* queue = nullptr;
			if (!pool.pop(queue)) {
				queue = CreateNativeQueue(m_device.Get(), type, m_sink_system.Get()).Detach();
			}
			return CommandQueue{queue, QueueDeleter{this}};
		}

		CommandList STDMETHODCALLTYPE AcquireCommandList(D3D12_COMMAND_LIST_TYPE type) override {

			auto* commands = m_command_list_pools[PoolIndex(type)].TryPop(this);
			if (commands) {
				boost::scope::scope_fail rollback([commands]() noexcept {
					commands->Release();
				});
				ResetList(this, commands);
			} else {
				commands = CreateList(this, type);
			}
			return CommandList{commands, CommandListDeleter{this}};
		}

		void STDMETHODCALLTYPE RebindSinks(std::span<fyuu_rhi::log::Sink* const> sinks) override {
			m_sink_system->Rebind(m_device.Get(), sinks);
		}

		ID3D12Device* STDMETHODCALLTYPE GetDevice() noexcept override {
			return m_device.Get();
		}

		[[nodiscard]] std::uint64_t STDMETHODCALLTYPE GetDeviceID() const noexcept override {
			return m_device_id;
		}

		D3D12MA::Allocator* STDMETHODCALLTYPE GetAllocator() noexcept override {
			return m_allocator.Get();
		}

		fyuu_rhi::d3d12::Descriptor STDMETHODCALLTYPE
		AllocateDescriptorTable(fyuu_rhi::d3d12::DescriptorType type, UINT count) override {
			auto const index = static_cast<UINT>(type);
			if (!count || index >= s_heap_types.size() ||
			    s_heap_types[index] >= m_device_descriptor_pools.size()) {
				constexpr auto message = "Invalid D3D12 shader-visible descriptor table";
				WriteLog(fyuu_rhi::log::Level::Error, message);
				throw std::invalid_argument(message);
			}
			auto const heap_type = s_heap_types[index];
			auto const capacity = s_heap_capacities[heap_type];

			auto& pool = m_device_descriptor_pools[heap_type];
			std::lock_guard lock(pool.mutex);
			if (!pool.heap) {
				D3D12MA::VIRTUAL_BLOCK_DESC const desc{.Size = capacity};
				Microsoft::WRL::ComPtr<D3D12MA::VirtualBlock> slots;
				if (HRESULT const hr = D3D12MA::CreateVirtualBlock(&desc, &slots); FAILED(hr)) {
					LogAndThrow(hr, "D3D12MA::CreateVirtualBlock");
				}
				pool.heap.emplace(
				    CreateDescriptorHeap(heap_type, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE)
				);

				pool.slots = std::move(slots);
			}
			D3D12MA::VIRTUAL_ALLOCATION_DESC const desc{.Size = count};
			D3D12MA::VirtualAllocation table{};
			UINT64 first{};
			auto const status = pool.slots->Allocate(&desc, &table, &first);
			if (FAILED(status)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(status);
				WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "D3D12MA::VirtualBlock::Allocate (heap {}, {} descriptors): {}",
				        static_cast<UINT>(heap_type),
				        count,
				        com_error.what()
				    )
				);
				throw com_error;
			}
			boost::scope::scope_fail rollback{[&]() noexcept {
				pool.slots->FreeAllocation(table);
			}};
			auto descriptor = Microsoft::WRL::Make<DescriptorObject>(
			    this,
			    pool.heap->GetCpuHandle(first),
			    type,
			    table
			);
			if (!descriptor) {
				throw std::bad_alloc{};
			}
			return descriptor;
		}

		fyuu_rhi::d3d12::Descriptor STDMETHODCALLTYPE
		AllocateDescriptors(std::span<fyuu_rhi::d3d12::DescriptorType const> types) override {
			if (types.empty()) {
				throw std::invalid_argument("D3D12 requires at least one descriptor type");
			}
			fyuu_rhi::d3d12::Descriptor head;
			for (auto const type : types) {
				auto const index = static_cast<UINT>(type);
				if (index >= s_heap_types.size() || (head && head->Find(type))) {
					constexpr auto message = "Invalid or duplicate D3D12 descriptor type";
					WriteLog(fyuu_rhi::log::Level::Error, message);
					throw std::invalid_argument(message);
				}
				auto const heap_type = s_heap_types[index];
				auto const capacity = s_heap_capacities[heap_type];

				auto& pool = m_host_descriptor_pools[heap_type];
				std::lock_guard lock(pool.mutex);
				if (pool.free.empty() && pool.next == pool.heaps.size() * capacity) {
					/// @brief Reserve for every live slot so recycling never allocates.
					pool.free.reserve(pool.next + capacity);
					pool.heaps.emplace_back(
					    CreateDescriptorHeap(heap_type, D3D12_DESCRIPTOR_HEAP_FLAG_NONE)
					);
				}
				auto const host = pool.free.empty() ?
				    pool.heaps.back().GetCpuHandle(pool.next % capacity) :
				    pool.free.back();
				if (head) {
					auto linked = Microsoft::WRL::Make<LinkedDescriptorObject>(
					    this,
					    host,
					    type,
					    std::move(head)
					);
					if (!linked) {
						throw std::bad_alloc{};
					}
					head = std::move(linked);
				} else {
					head = Microsoft::WRL::Make<DescriptorObject>(
					    this,
					    host,
					    type,
					    D3D12MA::VirtualAllocation{}
					);
					if (!head) {
						throw std::bad_alloc{};
					}
				}
				if (pool.free.empty()) {
					++pool.next;
				} else {
					pool.free.pop_back();
				}
			}
			return head;
		}

		D3D12MA::Pool* STDMETHODCALLTYPE GetUpperPool(
		    D3D12_HEAP_TYPE heap_type,
		    D3D12_HEAP_FLAGS heap_flags,
		    UINT64 block_size
		) override {
			HRESULT result;
			D3D12MA::Pool* created = nullptr;
			{
				std::lock_guard lock(m_upper_pool_cache.mutex);
				for (auto const& pool : m_upper_pool_cache.pools) {
					auto const desc = pool->GetDesc();
					if (desc.HeapProperties.Type == heap_type && desc.HeapFlags == heap_flags &&
					    desc.BlockSize == block_size) {
						return pool.Get();
					}
				}

				D3D12MA::POOL_DESC const desc{
				    .Flags = D3D12MA::POOL_FLAG_ALGORITHM_LINEAR,
				    .HeapProperties = {.Type = heap_type},
				    .HeapFlags = heap_flags,
				    .BlockSize = block_size,
				    .MaxBlockCount = 1
				};
				Microsoft::WRL::ComPtr<D3D12MA::Pool> pool;
				result = m_allocator->CreatePool(&desc, &pool);
				if (SUCCEEDED(result)) {
					created = m_upper_pool_cache.pools.emplace_back(std::move(pool)).Get();
				}
			}
			if (FAILED(result)) {
				auto com_error = fyuu_rhi::d3d12::FromCOMError(result);
				WriteLog(
				    fyuu_rhi::log::Level::Error,
				    std::format(
				        "D3D12MA::CreatePool failed for an upper pool ({} bytes, heap flags "
				        "0x{:X}, HRESULT 0x{:08X}): {}",
				        block_size,
				        static_cast<UINT>(heap_flags),
				        static_cast<UINT>(result),
				        com_error.what()
				    )
				);
				throw com_error;
			}
			return created;
		}

		fyuu_rhi::cache::DiskCache& STDMETHODCALLTYPE GetDiskCache() noexcept override {
			return m_disk_cache;
		}
	};
} // namespace

namespace fyuu_rhi {
	d3d12::LogicalDevice CreateLogicalDevice<d3d12::PhysicalDevice>::operator()(
	    std::span<log::Sink* const> sinks
	) const {
		d3d12::Instance factory;
		d3d12::ThrowIfFailed(physical_device->GetParent(IID_PPV_ARGS(&factory)));
		auto const sink_system = d3d12::GetSinkSystem(factory.Get());
		Microsoft::WRL::ComPtr<ID3D12Device> device;
		constexpr D3D_FEATURE_LEVEL feature_levels[]{
		    D3D_FEATURE_LEVEL_12_2,
		    D3D_FEATURE_LEVEL_12_1,
		    D3D_FEATURE_LEVEL_12_0,
		    D3D_FEATURE_LEVEL_11_1,
		    D3D_FEATURE_LEVEL_11_0
		};
		HRESULT creation_result = E_FAIL;
		D3D_FEATURE_LEVEL selected_feature_level = D3D_FEATURE_LEVEL_11_0;
		for (auto const candidate : feature_levels) {
			creation_result =
			    D3D12CreateDevice(physical_device.Get(), candidate, IID_PPV_ARGS(&device));
			if (SUCCEEDED(creation_result)) {
				selected_feature_level = candidate;
				break;
			}
		}
		if (FAILED(creation_result)) {
			d3d12::InstanceLogAndThrow(factory.Get(), creation_result, "D3D12CreateDevice");
		}
		sink_system->Rebind(device.Get(), sinks);
		boost::scope::scope_fail unbind{[&]() noexcept {
			sink_system->Unbind(device.Get());
		}};
		auto Check = [&](HRESULT result,
		                 std::source_location const& location = std::source_location::current()) {
			if (FAILED(result)) {
				auto error = d3d12::FromCOMError(result);
				sink_system->WriteLog(device.Get(), log::Level::Error, error.what(), location);
				throw error;
			}
		};
		winrt::handle event{CreateEvent(nullptr, TRUE, FALSE, nullptr)};
		if (!event) {
			Check(HRESULT_FROM_WIN32(GetLastError()));
		}
		sink_system->WriteLog(
		    device.Get(),
		    log::Level::Info,
		    std::format(
		        "D3D12 logical device created with feature level 0x{:X}",
		        static_cast<UINT>(selected_feature_level)
		    )
		);
		Check(device->SetPrivateDataInterface(__uuidof(IDXGIAdapter1), physical_device.Get()));
		/// @brief D3D12CreateDevice can return an existing device to concurrent callers.
		std::uint64_t device_id{};
		HRESULT id_result;
		{
			static constexpr GUID s_key = d3d12::GenerateGUID("fyuu_rhi.d3d12.device_id");
			static std::mutex s_id_mutex;
			static std::uint64_t s_next_id{1};
			std::lock_guard lock(s_id_mutex);
			UINT bytes = sizeof(device_id);
			id_result = device->GetPrivateData(s_key, &bytes, &device_id);
			if (id_result == DXGI_ERROR_NOT_FOUND) {
				device_id = s_next_id++;
				id_result = device->SetPrivateData(s_key, sizeof(device_id), &device_id);
			} else if (SUCCEEDED(id_result) && (bytes != sizeof(device_id) || !device_id)) {
				id_result = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
			}
		}
		Check(id_result);
		D3D12MA::ALLOCATOR_DESC const allocator_descriptor{
		    .pDevice = device.Get(),
		    .pAdapter = physical_device.Get()
		};
		Microsoft::WRL::ComPtr<D3D12MA::Allocator> allocator;
		Check(D3D12MA::CreateAllocator(&allocator_descriptor, &allocator));
		auto present_queue = CreateNativeQueue(
		    device.Get(),
		    D3D12_COMMAND_LIST_TYPE_DIRECT,
		    sink_system.Get(),
		    event.get()
		);
		auto context = Microsoft::WRL::Make<DeviceContext>(
		    device,
		    device_id,
		    allocator,
		    sink_system,
		    std::move(event),
		    d3d12::GetCacheDirectory(factory.Get()),
		    std::move(present_queue)
		);
		if (!context) {
			throw std::bad_alloc{};
		}
		unbind.set_active(false);
		return context;
	}
} // namespace fyuu_rhi

namespace fyuu_rhi::d3d12 {
	bool ID3D12DeviceContext::Presentation::promise_type::FinalSuspend::
	    await_ready() const noexcept {
		return false;
	}

	std::coroutine_handle<> ID3D12DeviceContext::Presentation::promise_type::FinalSuspend::
	    await_suspend(std::coroutine_handle<promise_type> current) const noexcept {
		return current.promise().continuation;
	}

	void ID3D12DeviceContext::Presentation::promise_type::FinalSuspend::
	    await_resume() const noexcept {
	}

	ID3D12DeviceContext::Presentation ID3D12DeviceContext::Presentation::promise_type::
	    get_return_object() noexcept {
		return Presentation{std::coroutine_handle<promise_type>::from_promise(*this)};
	}

	std::suspend_always ID3D12DeviceContext::Presentation::promise_type::
	    initial_suspend() const noexcept {
		return {};
	}

	ID3D12DeviceContext::Presentation::promise_type::FinalSuspend ID3D12DeviceContext::
	    Presentation::promise_type::final_suspend() const noexcept {
		return {};
	}

	void ID3D12DeviceContext::Presentation::promise_type::return_value(
	    ICommandQueue::Submission&& point
	) noexcept {
		completion.emplace(std::move(point));
	}

	void ID3D12DeviceContext::Presentation::promise_type::unhandled_exception() noexcept {
		failure = std::current_exception();
	}

	ID3D12DeviceContext::Presentation::Presentation(
	    std::coroutine_handle<promise_type> handle
	) noexcept : m_handle(handle) {
	}

	ID3D12DeviceContext::Presentation::~Presentation() noexcept {
		m_handle.destroy();
	}

	bool ID3D12DeviceContext::Presentation::await_ready() const noexcept {
		return false;
	}

	std::coroutine_handle<> ID3D12DeviceContext::Presentation::await_suspend(
	    std::coroutine_handle<> continuation
	) const noexcept {
		m_handle.promise().continuation = continuation;
		return m_handle;
	}

	ICommandQueue::Submission ID3D12DeviceContext::Presentation::await_resume() const {
		auto& promise = m_handle.promise();
		if (promise.failure) {
			std::rethrow_exception(promise.failure);
		}
		return std::move(*promise.completion);
	}

	ICommandQueue::Submission::Submission(
	    Microsoft::WRL::ComPtr<ID3D12Fence> const& fence,
	    std::uint64_t value
	) noexcept : m_fence(fence), m_value(value) {
	}

	ICommandQueue::Awaitable ICommandQueue::Submission::ForCPU() const noexcept {
		return {m_fence, m_value};
	}

	HRESULT ICommandQueue::Submission::EnqueueWait(ICommandQueue* queue) const noexcept {
		return queue->GetNative()->Wait(m_fence.Get(), m_value);
	}

	ICommandQueue::Awaitable::Awaitable(
	    Microsoft::WRL::ComPtr<ID3D12Fence> const& fence,
	    std::uint64_t value
	) noexcept : m_fence(fence), m_value(value) {
	}

	bool ICommandQueue::Awaitable::operator==(Awaitable const& other) const noexcept {
		return m_fence.Get() == other.m_fence.Get() && m_value == other.m_value;
	}

	bool ICommandQueue::Awaitable::await_ready() const noexcept {
		return m_fence->GetCompletedValue() >= m_value;
	}

	void ICommandQueue::Awaitable::await_suspend(
	    std::coroutine_handle<> continuation
	) const noexcept {
		Notification pending{
		    *this,
		    continuation,
		    winrt::handle{CreateEvent(nullptr, TRUE, FALSE, nullptr)}
		};
		if (!pending.event || FAILED(m_fence->SetEventOnCompletion(m_value, pending.event.get()))) {
			tbb::this_task_arena::enqueue(Notification{*this, continuation, {}});
			return;
		}
		try {
			Notify(std::move(pending));
		} catch (std::bad_alloc const&) {
			tbb::this_task_arena::enqueue(std::move(pending));
		}
	}

	HRESULT ICommandQueue::Awaitable::await_resume() const noexcept {
		return m_fence->GetCompletedValue() == UINT64_MAX ? DXGI_ERROR_DEVICE_REMOVED : S_OK;
	}

	void ID3D12DeviceContext::QueueDeleter::operator()(
	    fyuu_rhi::d3d12::ICommandQueue* queue
	) const noexcept {
		owner->RecycleCommandQueue(queue);
	}

	void ID3D12DeviceContext::CommandListDeleter::operator()(
	    ID3D12GraphicsCommandList* list
	) const noexcept {
		if (closed) {
			owner->RecycleCommandList(list);
		} else {
			list->Release();
		}
	}

	[[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Device5> PipelineCapabilities::RayTracingDevice(
	    LogicalDevice const& logical_device
	) const {
		Microsoft::WRL::ComPtr<ID3D12Device5> device;
		if (!ray_tracing) {
			constexpr auto message = "D3D12 ray tracing is unsupported by this device";
			logical_device->WriteLog(log::Level::Error, message);
			throw std::runtime_error(message);
		}
		auto const status = logical_device->GetDevice()->QueryInterface(IID_PPV_ARGS(&device));
		if (FAILED(status)) {
			auto com_error = FromCOMError(status);
			logical_device->WriteLog(
			    log::Level::Error,
			    std::format("QueryInterface(ID3D12Device5): {}", com_error.what())
			);
			throw com_error;
		}
		return device;
	}

	[[nodiscard]] PipelineCapabilities QueryPipelineCapabilities(ID3D12Device* device) {
		static constexpr GUID s_key = GenerateGUID("fyuu_rhi.d3d12.pipeline_capabilities");
		PipelineCapabilities capabilities{};
		UINT capability_bytes = sizeof(capabilities);
		auto const status = device->GetPrivateData(s_key, &capability_bytes, &capabilities);
		if (status != DXGI_ERROR_NOT_FOUND) {
			ThrowIfFailed(status);
			if (capability_bytes != sizeof(capabilities)) {
				throw std::runtime_error("Invalid D3D12 pipeline capability data");
			}
			return capabilities;
		}

		Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
		UINT bytes = sizeof(IDXGIAdapter1*);
		ThrowIfFailed(
		    device->GetPrivateData(__uuidof(IDXGIAdapter1), &bytes, adapter.GetAddressOf())
		);
		DXGI_ADAPTER_DESC1 desc{};
		if (HRESULT const hr = adapter->GetDesc1(&desc); FAILED(hr)) {
			Instance factory;
			UINT size = sizeof(IDXGIFactory2*);
			ThrowIfFailed(
			    adapter->GetPrivateData(__uuidof(IDXGIFactory2), &size, factory.GetAddressOf())
			);
			InstanceLogAndThrow(factory.Get(), hr, "GetDesc1");
		}
		capabilities.vendor_id = desc.VendorId;
		capabilities.device_id = desc.DeviceId;
		capabilities.subsystem_id = desc.SubSysId;
		capabilities.revision = desc.Revision;
		LARGE_INTEGER version{};
		capabilities.driver_version_or_luid =
		    SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version)) ?
		    version.QuadPart :
		    std::bit_cast<LONGLONG>(desc.AdapterLuid);

		capabilities.mesh_shader = SupportsMeshShaderTier(device);
		capabilities.ray_tracing = SupportsRayTracingTier(device);
		for (unsigned model = D3D_HIGHEST_SHADER_MODEL; model >= D3D_SHADER_MODEL_6_0; --model) {
			D3D12_FEATURE_DATA_SHADER_MODEL query{static_cast<D3D_SHADER_MODEL>(model)};
			auto const hr =
			    device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &query, sizeof(query));
			if (hr == E_INVALIDARG) {
				continue;
			}
			ThrowIfFailed(hr);
			capabilities.shader_model = query.HighestShaderModel;
			break;
		}
		ThrowIfFailed(device->SetPrivateData(s_key, sizeof(capabilities), &capabilities));
		return capabilities;
	}
} // namespace fyuu_rhi::d3d12

namespace fyuu_rhi {
	void RebindSinks<d3d12::LogicalDevice>::operator()(std::span<log::Sink* const> sinks) const {
		native->RebindSinks(sinks);
	}
} // namespace fyuu_rhi
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
