module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cstring>

#include <limits>

#include <cstdint>
#include <initializer_list>

#include <array>

#include <atomic>

#include <optional>

#include <span>
#endif
#include <boost/scope/unique_resource.hpp>
#include <boost/scope/scope_exit.hpp>
module fyuu_engine:render_normals;
import :render_geometry_input;
import :world_recording;
import :geometry;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	/** @brief Releases an unpublished normal-cache claim by resolving its geometry ID. */
	struct NormalCacheDeleter {
		void operator()(
		    std::pair<std::uint64_t, std::uint64_t> const& owners
		) const noexcept {
			if (owners.first != 0) {
				auto registry = world::LockRegistry(owners.first);
				if (auto* entry = registry ? registry->FindGeometry(owners.second) : nullptr) {
					auto expected = static_cast<unsigned char>(1);
					entry->normal_state.compare_exchange_strong(
					    expected,
					    0,
					    std::memory_order_release
					);
				}
			}
		}
	};
	/** @brief Claims cache publication and records its World and geometry identities. */
	inline std::pair<std::uint64_t, std::uint64_t> AcquireNormalCache(
	    std::uint64_t registry_id,
	    world::GeometryEntry* geometry
	) {
		auto state = static_cast<unsigned char>(0);
		if (!geometry->normal_state.compare_exchange_strong(
		        state,
		        1,
		        std::memory_order_acq_rel
		    )) {
			return {};
		}
		return {registry_id, geometry->entity};
	}
	/** @brief Owns a readback destination and a claim to publish one geometry cache. */
	struct NormalReadback {
		boost::scope::
		    unique_resource<std::pair<std::uint64_t, std::uint64_t>, NormalCacheDeleter>
		        owners;
		std::size_t resource = 0;
		std::size_t size;

		/** @brief Publishes GPU bytes only after graph completion; mapping never waits for a receiver. */
		void Publish(fyuu_rhi::execution::CommandGraphResources& resources) {
			auto buffer = resources.TakeResource(resource);
			std::vector<std::array<float, 3>> normals(size / sizeof(float[3]));
			{
				auto mapping = buffer.Map({0, size});
				std::memcpy(normals.data(), mapping.Read().data(), size);
			}
			auto registry = world::LockRegistry(owners.get().first);
			auto* geometry_pointer = registry ? registry->FindGeometry(owners.get().second) : nullptr;
			if (!geometry_pointer) {
				return;
			}
			auto& geometry = *geometry_pointer;
			geometry.ReadPayload([&](world::GeometryPayload& payload) {
				payload.model_normals =
				    world::GeometryBuffer<std::array<float, 3>>{std::move(normals)};
			});
			geometry.normal_state.store(2, std::memory_order_release);
			geometry.RecordAutomatically(owners.get().first);
		}
	};
	/** @brief Records normal generation, vertex copying and optional cache readback into the rendering graph.
	 * @note An in-progress cache never blocks a submission: its graph generates its own transient normals.
	 * The cache claimant resolves its geometry ID and publishes readback bytes on completion.
	 */
	inline fyuu_rhi::execution::CommandGraphBuilder::Node RecordGeometryNormals(
	    std::uint64_t registry_id,
	    world::GeometryEntry* entry,
	    fyuu_rhi::LogicalDevice& device,
	    fyuu_rhi::execution::CommandGraphBuilder& builder,
	    fyuu_rhi::execution::CommandGraphBuilder::Node previous,
	    std::size_t vertex,
	    fyuu_rhi::Resource const& input,
	    DrawRange const& range,
	    std::size_t normal_offset,
	    std::vector<std::pair<std::size_t, fyuu_rhi::Resource>>& buffers,
	    fyuu_rhi::Pipeline& pipeline,
	    std::size_t compute_pipeline,
	    std::vector<std::pair<std::size_t, fyuu_rhi::PipelineResourceGroup>>& groups,
	    std::vector<NormalReadback>& readbacks
	) {
		auto const triangles = range.index_count / 3;
		auto const position_offset = range.vertex_offsets[0];
		auto const normal_size = std::size_t(range.index_count) * sizeof(float[3]);
		if (normal_size > std::numeric_limits<std::uint32_t>::max() ||
		    position_offset > std::numeric_limits<std::uint32_t>::max() - normal_size) {
			throw std::length_error{"Geometry exceeds GPU normal generation buffer limits"};
		}
		NormalReadback cache{
		    .owners = {AcquireNormalCache(registry_id, entry), NormalCacheDeleter{}},
		    .size = normal_size
		};
		auto Flags = [](std::initializer_list<fyuu_rhi::ResourceFlagBits> bits) {
			fyuu_rhi::ResourceFlags flags;
			for (auto bit : bits) {
				flags.Add(bit);
			}
			return flags;
		};
		using enum fyuu_rhi::ResourceFlagBits;
		auto normal_buffer =
		    device.CreateBuffer(normal_size, Flags({DeviceLocal, StorageBuffer, StorageBinding, CopySRC}));
		fyuu_rhi::Resource readback;
		if (cache.owners.get().second) {
			readback = device.CreateBuffer(normal_size, Flags({DeviceReadback, CopyDST}));
		}
		using namespace fyuu_rhi::pipeline;
		if (!pipeline) {
			std::array modules{SlangPipelineProgramDescriptor::Module{
			    "fyuu_generate_face_normals",
			    R"(

				ByteAddressBuffer positions : register(t0, space0);
				RWByteAddressBuffer normals : register(u2, space0);

				struct Parameters { 
					uint first_triangle; 
					uint triangle_count;
					uint position_offset; 
				};

				[[vk::push_constant]] ConstantBuffer<Parameters> parameters;
				/** @brief Scale each edge independently before the cross product, preserving tiny triangles far from the model origin. */
				float3 edge_direction(float3 from, float3 to) {
					float3 edge = to - from;
					if (any(isinf(edge))) { 
						edge = to * 0.5 - from * 0.5; 
					}
					float scale = max(abs(edge.x), max(abs(edge.y), abs(edge.z)));
					return scale > 0.0 ? edge / scale : float3(0.0);
				}

				[shader("compute")]
				[numthreads(64, 1, 1)]
				void compute_main(uint3 thread : SV_DispatchThreadID) {
					uint triangle = parameters.first_triangle + thread.x;
					if (triangle >= parameters.triangle_count) { 
						return; 
					}
					/** @brief Geometry upload already expands face corners into consecutive model-space positions. */
					uint3 corners = uint3(triangle * 3, triangle * 3 + 1, triangle * 3 + 2);
					float3 p0 = asfloat(positions.Load3(parameters.position_offset + corners.x * 12));
					float3 p1 = asfloat(positions.Load3(parameters.position_offset + corners.y * 12));
					float3 p2 = asfloat(positions.Load3(parameters.position_offset + corners.z * 12));
					float3 a = edge_direction(p0, p1);
					float3 b = edge_direction(p0, p2);
					float3 value = cross(a, b);
					float magnitude = max(abs(value.x), max(abs(value.y), abs(value.z)));
					float3 normal = float3(0.0);
					if (magnitude > 0.0) { 
						normal = normalize(value / magnitude); 
					}
					/** @brief Retain three independent face corners so strips and fans do not smooth hard edges. */
					for (uint corner = 0; corner < 3; ++corner) {
						normals.Store3((triangle * 3 + corner) * 12, asuint(normal));
					}
				}
				)"
			}};
			std::array entries{
			    SlangPipelineProgramDescriptor::EntryPoint{"compute_main", Stage::Compute}
			};
			ComputePipelineDescriptor descriptor;
			descriptor.program.modules = modules;
			descriptor.program.entry_points = entries;
			pipeline = device.CreateComputePipeline(descriptor);
		}
		std::array bindings{
		    ResourceBinding{0, 0, BindingValue::FromBuffer(input)},
		    ResourceBinding{2, 0, BindingValue::FromBuffer(normal_buffer)}
		};
		auto group = pipeline.CreatePipelineResourceGroup(0, bindings);
		using namespace fyuu_rhi::execution;
		auto const normal = builder.RegisterResource();
		auto const destination =
		    cache.owners.get().second ? std::optional{builder.RegisterResource()} : std::nullopt;
		auto const resource_group = builder.RegisterResourceGroup();
		/** @brief Read the uploaded draw positions directly; no second decode, index stream or input transfer is needed. */
		auto compute = builder.CreateNode(QueueType::Compute, previous);
		compute.Access({vertex, AccessMode::Read, ResourceUsage::Storage, {}})
		    .Access({normal, AccessMode::Write, ResourceUsage::Storage, {}})
		    .Record(BindPipeline{compute_pipeline})
		    .Record(BindResourceGroup{resource_group, 0, {}});
		/** @brief Split dispatches to respect the portable maximum of 65535 workgroups on one axis. */
		for (std::uint32_t first = 0; first < triangles;) {
			auto const count = std::min<std::uint32_t>(
			    static_cast<std::uint32_t>(triangles) - first,
			    65535u * 64u
			);
			std::array parameters{first, triangles, static_cast<std::uint32_t>(position_offset)};
			auto const bytes = std::as_bytes(std::span{parameters});
			compute.Record(
			           SetPipelineConstants{.data = {bytes.begin(), bytes.end()}}
			).Record(Dispatch{(count + 63u) / 64u, 1, 1});
			first += count;
		}
		auto copy = builder.CreateNode(QueueType::Transfer, compute);
		copy.DependsOn(previous)
		    .Access({normal, AccessMode::Read, ResourceUsage::CopySource, {}})
		    .Access({vertex, AccessMode::Write, ResourceUsage::CopyDestination, {}})
		    .Record(CopyBuffer{normal, vertex, 0, normal_offset, normal_size});
		if (destination) {
			copy.Access(
			        {*destination, AccessMode::Write, ResourceUsage::CopyDestination, {}}
			).Record(CopyBuffer{normal, *destination, 0, 0, normal_size});
			cache.resource = *destination;
			readbacks.push_back(std::move(cache));
			buffers.emplace_back(*destination, std::move(readback));
		}
		buffers.emplace_back(normal, std::move(normal_buffer));
		groups.emplace_back(resource_group, std::move(group));
		return copy;
	}
} // namespace fyuu_engine::rendering
