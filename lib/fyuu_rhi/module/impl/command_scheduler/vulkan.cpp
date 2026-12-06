module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>

#include <deque>
#include <vector>

#include <functional>

#include <cstdint>

#include <atomic>

#include <optional>

#include <span>
#endif
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__) && defined(FYUU_RHI_USE_VULKAN_HEADER)
#include <vulkan/vulkan_shared.hpp>
#endif
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#include <tbb/parallel_for.h>
#endif

module fyuu_rhi;
import :vulkan_command_scheduler;
import :vulkan_data;
import :execution;
import :resource;
import :view;
import :pipeline;
#if defined(__cpp_lib_modules)
import std;
#endif
#if !defined(__APPLE__) && !defined(__EMSCRIPTEN__)
#if !defined(FYUU_RHI_USE_VULKAN_HEADER)
import vulkan;
#endif
namespace fyuu_rhi::execution {
	void VulkanCommandExecution::RecordBatches(
	    std::span<PreparedBatch> prepared,
	    vulkan::CompletionToken& token,
	    ExecutionPlan const& plan,
	    std::deque<OwnershipBatch> const& ownership_batches,
	    std::span<std::uint32_t const> resource_anchors,
	    std::span<std::uint32_t const> resource_final_families,
	    std::span<vulkan::QueueIdentifier const> queue_identifiers,
	    std::span<std::reference_wrapper<vulkan::Resource> const> resources,
	    std::span<Metadata const> resource_metadata,
	    std::span<std::reference_wrapper<vulkan::View> const> views,
	    std::span<std::reference_wrapper<vulkan::Pipeline> const> pipelines,
	    std::span<std::reference_wrapper<vulkan::PipelineResourceGroup> const> resource_groups,
	    std::vector<Presentation>& presentation_works,
	    std::vector<bool> const& resource_had_anchor,
	    StopTokenView stop_token,
	    std::atomic_bool& cancelled
	) const {
		tbb::parallel_for(std::size_t{0u}, prepared.size(), [&](std::size_t index) {
			RecordOneBatch(
			    index,
			    prepared,
			    token,
			    plan,
			    ownership_batches,
			    resource_anchors,
			    resource_final_families,
			    queue_identifiers,
			    resources,
			    resource_metadata,
			    views,
			    pipelines,
			    resource_groups,
			    presentation_works,
			    resource_had_anchor,
			    stop_token,
			    cancelled
			);
		});
	}
	void VulkanCommandExecution::SubmitQueues(
	    std::span<PreparedBatch> prepared,
	    vulkan::CompletionToken& token,
	    ExecutionPlan const& plan,
	    std::span<std::vector<std::size_t> const> queue_batches,
	    std::span<std::vector<std::size_t> const> dependencies,
	    std::span<std::atomic<std::uint8_t>> submission_states,
	    std::span<std::optional<vulkan::QueueWorkToken>> committed_work,
	    vulkan::QueueReservationSession& reservation,
	    vulkan::QueueReservationSession& ownership_reservation
	) const {
		tbb::parallel_for(std::size_t{0u}, queue_batches.size(), [&](std::size_t index) {
			SubmitOneQueue(
			    index,
			    prepared,
			    token,
			    plan,
			    queue_batches,
			    dependencies,
			    submission_states,
			    committed_work,
			    reservation,
			    ownership_reservation
			);
		});
	}
} // namespace fyuu_rhi::execution
#endif
