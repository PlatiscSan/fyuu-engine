module;
#include <version>
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)
#include <Windows.h>
#include <wrl.h>
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)

module fyuu_rhi:d3d12_execution;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :execution;
import :execution_dispatching;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :logical_device_dispatching;
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
import :d3d12_logical_device;
import :d3d12_pipeline;
import :d3d12_resource;

namespace fyuu_rhi::d3d12 {
	using CommandScheduler = LogicalDevice;

	/** @brief Owns the native DirectX 12 objects bound to one command graph. */
	struct CommandExecutionBindings {
		std::vector<Resource> resources;
		std::vector<View> views;
		std::vector<Pipeline> pipelines;
		std::vector<ResourceGroup> resource_groups;
		std::vector<execution::PlatformHandle> presentation_targets;
	};
} // namespace fyuu_rhi::d3d12

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateScheduler<d3d12::LogicalDevice> {
		d3d12::LogicalDevice const& logical_device;

		[[nodiscard]] d3d12::CommandScheduler operator()() const;
	};

	template <>
	struct EnqueueOperation<d3d12::CommandScheduler, d3d12::CommandExecutionBindings> {
		void operator()(
		    execution::details::IOperation* op,
		    d3d12::CommandScheduler const& scheduler,
		    d3d12::CommandExecutionBindings const& bindings,
		    std::span<execution::details::ExecutionBatch const> batches,
		    std::optional<execution::ReadbackOutput> const& output
		) const;
	};

	template <> struct AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::Resource> {
		d3d12::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, d3d12::Resource const& resource) const;
	};

	template <> struct AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::View> {
		d3d12::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, d3d12::View const& view) const;
	};

	template <> struct AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::Pipeline> {
		d3d12::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, d3d12::Pipeline const& pipeline) const;
	};

	template <> struct AppendCommandBinding<d3d12::CommandExecutionBindings, d3d12::ResourceGroup> {
		d3d12::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, d3d12::ResourceGroup const& group) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
