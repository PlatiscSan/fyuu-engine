module;
#include <version>
#if !defined(__cpp_lib_modules)

#include <cstddef>
#include <exception>
#include <memory>
#include <utility>
#include <string>
#include <vector>

#include <cstdint>
#include <mutex>
#include <thread>
#include <atomic>
#include <condition_variable>

#include <variant>
#include <string_view>

#include <stop_token>

#endif // !defined(__cpp_lib_modules)
#if defined(__EMSCRIPTEN__)
#include <webgpu/webgpu_cpp.h>
#else
#include <dawn/webgpu_cpp.h>
#endif // defined(__EMSCRIPTEN__)

module fyuu_rhi:webgpu_data;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :execution;
import :cache;
import :log;
import :pipeline;

namespace fyuu_rhi::webgpu {

	struct Instance {
		/// @brief Diagnostics; declared first so it outlives every member that reports through it.
		fyuu_rhi::log::LoggerHandle log;
		/// @brief Cache; declared first so it outlives every member that uses it.
		cache::CacheHandle cache;
		wgpu::Instance impl;
	};

	struct PhysicalDevice {
		/// @brief Diagnostics borrowed from the owning instance.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		wgpu::Instance instance;
		wgpu::Adapter adapter;
	};

	/// One device's first reported failure.
	///
	/// Dawn delivers a validation error only to the device's uncaptured-error callback, and
	/// neither the queue-work future nor a buffer mapping ever completes because of it, so the
	/// first failure is latched here: the submit that produced it fails the completion token,
	/// and a mapping that will never complete reports it instead of waiting forever.
	struct DeviceError {
		/// @brief Diagnostics borrowed from the owning device.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Immutable after creation; true when Dawn synchronizes device API calls.
		bool implicit_synchronization = false;
		/// @brief Fallback native-call mutex; never held during a GPU completion wait.
		std::mutex api_mutex;
		std::atomic_bool failed = false;
		/// Mutable because Message() reads the recorded text from a const device or resource.
		mutable std::mutex mutex;
		std::string message;

		/** @brief Acquires external API synchronization only on the unsupported-feature path. */
		std::unique_lock<std::mutex> LockApi() {
			std::unique_lock lock(api_mutex, std::defer_lock);
			if (!implicit_synchronization) {
				lock.lock();
			}
			return lock;
		}

		/// Records the first failure. Runs inside a Dawn callback, so it must not throw.
		void Fail(std::string_view text) noexcept {
			try {
				bool expected = false;
				if (!failed.compare_exchange_strong(expected, true)) {
					return;
				}
				std::lock_guard lock(mutex);
				message.assign(text);
			}
			catch (...) {
			}
		}

		[[nodiscard]] bool Failed() const noexcept {
			return failed.load(std::memory_order_acquire);
		}

		[[nodiscard]] std::string Message() const {
			std::lock_guard lock(mutex);
			return message;
		}
	};

	struct LogicalDevice {
		/// @brief Diagnostics borrowed from the owning instance; outlives the device's callbacks.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		wgpu::Instance instance;
		wgpu::Adapter adapter;
		/// Declared before the device so the latch it is handed to as user data outlives the
		/// device: members are destroyed in reverse order.
		std::shared_ptr<DeviceError> errors;
		wgpu::Device impl;
	};

	struct CompletionState {
		std::atomic_bool complete = false;
		std::atomic_bool stopped = false;
		std::mutex mutex;
		/// A spontaneous callback or the fallback pump publishes completion and wakes
		/// the completion executor, which alone delivers the receiver and releases bindings.
		std::condition_variable condition;
		std::exception_ptr error;
	};

	struct CompletionToken {
		wgpu::Instance instance;
		std::shared_ptr<CompletionState> state;
		wgpu::Future future;
	};

	/** @brief Owns the completion pump and joins it before releasing its device state. */
	class CommandSchedulerContext {
	public:
		struct SurfaceState {
			execution::PlatformHandle handle;
			wgpu::Surface surface;
			std::uint32_t width = 0u;
			std::uint32_t height = 0u;
			wgpu::TextureFormat format = wgpu::TextureFormat::Undefined;
			wgpu::TextureFormat source_format = wgpu::TextureFormat::Undefined;
			wgpu::RenderPipeline conversion_pipeline;
			bool vertical_sync = true;
		};

		/// One Dawn future the pump thread waits on, together with the completion state
		/// observing it completes. The state is shared rather than owned so the pump can
		/// finish a token whose caller is already gone, or one published after the pump
		/// finished another round.
		struct WatchedFuture {
			wgpu::Future future;
			std::shared_ptr<CompletionState> state;
		};

		wgpu::Instance m_instance;
		wgpu::Adapter m_adapter;
		wgpu::Device m_device;
		std::shared_ptr<DeviceError> m_errors;
		std::vector<SurfaceState> m_surfaces;
		std::mutex m_surfaces_mutex;
		/// @brief Page size of the buffer pipeline constants are staged through.
		static constexpr std::uint64_t s_constant_page_size = 64u * 1024u;
		/// @brief Device buffer holding the staged constants for this context.
		wgpu::Buffer m_constant_page;

#if !defined(__EMSCRIPTEN__)
		/// Outstanding completion futures, published by `Watch` and consumed by the pump
		/// thread. The pump copies this list out instead of holding the lock across a wait.
		std::mutex m_pump_mutex;
		/// Bounds the pump's sleep between rounds and lets the destructor wake it, since
		/// jthread::request_stop does not wake a condition variable on its own.
		std::condition_variable m_pump_condition;
		std::vector<WatchedFuture> m_pump_futures;
		/// Set by the pump thread once Dawn reported the device lost, so every later
		/// future is completed as an error instead of being waited on forever.
		bool m_pump_device_lost = false;
		std::exception_ptr m_pump_device_lost_error;
		/// Set by the pump thread once it has published its state, so the move constructor
		/// does not return before the thread is running against this object.
		std::atomic_bool m_context_ready = false;
		/// The completion pump. Declared last so it is joined while the instance and device
		/// handles it waits on are still alive.
		std::jthread m_pump_thread;
#endif // !defined(__EMSCRIPTEN__)

