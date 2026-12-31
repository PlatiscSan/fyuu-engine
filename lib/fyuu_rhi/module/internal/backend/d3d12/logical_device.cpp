module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__cpp_lib_modules)
#include <exception>
#include <memory>

#include <cstdint>

#include <type_traits>

#include <optional>

#include <string_view>

#include <source_location>

#include <span>

#include <coroutine>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <directx/d3d12.h>
#include <dxgi1_6.h>
#include <D3D12MemAlloc.h>
#include <wrl.h>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_logical_device;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :core;
import :execution;
import :cache_disk;
import :instance_dispatching;
import :d3d12_instance;

namespace fyuu_rhi::d3d12 {
	class ID3D12DeviceContext;

	class __declspec(uuid("A99719CB-8C59-465A-96AC-9CD41F803B45")) ICommandQueue : public IUnknown {
	public:
		/** @brief Suspends a coroutine until the submitted commands finish. */
		class Awaitable {
		private:
			Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;
			std::uint64_t m_value;

		public:
			Awaitable(
			    Microsoft::WRL::ComPtr<ID3D12Fence> const& fence,
			    std::uint64_t value
			) noexcept;

			[[nodiscard]] bool operator==(Awaitable const& other) const noexcept;
			[[nodiscard]] bool await_ready() const noexcept;
			void await_suspend(std::coroutine_handle<> continuation) const noexcept;
			[[nodiscard]] HRESULT await_resume() const noexcept;
		};

		/** @brief A submitted fence target for GPU dependencies and CPU completion. */
		class Submission {
		private:
			Microsoft::WRL::ComPtr<ID3D12Fence> m_fence;
			std::uint64_t m_value;

		public:
			Submission(
			    Microsoft::WRL::ComPtr<ID3D12Fence> const& fence,
			    std::uint64_t value
			) noexcept;

			[[nodiscard]] Awaitable ForCPU() const noexcept;
			[[nodiscard]] HRESULT EnqueueWait(ICommandQueue* queue) const noexcept;
		};

		/** @brief Borrows the native queue for DXGI, GPU waits and queue type queries. */
		[[nodiscard]] virtual ID3D12CommandQueue* STDMETHODCALLTYPE GetNative() noexcept = 0;

		/** @brief Executes the lists and signals the fence, including for an empty submission. */
		[[nodiscard]] virtual Submission STDMETHODCALLTYPE
		Submit(std::span<ID3D12CommandList* const> lists) = 0;
	};

	/// @brief Identifies descriptors even when they share a native heap type.
	enum class DescriptorType : UINT { CBV, SRV, UAV, Sampler, RTV, DSV };

	/** @brief Owns a host descriptor or a contiguous shader-visible descriptor table. */
	class __declspec(uuid("F27A8B5F-BACE-4F52-B210-C41CF5883EC8")) ID3D12Descriptor
	    : public IUnknown {
	public:
		/// @brief Checks the owning context before a descriptor is used by a resource group.
		virtual bool STDMETHODCALLTYPE
		BelongsTo(ID3D12DeviceContext const* device) const noexcept = 0;
		/// @brief Borrows the matching slot for the lifetime of the chain, or returns nullptr.
		virtual ID3D12Descriptor* STDMETHODCALLTYPE Find(DescriptorType type) noexcept = 0;
		/// @brief Borrows the host descriptor handle until this object is released.
		virtual D3D12_CPU_DESCRIPTOR_HANDLE STDMETHODCALLTYPE GetHostHandle() noexcept = 0;
		/// @brief Returns the table's descriptor stride, or zero for CPU-only slots.
		virtual UINT STDMETHODCALLTYPE GetHandleIncrement() const noexcept = 0;
		/// @brief Borrows the same slot on the GPU, or returns a null handle for CPU-only heaps.
		virtual D3D12_GPU_DESCRIPTOR_HANDLE STDMETHODCALLTYPE GetDeviceHandle() noexcept = 0;
		/// @brief Borrows the heap to bind with the table, or nullptr for a CPU-only descriptor.
		virtual ID3D12DescriptorHeap* STDMETHODCALLTYPE GetDeviceHeap() noexcept = 0;
	};

	using Descriptor = Microsoft::WRL::ComPtr<ID3D12Descriptor>;

