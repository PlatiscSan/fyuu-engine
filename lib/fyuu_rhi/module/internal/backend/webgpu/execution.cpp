module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:webgpu_execution;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :execution;
import :execution_dispatching;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :logical_device_dispatching;
#endif
import :webgpu_logical_device;
import :webgpu_pipeline;
import :webgpu_resource;

namespace fyuu_rhi::webgpu {
	using CommandScheduler = LogicalDevice;

	[[nodiscard]] bool operator==(
	    CommandScheduler const& lhs,
	    CommandScheduler const& rhs
	) noexcept;

	/** @brief Owns the native WebGPU objects bound to one command graph. */
	struct CommandExecutionBindings {
		std::vector<Resource> resources;
		std::vector<View> views;
		std::vector<Pipeline> pipelines;
		std::vector<ResourceGroup> resource_groups;
		std::vector<execution::PlatformHandle> presentation_targets;
	};
} // namespace fyuu_rhi::webgpu

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateScheduler<webgpu::LogicalDevice> {
		webgpu::LogicalDevice const& logical_device;

		[[nodiscard]] webgpu::CommandScheduler operator()() const;
	};

	template <>
	struct EnqueueOperation<webgpu::CommandScheduler, webgpu::CommandExecutionBindings> {
		void operator()(
		    execution::details::IOperation* op,
		    webgpu::CommandScheduler const& scheduler,
		    webgpu::CommandExecutionBindings const& bindings,
		    std::span<execution::details::ExecutionBatch const> batches,
		    std::optional<execution::ReadbackOutput> const& output
		) const;
	};

	template <> struct AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::Resource> {
		webgpu::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, webgpu::Resource const& resource) const;
	};

	template <> struct AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::View> {
		webgpu::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, webgpu::View const& view) const;
	};

	template <> struct AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::Pipeline> {
		webgpu::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, webgpu::Pipeline const& pipeline) const;
	};

	template <>
	struct AppendCommandBinding<webgpu::CommandExecutionBindings, webgpu::ResourceGroup> {
		webgpu::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, webgpu::ResourceGroup const& group) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
