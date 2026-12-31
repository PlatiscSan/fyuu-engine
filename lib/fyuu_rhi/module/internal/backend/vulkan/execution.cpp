module;
#include <version>
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)
#if defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)

module fyuu_rhi:vulkan_execution;
#if !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif
import :execution;
import :execution_dispatching;
#if !defined(FYUU_RHI_MEASURE_STORAGE)
import :logical_device_dispatching;
#endif
import :vulkan_logical_device;
import :vulkan_pipeline;
import :vulkan_resource;

namespace fyuu_rhi::vulkan {
	using CommandScheduler = LogicalDevice;

	[[nodiscard]] bool operator==(CommandScheduler const& lhs, CommandScheduler const& rhs) noexcept;

	/** @brief Owns the native Vulkan objects bound to one command graph. */
	struct CommandExecutionBindings {
		std::vector<Resource> resources;
		std::vector<View> views;
		std::vector<Pipeline> pipelines;
		std::vector<ResourceGroup> resource_groups;
		std::vector<execution::PlatformHandle> presentation_targets;
	};
} // namespace fyuu_rhi::vulkan

#if !defined(FYUU_RHI_MEASURE_STORAGE)
namespace fyuu_rhi {
	template <> struct CreateScheduler<vulkan::LogicalDevice> {
		vulkan::LogicalDevice const& logical_device;

		[[nodiscard]] vulkan::CommandScheduler operator()() const;
	};

	template <>
	struct EnqueueOperation<vulkan::CommandScheduler, vulkan::CommandExecutionBindings> {
		void operator()(
		    execution::details::IOperation* op,
		    vulkan::CommandScheduler const& scheduler,
		    vulkan::CommandExecutionBindings const& bindings,
		    std::span<execution::details::ExecutionBatch const> batches,
		    std::optional<execution::ReadbackOutput> const& output
		) const;
	};

	template <> struct AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::Resource> {
		vulkan::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, vulkan::Resource const& resource) const;
	};

	template <> struct AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::View> {
		vulkan::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, vulkan::View const& view) const;
	};

	template <> struct AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::Pipeline> {
		vulkan::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, vulkan::Pipeline const& pipeline) const;
	};

	template <>
	struct AppendCommandBinding<vulkan::CommandExecutionBindings, vulkan::ResourceGroup> {
		vulkan::CommandExecutionBindings& bindings;

		void operator()(std::size_t index, vulkan::ResourceGroup const& group) const;
	};
} // namespace fyuu_rhi
#endif // !defined(FYUU_RHI_MEASURE_STORAGE)
#endif // !defined(__EMSCRIPTEN__) && !defined(__APPLE__)
