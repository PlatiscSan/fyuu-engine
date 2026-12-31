module;
#if defined(__APPLE__)
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)
#endif // defined(__APPLE__)

module fyuu_rhi:metal_execution;
#if defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :execution;
import :execution_dispatching;
import :metal_logical_device;
import :metal_pipeline;
import :metal_resource;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :logical_device_dispatching;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)

namespace fyuu_rhi::metal {
	using CommandScheduler = LogicalDevice;
	[[nodiscard]] bool operator==(
	    CommandScheduler const& lhs,
	    CommandScheduler const& rhs
	) noexcept;

	struct CommandExecutionBindings {
		std::vector<Resource> resources;
		std::vector<View> views;
		std::vector<Pipeline> pipelines;
		std::vector<ResourceGroup> resource_groups;
		std::vector<execution::PlatformHandle> presentation_targets;
	};
} // namespace fyuu_rhi::metal

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateScheduler<metal::LogicalDevice> {
		metal::LogicalDevice const& logical_device;
		[[nodiscard]] metal::CommandScheduler operator()() const;
	};
	template <> struct AppendCommandBinding<metal::CommandExecutionBindings, metal::Resource> {
		metal::CommandExecutionBindings& bindings;
		void operator()(std::size_t index, metal::Resource const& object) const;
	};
	template <> struct AppendCommandBinding<metal::CommandExecutionBindings, metal::View> {
		metal::CommandExecutionBindings& bindings;
		void operator()(std::size_t index, metal::View const& object) const;
	};
	template <> struct AppendCommandBinding<metal::CommandExecutionBindings, metal::Pipeline> {
		metal::CommandExecutionBindings& bindings;
		void operator()(std::size_t index, metal::Pipeline const& object) const;
	};
	template <> struct AppendCommandBinding<metal::CommandExecutionBindings, metal::ResourceGroup> {
		metal::CommandExecutionBindings& bindings;
		void operator()(std::size_t index, metal::ResourceGroup const& object) const;
	};
	template <> struct EnqueueOperation<metal::CommandScheduler, metal::CommandExecutionBindings> {
		void operator()(
		    execution::details::IOperation* op,
		    metal::CommandScheduler const& scheduler,
		    metal::CommandExecutionBindings const& bindings,
		    std::span<execution::details::ExecutionBatch const> batches,
		    std::optional<execution::ReadbackOutput> const& output
		) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // defined(__APPLE__)
