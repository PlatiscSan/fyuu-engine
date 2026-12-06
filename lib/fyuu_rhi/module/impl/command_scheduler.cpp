module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <stdexcept>
#include <variant>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :native_operations;
import :command_scheduler_dispatch;
import :command_scheduler_factory;
import :execution;
import :webgpu_command_scheduler;
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
import :metal_command_scheduler;
#endif // defined(__APPLE__)
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
import :d3d12_command_scheduler;
#endif // defined(_WIN32)
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
import :opengl_command_scheduler;
import :vulkan_data;
import :vulkan_command_scheduler;
#endif // !defined(__APPLE__)

namespace fyuu_rhi::execution {
	CompletionToken CommandGraphSubmission::Execute(StopTokenView stop_token) {
		if (!m_context) {
			throw std::runtime_error("Cannot execute commands with an empty scheduler");
		}
		Validate();
		return std::visit(
			[&]<class NativeCommandSchedulerContext>(
				NativeCommandSchedulerContext& native
			) {
				return ExecuteCommands(&native, CommandExecutionBindings{
				    m_context, m_plan, m_presentation_targets, m_resources, m_views,
				    m_samplers, m_pipelines, m_resource_groups, stop_token
				});
			},
			m_context->native
		);
	}

} // namespace fyuu_rhi::execution
