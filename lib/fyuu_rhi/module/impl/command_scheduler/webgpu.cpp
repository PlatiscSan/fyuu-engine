module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>

#include <vector>

#include <functional>

#include <atomic>

#include <span>
#endif
#if !defined(__EMSCRIPTEN__)
#include <dawn/webgpu_cpp.h>
#endif
#if !defined(__EMSCRIPTEN__)
#include <tbb/parallel_for.h>
#endif

module fyuu_rhi;
import :webgpu_command_scheduler;
import :webgpu_data;
import :execution;
import :resource;
import :view;
import :pipeline;
#if defined(__cpp_lib_modules)
import std;
#endif
#if !defined(__EMSCRIPTEN__)
namespace fyuu_rhi::execution {
	void WebgpuCommandExecution::RecordBatches(
	    ExecutionPlan const& plan,
	    std::span<std::reference_wrapper<webgpu::Resource const> const> resources,
	    std::span<Resource const> bound_resources,
	    std::span<std::reference_wrapper<webgpu::View const> const> views,
	    std::span<std::reference_wrapper<webgpu::Pipeline const> const> pipelines,
	    std::span<std::reference_wrapper<webgpu::PipelineResourceGroup const> const>
	        resource_groups,
	    std::vector<webgpu::PresentationWork> const& presentations,
	    std::span<std::size_t const> presentation_offsets,
	    std::span<wgpu::CommandBuffer> command_buffers,
	    std::span<std::exception_ptr> recording_errors,
	    std::atomic_bool& cancelled,
	    StopTokenView stop_token
	) const {
		tbb::parallel_for(std::size_t{0u}, plan.batches.size(), [&](std::size_t index) {
			RecordOneBatch(
			    index,
			    plan,
			    resources,
			    bound_resources,
			    views,
			    pipelines,
			    resource_groups,
			    presentations,
			    presentation_offsets,
			    command_buffers,
			    recording_errors,
			    cancelled,
			    stop_token
			);
		});
	}
} // namespace fyuu_rhi::execution
#endif
