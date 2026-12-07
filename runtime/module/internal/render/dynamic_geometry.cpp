module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <limits>

#include <cstdint>

#include <array>

#include <optional>
#include <variant>

#include <span>
#endif
module fyuu_engine:render_dynamic_geometry;
import :render_cache;
import :geometry_catalog;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	static_assert(
	    sizeof(SkinningInfluence) == 32 && sizeof(Matrix4) == 64 &&
	    sizeof(AnimationMorphVertex) == 28
	);
	/** @brief Uploads changed source ranges and expands draw corners on GPU; CPU staging dies after graph construction.
	 * @note Source and draw buffers remain GPU-owned. Serialized submissions reuse both without overwriting in-flight work.
	 * Dynamic buffers are pinned while their placement is alive because no CPU or disk backing copy exists.
	 */
	fyuu_rhi::execution::CommandGraphBuilder::Node Completion::PrepareDynamicGeometry(
	    world::GeometryEntry const* entry,
	    CachedGeometry& cached,
	    DynamicUpload& upload,
	    fyuu_rhi::execution::CommandGraphBuilder& builder,
	    std::size_t vertex,
	    std::vector<std::pair<std::size_t, fyuu_rhi::Resource>>& buffers,
	    std::vector<std::pair<std::size_t, fyuu_rhi::PipelineResourceGroup>>& groups
	) {
		using namespace fyuu_rhi::execution;
		auto const& geometry = *entry;
		auto const capacity = geometry.dynamic->index_capacity == 0 ?
		    geometry.dynamic->vertex_capacity :
		    geometry.dynamic->index_capacity;
		auto const source_count =
		    geometry.dynamic->index_capacity == 0 ? upload.vertices : upload.indices;
		auto const list = geometry.identity.topology == GeometryTopology::TriangleList;
		auto const corners = source_count < 3 ? 0 : (list ? source_count : (source_count - 2) * 3);
		auto const max_corners = list ? capacity : (capacity - 2) * 3;
		if (!cached.ready) {
			if (geometry.dynamic->gpu_started.exchange(true, std::memory_order_relaxed)) {
				throw std::logic_error{
				    "Dynamic GPU initialization or execution failed; recreate the placement"
				};
			}
			if (upload.updates.empty()) {
				throw std::logic_error{"Dynamic GPU contents were lost; recreate the placement"};
			}
			cached.range = {};
			cached.range.attributes = geometry.identity.attributes | 2u;
			std::size_t bytes = 0;
			for (std::size_t stream = 0; stream < world::GeometryWidths.size(); ++stream) {
				if ((cached.range.attributes & (1u << stream)) == 0) {
					continue;
				}
				cached.range.vertex_offsets[stream] = bytes;
				if (max_corners > (std::numeric_limits<std::uint32_t>::max() - bytes) /
				        world::GeometryWidths[stream]) {
					throw std::length_error{"Dynamic draw buffer exceeds GPU address range"};
				}
				bytes += max_corners * world::GeometryWidths[stream];
			}
			cached.index_offset = bytes;
			if (max_corners >
			    (std::numeric_limits<std::uint32_t>::max() - bytes) / sizeof(std::uint32_t)) {
				throw std::length_error{"Dynamic draw indices exceed GPU address range"};
			}
			bytes += max_corners * sizeof(std::uint32_t);
			fyuu_rhi::ResourceFlags flags;
			for (
			    auto bit :
			    {fyuu_rhi::ResourceFlagBits::DeviceLocal,
				 fyuu_rhi::ResourceFlagBits::StorageBuffer,
				 fyuu_rhi::ResourceFlagBits::StorageBinding,
				 fyuu_rhi::ResourceFlagBits::CopySRC,
				 fyuu_rhi::ResourceFlagBits::CopyDST,
				 fyuu_rhi::ResourceFlagBits::VertexBuffer,
				 fyuu_rhi::ResourceFlagBits::IndexBuffer}
			) {
				flags.Add(bit);
			}
			cached.buffer = cache->m_device.CreateBuffer(bytes, flags);
			flags.Remove(fyuu_rhi::ResourceFlagBits::StorageBinding);
			cached.dynamic_source = cache->m_device.CreateBuffer(geometry.dynamic->source_bytes, flags);
			cached.bytes = bytes + geometry.dynamic->source_bytes;
		}
		cached.range.index_count = static_cast<std::uint32_t>(corners);
		auto const source = builder.RegisterResource();
		this->bindings.back().dynamic_source = source;
		std::optional<CommandGraphBuilder::Node> transfer;
		if (!upload.updates.empty()) {
			constexpr auto padding = fyuu_rhi::Resource::MapOffsetAlignment - 1;
			std::size_t size = 0;
			for (auto const& update : upload.updates) {
				if (size > std::numeric_limits<std::size_t>::max() - padding ||
				    update.second.size() >
				        std::numeric_limits<std::size_t>::max() - ((size + padding) & ~padding)) {
					throw std::length_error{"Dynamic upload is too large"};
				}
				size = ((size + padding) & ~padding) + update.second.size();
			}
			fyuu_rhi::ResourceFlags flags;
			flags.Add(fyuu_rhi::ResourceFlagBits::HostVisible);
			flags.Add(fyuu_rhi::ResourceFlagBits::CopySRC);
			auto staging = cache->m_device.CreateBuffer(size, flags);
			auto const staging_slot = builder.RegisterResource();
			std::size_t offset = 0;
			for (auto const& [destination, bytes] : upload.updates) {
				/** @brief Follow the RHI mapping alignment while keeping destination vertex ranges tightly packed. */
				offset = (offset + padding) & ~padding;
				{
					auto mapping = staging.Map({offset, bytes.size()});
					mapping.Write(bytes);
				}
				/** @brief Ordered copy nodes preserve last-write-wins semantics for overlapping updates. */
				auto copy = transfer ? builder.CreateNode(QueueType::Transfer, *transfer) :
				                       builder.CreateNode(QueueType::Transfer);
				copy.Access({staging_slot, AccessMode::Read, ResourceUsage::CopySource, {}})
				    .Access({source, AccessMode::Write, ResourceUsage::CopyDestination, {}})
				    .Record(CopyBuffer{staging_slot, source, offset, destination, bytes.size()});
				transfer = copy;
				offset += bytes.size();
			}
			buffers.emplace_back(staging_slot, std::move(staging));
			/** @brief Host bytes are no longer needed once staging owns the complete upload. */
			decltype(upload.updates) retired = std::move(upload.updates);
		}
		auto const skinned = bool(upload.animation);
		auto const layout = std::size_t(skinned);
		auto& pipeline = cache->m_dynamic_pipeline[layout];
		auto& pipeline_slot = this->dynamic_pipeline[layout];
		std::optional<std::size_t> skin_slot;
		std::size_t palette_offset = 0;
		std::size_t morph_ranges_offset = 0, morph_deltas_offset = 0, morph_weights_offset = 0;
		if (skinned) {
			auto const& sample = this->animation_samples[upload.sample_index].second;
			auto const influences = upload.animation.GetInfluences();
			auto const ranges = upload.animation.GetMorphRanges();
			auto const deltas = upload.animation.GetMorphVertices();
			if (influences.size() >
			    std::numeric_limits<std::uint32_t>::max() / sizeof(SkinningInfluence)) {
				throw std::length_error{"Skin weights exceed GPU address range"};
			}
			std::size_t required = influences.size_bytes();
			auto Reserve = [&](std::size_t bytes) {
				if (bytes > std::numeric_limits<std::uint32_t>::max() - required) {
					throw std::length_error{"Deformation data exceeds GPU address range"};
				}
				auto offset = required;
				required += bytes;
				return offset;
			};
			if (!ranges.empty()) {
				morph_ranges_offset = Reserve(ranges.size_bytes());
				morph_deltas_offset = Reserve(deltas.size_bytes());
			}
			if (sample.matrices.empty()) {
				throw std::logic_error{"Skin palette is empty"};
			}
			palette_offset = Reserve(sample.matrices.size() * sizeof(Matrix4));
			morph_weights_offset = Reserve(sample.weights.size() * sizeof(float));
			if (!cached.skinning_source || cached.skinning_bytes != required) {
				fyuu_rhi::ResourceFlags flags;
				for (
				    auto bit :
				    {fyuu_rhi::ResourceFlagBits::DeviceLocal,
					 fyuu_rhi::ResourceFlagBits::StorageBuffer,
					 fyuu_rhi::ResourceFlagBits::CopyDST}
				) {
					flags.Add(bit);
				}
				cached.skinning_source = cache->m_device.CreateBuffer(required, flags);
				cached.bytes = cached.bytes - cached.skinning_bytes + required;
				cached.skinning_bytes = required;
				cached.animation_id = 0;
			}
			skin_slot = builder.RegisterResource();
			this->bindings.back().skinning_source = skin_slot;
			/** @brief Weights are immutable and uploaded once per binding; only background-prepared bone matrices change per submission. */
			auto UploadSkin = [&](std::span<std::byte const> bytes, std::size_t destination) {
				fyuu_rhi::ResourceFlags flags;
				flags.Add(fyuu_rhi::ResourceFlagBits::HostVisible);
				flags.Add(fyuu_rhi::ResourceFlagBits::CopySRC);
				auto staging = cache->m_device.CreateBuffer(bytes.size(), flags);
				{
					auto mapping = staging.Map({0, bytes.size()});
					mapping.Write(bytes);
				}
				auto const slot = builder.RegisterResource();
				auto copy = transfer ? builder.CreateNode(QueueType::Transfer, *transfer) :
				                       builder.CreateNode(QueueType::Transfer);
				copy.Access({slot, AccessMode::Read, ResourceUsage::CopySource, {}})
				    .Access({*skin_slot, AccessMode::Write, ResourceUsage::CopyDestination, {}})
				    .Record(CopyBuffer{slot, *skin_slot, 0, destination, bytes.size()});
				transfer = copy;
				buffers.emplace_back(slot, std::move(staging));
			};
			if (cached.animation_id != upload.animation.GetID()) {
				UploadSkin(std::as_bytes(influences), 0);
				if (!ranges.empty()) {
					UploadSkin(std::as_bytes(ranges), morph_ranges_offset);
					UploadSkin(std::as_bytes(deltas), morph_deltas_offset);
				}
			}
			UploadSkin(std::as_bytes(std::span{sample.matrices}), palette_offset);
			if (!sample.weights.empty()) {
				UploadSkin(std::as_bytes(std::span{sample.weights}), morph_weights_offset);
			}
		}
		if (cached.ready && !transfer && cached.animation_id == 0 && !skinned &&
		    cached.dynamic_vertices == upload.vertices &&
		    cached.dynamic_indices == upload.indices) {
			return builder.CreateNode(QueueType::Compute);
		}
		cached.animation_id = skinned ? upload.animation.GetID() : 0;
		if (!skinned && cached.skinning_source) {
			cached.skinning_source = {};
			cached.bytes -= cached.skinning_bytes;
			cached.skinning_bytes = 0;
		}
		cached.dynamic_vertices = upload.vertices;
		cached.dynamic_indices = upload.indices;
		using namespace fyuu_rhi::pipeline;
		if (!pipeline) {
			std::array modules{SlangPipelineProgramDescriptor::Module{"fyuu_dynamic_geometry", R"(
            [[vk::binding(0, 0)]] ByteAddressBuffer source : register(t0, space0);
            [[vk::binding(2, 0)]] RWByteAddressBuffer destination : register(u2, space0);
            #if FYUU_SKINNED
            [[vk::binding(4, 0)]] ByteAddressBuffer skin : register(t4, space0);
            #endif
			struct Parameters {
			    uint vertices; uint corners; uint topology; uint indexed; uint source_index; uint destination_index;
			    uint sp; uint sn; uint su; uint sc; uint st; uint ss;
			    uint dp; uint dn; uint du; uint dc; uint dt; uint ds;
			    uint attributes; uint first_corner; uint palette_offset;
                uint morph_ranges; uint morph_deltas; uint morph_weights;
			};
			[[vk::push_constant]] ConstantBuffer<Parameters> p;
			uint3 triangle_indices(uint triangle) {
			    uint3 result;
			    if (p.topology == 0) { result = uint3(triangle * 3, triangle * 3 + 1, triangle * 3 + 2); }
			    else if (p.topology == 1) { result = (triangle & 1) == 0 ? uint3(triangle, triangle + 1, triangle + 2) : uint3(triangle + 1, triangle, triangle + 2); }
			    else { result = uint3(0, triangle + 1, triangle + 2); }
			    if (p.indexed != 0) { result = uint3(source.Load(p.source_index + result.x * 4), source.Load(p.source_index + result.y * 4), source.Load(p.source_index + result.z * 4)); }
			    return result;
			}
			float3 edge_direction(float3 from, float3 to) {
			    float3 edge = to - from;
			    if (any(isinf(edge))) { edge = to * 0.5 - from * 0.5; }
			    float scale = max(abs(edge.x), max(abs(edge.y), abs(edge.z)));
			    return scale > 0.0 ? edge / scale : float3(0.0);
			}

            #if FYUU_SKINNED
            /** @brief Sparse model-space morphs are blended before the existing bone palette transforms the vertex. */
            float3 morph_position(uint vertex) {
                float3 delta = float3(0.0);
                if (p.morph_ranges != 0) {
                    uint2 range = skin.Load2(p.morph_ranges + vertex * 8);
                    for (uint entry = 0; entry < range.y; ++entry) {
                        uint offset = p.morph_deltas + (range.x + entry) * 28;
                        float weight = asfloat(skin.Load(p.morph_weights + skin.Load(offset) * 4));
                        delta += asfloat(skin.Load3(offset + 8)) * weight;
                    }
                }
                return delta;
            }
            float2 morph_uv(uint vertex) {
                float2 delta = float2(0.0);
                if (p.morph_ranges != 0) {
                    uint2 range = skin.Load2(p.morph_ranges + vertex * 8);
                    for (uint entry = 0; entry < range.y; ++entry) {
                        uint offset = p.morph_deltas + (range.x + entry) * 28;
                        float weight = asfloat(skin.Load(p.morph_weights + skin.Load(offset) * 4));
                        delta += asfloat(skin.Load2(offset + 20)) * weight;
                    }
                }
                return delta;
            }
            /** @brief Blend explicit row-major joint matrices; no vertex transformation is performed by the CPU. */
            float4x4 skin_matrix(uint index) {
                uint4 joints = skin.Load4(index * 32);
                float4 weights = asfloat(skin.Load4(index * 32 + 16));
                float4 rows[4];
                for (uint row = 0; row < 4; ++row) {
                    rows[row] = float4(0.0);
                    for (uint lane = 0; lane < 4; ++lane) {
                        rows[row] += asfloat(skin.Load4(p.palette_offset + joints[lane] * 64 + row * 16)) * weights[lane];
                    }
                }
                return float4x4(rows[0], rows[1], rows[2], rows[3]);
            }
            float3 skin_normal(float3 normal, float4x4 matrix) {
                float3 a = float3(matrix[0][0], matrix[1][0], matrix[2][0]);
                float3 b = float3(matrix[0][1], matrix[1][1], matrix[2][1]);
                float3 c = float3(matrix[0][2], matrix[1][2], matrix[2][2]);
                float determinant = dot(a, cross(b, c));
                float3 value = determinant != 0.0 ? (cross(b, c) * normal.x + cross(c, a) * normal.y + cross(a, b) * normal.z) / determinant : float3(0.0);
                return dot(value, value) > 0.0 ? normalize(value) : float3(0.0);
            }
            #endif
            float3 position_at(uint index) {
                float3 value = asfloat(source.Load3(p.sp + index * 12));
                #if FYUU_SKINNED
                value = mul(skin_matrix(index), float4(value + morph_position(index), 1.0)).xyz;
                #endif
                return value;
            }

			[shader("compute")]
			[numthreads(64, 1, 1)]
			void compute_main(uint3 thread : SV_DispatchThreadID) {
			    uint corner = p.first_corner + thread.x;
			    if (corner >= p.corners) { return; }
			    uint3 indices = triangle_indices(corner / 3);
			    bool valid = all(indices < p.vertices);
			    uint index = indices[corner % 3];
			    uint3 position = uint3(0);
			    float3 normal = float3(0.0);
			    if (valid) {
			        position = asuint(position_at(index));
			        if ((p.attributes & 2) != 0) {
                        normal = asfloat(source.Load3(p.sn + index * 12));
                        #if FYUU_SKINNED
                        normal = skin_normal(normal, skin_matrix(index));
                        #endif
                    }
			        else {
			            float3 a = position_at(indices.x);
			            float3 b = position_at(indices.y);
			            float3 c = position_at(indices.z);
			            float3 cross_value = cross(edge_direction(a, b), edge_direction(a, c));
			            float magnitude = max(abs(cross_value.x), max(abs(cross_value.y), abs(cross_value.z)));
			            if (magnitude > 0.0) { normal = normalize(cross_value / magnitude); }
			        }
			    }
			    destination.Store3(p.dp + corner * 12, position);
			    destination.Store3(p.dn + corner * 12, asuint(normal));
                if ((p.attributes & 4) != 0) {
                    float2 uv = valid ? asfloat(source.Load2(p.su + index * 8)) : float2(0.0);
                    #if FYUU_SKINNED
                    if (valid) { uv += morph_uv(index); }
                    #endif
                    destination.Store2(p.du + corner * 8, asuint(uv));
                }
			    if ((p.attributes & 8) != 0) { destination.Store4(p.dc + corner * 16, valid ? source.Load4(p.sc + index * 16) : uint4(0)); }
			    if ((p.attributes & 16) != 0) {
                    float3 tangent = valid ? asfloat(source.Load3(p.st + index * 12)) : float3(0.0);
                    #if FYUU_SKINNED
                    if (valid) {
                        tangent = mul((float3x3)skin_matrix(index), tangent);
                        tangent -= normal * dot(normal, tangent);
                        tangent = dot(tangent, tangent) > 0.0 ? normalize(tangent) : float3(0.0);
                    }
                    #endif
                    destination.Store3(p.dt + corner * 12, asuint(tangent));
                }
			    if ((p.attributes & 32) != 0) {
                    float sign = valid ? asfloat(source.Load(p.ss + index * 4)) : 0.0;
                    #if FYUU_SKINNED
                    if (valid && determinant((float3x3)skin_matrix(index)) < 0.0) { sign = -sign; }
                    #endif
                    destination.Store(p.ds + corner * 4, asuint(sign));
                }
			    destination.Store(p.destination_index + corner * 4, corner);
			}
			)"}};
			std::array entries{
			    SlangPipelineProgramDescriptor::EntryPoint{"compute_main", Stage::Compute}
			};
			ComputePipelineDescriptor descriptor;
			descriptor.program.modules = modules;
			descriptor.program.entry_points = entries;
			std::array macros{
			    SlangPipelineProgramDescriptor::Macro{"FYUU_SKINNED", skinned ? "1" : "0"}
			};
			descriptor.program.macros = macros;
			pipeline = cache->m_device.CreateComputePipeline(descriptor);
		}
		if (!pipeline_slot) {
			pipeline_slot = builder.RegisterPipeline();
		}
		std::vector resource_bindings{
		    ResourceBinding{0, 0, BindingValue::FromBuffer(cached.dynamic_source)},
		    ResourceBinding{2, 0, BindingValue::FromBuffer(cached.buffer)}
		};
		if (skinned) {
			resource_bindings.push_back(
			    ResourceBinding{4, 0, BindingValue::FromBuffer(cached.skinning_source)}
			);
		}
		auto group = pipeline.CreatePipelineResourceGroup(0, resource_bindings);
		auto const group_slot = builder.RegisterResourceGroup();
		auto compute = transfer ? builder.CreateNode(QueueType::Compute, *transfer) :
		                          builder.CreateNode(QueueType::Compute);
		compute.Access({source, AccessMode::Read, ResourceUsage::Storage, {}})
		    .Access({vertex, AccessMode::Write, ResourceUsage::Storage, {}})
		    .Record(BindPipeline{*pipeline_slot})
		    .Record(BindResourceGroup{group_slot, 0, {}});
		if (skin_slot) {
			compute.Access({*skin_slot, AccessMode::Read, ResourceUsage::Storage, {}});
		}
		/** @brief Exact scalar layout shared with the compute shader; stream offsets follow GeometryWidths. */
		struct Parameters {
			std::uint32_t vertices, corners, topology, indexed, source_index, destination_index;
			std::array<std::uint32_t, 6> source_offsets{};
			std::array<std::uint32_t, 6> destination_offsets{};
			std::uint32_t attributes = 0;
			std::uint32_t first_corner = 0;
			std::uint32_t palette_offset = 0;
			std::uint32_t morph_ranges = 0, morph_deltas = 0, morph_weights = 0;
		};
		static_assert(sizeof(Parameters) == 24 * sizeof(std::uint32_t));
		Parameters parameters{
		    static_cast<std::uint32_t>(upload.vertices),
		    static_cast<std::uint32_t>(corners),
		    static_cast<std::uint32_t>(geometry.identity.topology),
		    geometry.dynamic->index_capacity != 0 ? 1u : 0u,
		    static_cast<std::uint32_t>(geometry.dynamic->source_index_offset),
		    static_cast<std::uint32_t>(cached.index_offset)
		};
		for (std::size_t stream = 0; stream < 6; ++stream) {
			parameters.source_offsets[stream] =
			    static_cast<std::uint32_t>(geometry.dynamic->source_offsets[stream]);
			parameters.destination_offsets[stream] =
			    static_cast<std::uint32_t>(cached.range.vertex_offsets[stream]);
		}
		parameters.attributes = geometry.identity.attributes;
		parameters.palette_offset = static_cast<std::uint32_t>(palette_offset);
		parameters.morph_ranges = static_cast<std::uint32_t>(morph_ranges_offset);
		parameters.morph_deltas = static_cast<std::uint32_t>(morph_deltas_offset);
		parameters.morph_weights = static_cast<std::uint32_t>(morph_weights_offset);
		for (std::uint32_t first = 0; first < corners;) {
			auto const count =
			    std::min<std::uint32_t>(static_cast<std::uint32_t>(corners) - first, 65535u * 64u);
			parameters.first_corner = first;
			auto bytes = std::as_bytes(std::span{&parameters, 1});
			compute.Record(
			           SetPipelineConstants{.data = {bytes.begin(), bytes.end()}}
			).Record(Dispatch{(count + 63u) / 64u, 1, 1});
			first += count;
		}
		groups.emplace_back(group_slot, std::move(group));
		return compute;
	}
} // namespace fyuu_engine::rendering
