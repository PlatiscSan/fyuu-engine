module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>

#include <deque>

#include <functional>

#include <atomic>

#include <span>
#endif
#if defined(_WIN32)
#include <d3d12.h>
#endif
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <tbb/parallel_for.h>
#endif

module fyuu_rhi;
import :d3d12_command_scheduler;
import :d3d12_data;
import :execution;
import :resource;
import :view;
import :pipeline;
#if defined(__cpp_lib_modules)
import std;
#endif
#if defined(_WIN32) && !defined(__EMSCRIPTEN__)
namespace fyuu_rhi::execution {
	void D3d12CommandExecution::RecordBatches(
	    std::deque<Batch>& prepared,
	    ExecutionPlan const& plan,
	    std::span<std::reference_wrapper<d3d12::Resource> const> resources,
	    std::span<D3D12_RESOURCE_STATES const> stable_states,
	    std::span<std::reference_wrapper<d3d12::View> const> views,
	    std::span<std::reference_wrapper<d3d12::Pipeline> const> pipelines,
	    std::span<std::reference_wrapper<d3d12::PipelineResourceGroup> const> resource_groups,
	    StopTokenView stop_token,
	    std::atomic_bool& cancelled
	) const {
		tbb::parallel_for(std::size_t{0u}, prepared.size(), [&](std::size_t index) {
			RecordOneBatch(
			    index,
			    prepared,
			    plan,
			    resources,
			    stable_states,
			    views,
			    pipelines,
			    resource_groups,
			    stop_token,
			    cancelled
			);
		});
	}
	void D3d12CommandExecution::SubmitQueues(
	    std::deque<Batch>& prepared,
	    std::span<QueueSubmission> queue_submissions
	) const {
		tbb::parallel_for(std::size_t{0u}, queue_submissions.size(), [&](std::size_t index) {
			SubmitOneQueue(index, prepared, queue_submissions);
		});
	}
} // namespace fyuu_rhi::execution
#endif