		/** @brief Creates a bind group exposing one constant range from @p offset. */
		wgpu::BindGroup ConstantGroup(
			wgpu::BindGroupLayout const& layout,
			std::uint32_t binding,
			std::uint64_t offset,
			std::size_t size
		) {
			wgpu::BindGroupEntry entry{};
			entry.binding = binding;
			entry.buffer = m_constant_page;
			entry.offset = offset;
			entry.size = size;
			wgpu::BindGroupDescriptor descriptor{};
			descriptor.layout = layout;
			descriptor.entryCount = 1u;
			descriptor.entries = &entry;
			return m_device.CreateBindGroup(&descriptor);
		}

		CommandSchedulerContext(
			wgpu::Instance const& instance,
			wgpu::Adapter const& adapter,
			wgpu::Device const& device,
			std::shared_ptr<DeviceError> const& errors,
			wgpu::Buffer&& constant_page
		) noexcept
			: m_instance(instance),
			m_adapter(adapter),
			m_device(device),
			m_errors(errors),
			m_constant_page(std::move(constant_page)) {
		}

		CommandSchedulerContext(CommandSchedulerContext const&) = delete;
		CommandSchedulerContext& operator=(CommandSchedulerContext const&) = delete;

		CommandSchedulerContext(CommandSchedulerContext&& other) noexcept;
		~CommandSchedulerContext() noexcept;

		/// Publishes one outstanding Dawn future to the pump thread.
		void Watch(wgpu::Future future, std::shared_ptr<CompletionState> const& state);

#if !defined(__EMSCRIPTEN__)
		/// The pump thread: waits on every published future plus the device-loss future
		/// with a zero timeout, and publishes each completion it observes.
		void Run(std::stop_token stop_token);
#endif // !defined(__EMSCRIPTEN__)
	};

	/** @brief Shared GPU decoder for one live device and decoded output format. */
	struct BCDecoder {
		wgpu::Device device;
		wgpu::TextureFormat format;
		wgpu::RenderPipeline impl;
		wgpu::Sampler sampler;
	};

	struct Resource {
		/** @brief Original blocks and GPU decode state for transparent BC emulation. */
		struct BCStorage {
			/// @brief Exact original block bytes, arranged as padded mip/slice rows.
			wgpu::Buffer blocks;
			/// @brief Public compressed format, independent of the sampled texture format.
			wgpu::TextureFormat format = wgpu::TextureFormat::Undefined;
			/// @brief Empty for native BC sampling; otherwise decodes texels on the GPU.
			std::shared_ptr<BCDecoder> decoder;
		};
		std::variant<wgpu::Buffer, wgpu::Texture> impl;
		/// The owning device's failure latch, so Map() can fail instead of blocking on a
		/// device that already reported that the work referencing this resource was rejected.
		std::shared_ptr<DeviceError> errors;
		/// @brief Empty for ordinary resources; preserves exact BC bytes for readback.
		BCStorage bc;
		/// @brief Creation default used only by attachment ClearDefault operations.
		TextureClearValue default_clear_value{};
	};

	struct View {
		struct Buffer {
			wgpu::Buffer impl;
			std::size_t offset;
			std::size_t size;
		};

		std::variant<Buffer, wgpu::TextureView> impl;
	};

	struct Sampler {
		wgpu::Sampler impl;
	};

	struct Pipeline {
		struct ConstantRange {
			std::uint32_t abi_slot;
			std::uint32_t abi_space;
			std::uint32_t offset;
			std::uint32_t size;
			std::uint32_t binding;
		};

		/// @brief Shares the existing device state without another allocation.
		std::shared_ptr<DeviceError> errors;
		wgpu::Device device;
		std::vector<wgpu::BindGroupLayout> bind_group_layouts;
		std::vector<pipeline::BindingMetadata> bindings;
		/// @brief Bindings the shader actually uses, as (space, slot) pairs.
		std::vector<std::pair<std::uint32_t, std::uint32_t>> active_bindings;
		std::vector<ConstantRange> constant_ranges;
		std::uint32_t constant_group;
		bool native_immediates;
		std::variant<
			std::monostate,
			wgpu::RenderPipeline,
			wgpu::ComputePipeline
		> impl;
	};

	struct PipelineResourceGroup {
		struct DynamicBuffer {
			/// @brief Entry the buffer occupies in the group, absent when the binding is inactive.
			std::optional<std::size_t> entry;
			/// @brief Binding slot the dynamic buffer belongs to.
			std::uint32_t slot;
			std::uint64_t base_offset;
			std::uint64_t size;
			std::uint64_t capacity;
		};

		std::uint32_t space;
		/// @brief Coordinates fallback bind-group creation with this device's other users.
		std::shared_ptr<DeviceError> errors;
		wgpu::Device device;
		wgpu::BindGroupLayout layout;
		std::vector<wgpu::BindGroupEntry> entries;
		std::vector<DynamicBuffer> dynamic_buffers;
		wgpu::BindGroup impl;
	};

} // namespace fyuu_rhi::webgpu::data