	/** @brief Owns the native device and allocator for one logical device. */
	class __declspec(uuid("E4F169CB-82CC-4B0E-A444-867C66BD4C8C")) ID3D12DeviceContext
	    : public IUnknown {
	private:
		virtual void STDMETHODCALLTYPE
		RecycleCommandList(ID3D12GraphicsCommandList* list) noexcept = 0;
		virtual void STDMETHODCALLTYPE RecycleCommandQueue(ICommandQueue* queue) noexcept = 0;

	public:
		/** @brief Borrows the scheduler's device for the duration of submission. */
		struct QueueDeleter {
			ID3D12DeviceContext* owner;

			void operator()(ICommandQueue* queue) const noexcept;
		};

		using CommandQueue = std::unique_ptr<ICommandQueue, QueueDeleter>;

		/** @brief Borrows the shared presentation queue for the lifetime of this device. */
		[[nodiscard]] virtual ICommandQueue* STDMETHODCALLTYPE GetPresentQueue() noexcept = 0;

		/** @brief Owns one suspended presentation until the submitting coroutine resumes. */
		class Presentation {
		public:
			struct promise_type {
				std::coroutine_handle<> continuation;
				std::optional<ICommandQueue::Submission> completion;
				std::exception_ptr failure;

				struct FinalSuspend {
					[[nodiscard]] bool await_ready() const noexcept;
					[[nodiscard]] std::coroutine_handle<> await_suspend(
					    std::coroutine_handle<promise_type> current
					) const noexcept;
					void await_resume() const noexcept;
				};

				[[nodiscard]] Presentation get_return_object() noexcept;
				[[nodiscard]] std::suspend_always initial_suspend() const noexcept;
				[[nodiscard]] FinalSuspend final_suspend() const noexcept;
				void return_value(ICommandQueue::Submission&& point) noexcept;
				void unhandled_exception() noexcept;
			};

		private:
			std::coroutine_handle<promise_type> m_handle;

		public:
			explicit Presentation(std::coroutine_handle<promise_type> handle) noexcept;
			Presentation(Presentation const&) = delete;
			Presentation& operator=(Presentation const&) = delete;
			~Presentation() noexcept;

			[[nodiscard]] bool await_ready() const noexcept;
			[[nodiscard]] std::coroutine_handle<> await_suspend(
			    std::coroutine_handle<> continuation
			) const noexcept;
			[[nodiscard]] ICommandQueue::Submission await_resume() const;
		};

		[[nodiscard]] virtual Presentation STDMETHODCALLTYPE
		Present(HWND window, D3D12MA::Allocation* source, execution::Present const& command) = 0;

		[[nodiscard]] virtual CommandQueue STDMETHODCALLTYPE
		AcquireCommandQueue(D3D12_COMMAND_LIST_TYPE type) = 0;

		/** @brief Keeps the owning pool alive until the command list is returned. */
		struct CommandListDeleter {
			Microsoft::WRL::ComPtr<ID3D12DeviceContext> owner;
			bool closed{};

			void operator()(ID3D12GraphicsCommandList* list) const noexcept;
		};

		using CommandList = std::unique_ptr<ID3D12GraphicsCommandList, CommandListDeleter>;

		/** @brief Acquires an open command list with its own allocator. */
		[[nodiscard]] virtual CommandList STDMETHODCALLTYPE
		AcquireCommandList(D3D12_COMMAND_LIST_TYPE type) = 0;

		virtual void STDMETHODCALLTYPE WriteLog(
		    log::Level level,
		    std::string_view message,
		    std::source_location const& location = std::source_location::current()
		) noexcept = 0;

		virtual void STDMETHODCALLTYPE WriteLog(
		    HRESULT result,
		    std::source_location const& location = std::source_location::current()
		) noexcept = 0;

		/** @brief Logs the failed operation at the call site and throws the corresponding system error. */
		[[noreturn]] virtual void STDMETHODCALLTYPE LogAndThrow(
		    HRESULT result,
		    std::string_view operation,
		    std::source_location const& location = std::source_location::current()
		) = 0;

		/// @brief Replaces only this device's diagnostic sinks.
		virtual void STDMETHODCALLTYPE RebindSinks(std::span<log::Sink* const> sinks) = 0;

		/// @brief Borrows the device for the lifetime of this context.
		virtual ID3D12Device* STDMETHODCALLTYPE GetDevice() noexcept = 0;
		/// @brief Identifies the native device shared by contexts on the same adapter.
		[[nodiscard]] virtual std::uint64_t STDMETHODCALLTYPE GetDeviceID() const noexcept = 0;
		/// @brief Borrows the allocator for the lifetime of this context.
		virtual D3D12MA::Allocator* STDMETHODCALLTYPE GetAllocator() noexcept = 0;
		/// @brief Allocates one CPU descriptor per requested type under a single owner.
		virtual Descriptor STDMETHODCALLTYPE
		AllocateDescriptors(std::span<DescriptorType const> types) = 0;
		/// @brief Reserves consecutive descriptors in the device's single heap for this type.
		virtual Descriptor STDMETHODCALLTYPE
		AllocateDescriptorTable(DescriptorType type, UINT count) = 0;
		/** @brief Borrows a single-block linear pool compatible with the requested heap. */
		virtual D3D12MA::Pool* STDMETHODCALLTYPE
		GetUpperPool(D3D12_HEAP_TYPE heap_type, D3D12_HEAP_FLAGS heap_flags, UINT64 block_size) = 0;
		/// @brief Borrows the logical device's disk cache for the lifetime of this context.
		virtual cache::DiskCache& STDMETHODCALLTYPE GetDiskCache() noexcept = 0;
	};

	using LogicalDevice = Microsoft::WRL::ComPtr<ID3D12DeviceContext>;

	/** @brief Numeric device properties shared by DXIL compilation and PSO cache keys. */
	struct PipelineCapabilities {
		UINT vendor_id;
		UINT device_id;
		UINT subsystem_id;
		UINT revision;
		LONGLONG driver_version_or_luid;
		D3D_SHADER_MODEL shader_model;
		bool mesh_shader;
		bool ray_tracing;

		/** @brief Acquires the DXR interface only for an acceleration or ray tracing request. */
		[[nodiscard]] Microsoft::WRL::ComPtr<ID3D12Device5> RayTracingDevice(
		    LogicalDevice const& logical_device
		) const;
	};
	static_assert(std::is_trivially_copyable_v<PipelineCapabilities>);

	/** @brief Caches only scalar values on the native device, without retaining device interfaces. */
	[[nodiscard]] PipelineCapabilities QueryPipelineCapabilities(ID3D12Device* device);
} // namespace fyuu_rhi::d3d12

namespace fyuu_rhi {
	template <> struct RebindSinks<d3d12::LogicalDevice> {
		d3d12::LogicalDevice& native;

		void operator()(std::span<log::Sink* const> sinks) const;
	};

	template <> struct CreateLogicalDevice<d3d12::PhysicalDevice> {
		d3d12::PhysicalDevice const& physical_device;
		d3d12::LogicalDevice operator()(std::span<log::Sink* const> sinks = {}) const;
	};
} // namespace fyuu_rhi
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
