module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstdint>

#include <span>
#endif // !defined(__cpp_lib_modules)
export module fyuu_rhi:native_operations;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)

export namespace fyuu_rhi {
	class Resource;
	class View;
	class Sampler;
	class Pipeline;
	class PipelineResourceGroup;
	struct AccelerationStructureInstance;
	struct AccelerationStructureBuildResources;
	namespace pipeline {
		struct ResourceBinding;
	}
	namespace execution {
		class CompletionToken;
	}
} // namespace fyuu_rhi

namespace fyuu_rhi {
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
	namespace d3d12 {
		struct Pipeline;
		struct CommandSchedulerContext;
		struct LogicalDevice;
	}
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	namespace metal {
		struct Pipeline;
		struct CommandSchedulerContext;
	}
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	namespace vulkan {
		struct Pipeline;
		struct CommandSchedulerContext;
		struct LogicalDevice;
	}
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	namespace opengl {
		struct Pipeline;
		class CommandSchedulerContext;
	}
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	namespace webgpu {
		struct Pipeline;
		class CommandSchedulerContext;
	}
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
	/** @brief Materializes and validates one native pipeline space without exposing its inputs' storage. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    d3d12::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	/** @brief Materializes and validates one native pipeline space without exposing its inputs' storage. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    metal::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	/** @brief Materializes and validates one native pipeline space without exposing its inputs' storage. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    vulkan::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	/** @brief Materializes and validates one native pipeline space without exposing its inputs' storage. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    opengl::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	/** @brief Materializes and validates one native pipeline space without exposing its inputs' storage. */
	PipelineResourceGroup CreatePipelineResourceGroup(
	    webgpu::Pipeline* native, std::uint32_t space,
	    std::span<pipeline::ResourceBinding const> bindings
	);
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
	/** @brief Packs same-device BLAS instances and allocates their top-level acceleration structure. */
	AccelerationStructureBuildResources CreateTopLevelAccelerationStructure(
	    d3d12::LogicalDevice* logical_device,
	    std::span<AccelerationStructureInstance const> instances
	);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
	/** @brief Packs same-device BLAS instances and allocates their top-level acceleration structure. */
	AccelerationStructureBuildResources CreateTopLevelAccelerationStructure(
	    vulkan::LogicalDevice* logical_device,
	    std::span<AccelerationStructureInstance const> instances
	);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)

	namespace execution {
		struct CommandExecutionBindings;
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
		/** @brief Validates bound objects and records and submits a complete d3d12 graph. */
		CompletionToken ExecuteCommands(
		    d3d12::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
		);
#endif // defined(_WIN32) && !defined(__EMSCRIPTEN__)
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/** @brief Validates bound objects and records and submits a complete metal graph. */
		CompletionToken ExecuteCommands(
		    metal::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
		);
#endif // defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/** @brief Validates bound objects and records and submits a complete vulkan graph. */
		CompletionToken ExecuteCommands(
		    vulkan::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/** @brief Validates bound objects and records and submits a complete opengl graph. */
		CompletionToken ExecuteCommands(
		    opengl::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
		);
#endif // !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
		/** @brief Validates bound objects and records and submits a complete webgpu graph. */
		CompletionToken ExecuteCommands(
		    webgpu::CommandSchedulerContext* context, CommandExecutionBindings const& bindings
		);
	}
} // namespace fyuu_rhi
