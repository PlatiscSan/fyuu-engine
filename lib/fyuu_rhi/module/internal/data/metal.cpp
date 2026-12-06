module;
#if !defined(__EMSCRIPTEN__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <vector>

#include <cstdint>

#include <atomic>
#include <condition_variable>
#include <mutex>

#include <optional>
#include <variant>
#endif // !defined(__cpp_lib_modules)
#if defined(__APPLE__)
#include <Metal/Metal.hpp>
#endif // defined(__APPLE__)

#endif // !defined(__EMSCRIPTEN__)

module fyuu_rhi:metal_data;
#if !defined(__EMSCRIPTEN__)
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :cache;
import :log;
import :pipeline;
import :resource;

namespace fyuu_rhi::metal {

	struct Instance {
		/// @brief Diagnostics; declared first so it outlives every member that reports through it.
		fyuu_rhi::log::LoggerHandle log;
		/// @brief Cache; declared first so it outlives every member that uses it.
		cache::CacheHandle cache;
	};

	struct PhysicalDevice {
		/// @brief Diagnostics borrowed from the owning instance.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		NS::SharedPtr<MTL::Device> impl;
	};

	struct LogicalDevice {
		/// @brief Diagnostics borrowed from the owning instance; outlives the completion handlers.
		fyuu_rhi::log::Logger* log = nullptr;
		/// @brief Cache borrowed from the owning instance.
		cache::Cache* cache = nullptr;
		NS::SharedPtr<MTL::Device> impl;
	};

	/// Completion published by the command buffers' completed handlers.
	///
	/// Shared between the token and every handler the scheduler registers, so a handler
	/// can report completion without keeping the token (or its command buffers) alive.
	struct CompletionState {
		std::atomic_bool complete = false;
		std::atomic_bool stopped = false;
		std::mutex mutex;
		/// Wakes the completion wait: the completed handlers run on a Metal-owned thread,
		/// so a waiting thread cannot poll them itself and must be notified instead.
		std::condition_variable condition;
		std::exception_ptr error;
	};

	struct CompletionToken {
		/// Still owned by the token: status polling reads `status()` off these.
		std::vector<NS::SharedPtr<MTL::CommandBuffer>> command_buffers;
		std::shared_ptr<CompletionState> state;
	};

	struct CommandSchedulerContext {
		NS::SharedPtr<MTL::Device> device;
		NS::SharedPtr<MTL::CommandQueue> queue;
	};

	/// A buffer view is just a (buffer, offset, size) window; Metal binds buffers
	/// with an offset at encode time and has no separate buffer-view object.
	struct BufferView {
		NS::SharedPtr<MTL::Buffer> buffer;
		std::size_t offset;
		std::size_t size;
	};

	struct Resource {
		std::variant<NS::SharedPtr<MTL::Buffer>, NS::SharedPtr<MTL::Texture>> impl;
		/// @brief Creation default used only by attachment ClearDefault operations.
		TextureClearValue default_clear_value{};
	};

	/// A texture view is itself an MTL::Texture created from the parent texture.
	struct View {
		std::variant<BufferView, NS::SharedPtr<MTL::Texture>> impl;
	};

	struct Sampler {
		NS::SharedPtr<MTL::SamplerState> impl;
	};

	struct PipelineBinding {
		pipeline::BindingMetadata metadata;
		std::uint32_t resource_slot;
		std::uint32_t sampler_slot;
		std::uint32_t visibility;
	};

	struct Pipeline {
		struct ConstantRange {
			std::uint32_t abi_slot;
			std::uint32_t abi_space;
			std::uint32_t offset;
			std::uint32_t size;
			std::uint32_t visibility;
		};

		NS::SharedPtr<MTL::Device> device;
		std::variant<
			NS::SharedPtr<MTL::RenderPipelineState>,
			NS::SharedPtr<MTL::ComputePipelineState>
		> impl;
		NS::SharedPtr<MTL::DepthStencilState> depth_stencil;
		MTL::PrimitiveType primitive_type;
		MTL::Winding front_face;
		MTL::CullMode cull_mode;
		pipeline::DepthBiasState depth_bias;
		std::vector<PipelineBinding> bindings;
		std::vector<ConstantRange> constant_ranges;
	};

	struct PipelineResourceGroup {
		struct Binding {
			std::uint32_t resource_slot;
			std::uint32_t sampler_slot;
			std::uint32_t visibility;
			NS::SharedPtr<MTL::Buffer> buffer;
			std::size_t buffer_offset;
			std::size_t buffer_size;
			std::size_t buffer_capacity;
			bool dynamic_buffer;
			NS::SharedPtr<MTL::Texture> texture;
			NS::SharedPtr<MTL::SamplerState> sampler;
		};

		std::uint32_t space;
		std::vector<Binding> bindings;
	};

} // namespace fyuu_rhi::metal
#endif // defined(__APPLE__)
#endif // !defined(__EMSCRIPTEN__)
