module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <limits>

#include <cstdint>

#include <optional>

#include <span>
#endif // !defined(__cpp_lib_modules)

module fyuu_rhi:pipeline_validation;
#if defined(__cpp_lib_modules)
import std;
#endif // defined(__cpp_lib_modules)
import :pipeline;

namespace fyuu_rhi {
	/** @brief A compute pipeline consumes the only entry in the program. */
	void ValidateComputePipeline(
	    pipeline::ComputePipelineDescriptor const& descriptor,
	    auto const& Reject
	) {
		auto const entries = descriptor.program.entry_points;
		if (entries.size() != 1 || entries.front().stage != pipeline::Stage::Compute) {
			Reject("A compute pipeline requires exactly one compute entry point");
		}
	}

	/** @brief Entry point indices in the order supplied to the shader compiler. */
	struct GraphicsStages {
		std::optional<std::size_t> vertex;
		std::optional<std::size_t> fragment;
		std::optional<std::size_t> hull;
		std::optional<std::size_t> domain;
		std::optional<std::size_t> geometry;
		std::optional<std::size_t> task;
		std::optional<std::size_t> mesh;
	};

	/** @brief Checks the vertex and mesh input paths before either backend compiles shaders. */
	[[nodiscard]] GraphicsStages ValidateGraphicsPipeline(
	    pipeline::GraphicsPipelineDescriptor const& descriptor,
	    auto const& Reject
	) {
		using pipeline::Stage;
		GraphicsStages stages{};
		auto const entries = descriptor.program.entry_points;
		for (std::size_t i = 0; i < entries.size(); ++i) {
			auto Assign = [&](auto& slot) {
				if (slot) {
					Reject("Graphics pipelines require unique graphics stages");
				}
				slot = i;
			};
			switch (entries[i].stage) {
				case Stage::Vertex:
					Assign(stages.vertex);
					break;
				case Stage::Fragment:
					Assign(stages.fragment);
					break;
				case Stage::Hull:
					Assign(stages.hull);
					break;
				case Stage::Domain:
					Assign(stages.domain);
					break;
				case Stage::Geometry:
					Assign(stages.geometry);
					break;
				case Stage::Task:
					Assign(stages.task);
					break;
				case Stage::Mesh:
					Assign(stages.mesh);
					break;
				default:
					Reject("Graphics pipelines require unique graphics stages");
			}
		}

		if (stages.mesh) {
			bool const vertex_stages =
			    stages.vertex || stages.hull || stages.domain || stages.geometry;
			bool const vertex_input = !descriptor.vertex.buffers.empty() ||
			    !descriptor.vertex.attributes.empty() || descriptor.primitive.strip_index_format;
			if (vertex_stages || vertex_input) {
				Reject(
				    "A mesh pipeline accepts only mesh, task and fragment stages and no vertex "
				    "input"
				);
			}
			return stages;
		}
		if (!stages.vertex || stages.task) {
			Reject("A graphics pipeline requires a vertex or mesh stage, and task requires mesh");
		}
		if (stages.hull.has_value() != stages.domain.has_value()) {
			Reject("Hull and domain stages must be provided together");
		}
		return stages;
	}

	/** @brief Variable record counts following the single ray generation record. */
	struct RayTracingShaderCounts {
		std::uint32_t miss;
		std::uint32_t hit;
		std::uint32_t callable;

		[[nodiscard]] std::uint64_t Total() const noexcept {
			return 1ull + miss + hit + callable;
		}
	};

	/** @brief Counts table records and checks every shader index used by a hit group. */
	[[nodiscard]] RayTracingShaderCounts ValidateRayTracingPipeline(
	    pipeline::RayTracingPipelineDescriptor const& descriptor,
	    auto const& Reject
	) {
		using Stage = pipeline::Stage;
		auto const entries = descriptor.program.entry_points;
		constexpr auto invalid_stages =
		    "A ray tracing pipeline requires one ray generation entry and only ray tracing stages";
		constexpr auto limit = std::numeric_limits<std::uint32_t>::max();
		if (entries.size() > limit || descriptor.hit_groups.size() > limit) {
			Reject("Too many ray tracing hit groups or shader stages");
		}
		RayTracingShaderCounts counts{
		    .hit = static_cast<std::uint32_t>(descriptor.hit_groups.size())
		};
		std::size_t ray_generation = 0;
		for (auto const& entry : entries) {
			if (entry.stage < Stage::RayGeneration || entry.stage > Stage::Callable) {
				Reject(invalid_stages);
			}
			ray_generation += entry.stage == Stage::RayGeneration;
			counts.miss += entry.stage == Stage::Miss;
			counts.callable += entry.stage == Stage::Callable;
		}
		if (ray_generation != 1) {
			Reject(invalid_stages);
		}
		if (counts.Total() > limit) {
			Reject("Too many ray tracing shader table records");
		}
		auto MatchesStage = [entries](auto const& index, Stage stage) {
			return !index || (*index < entries.size() && entries[*index].stage == stage);
		};
		for (auto const& group : descriptor.hit_groups) {
			if ((!group.closest_hit && !group.any_hit && !group.intersection) ||
			    !MatchesStage(group.closest_hit, Stage::ClosestHit) ||
			    !MatchesStage(group.any_hit, Stage::AnyHit) ||
			    !MatchesStage(group.intersection, Stage::Intersection)) {
				Reject("A ray tracing hit group requires valid shader entry indices");
			}
		}
		return counts;
	}

	/** @brief Placeholder alternative used when no native pipeline type is available. */
	struct DummyPipeline {};

	/** @brief Stateless builder returned for a placeholder pipeline. */
	struct DummyResourceGroupBuilder {};

	/** @brief Empty alternative on targets without a native resource group. */
	struct DummyResourceGroup {};
} // namespace fyuu_rhi
