module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <vector>

#include <algorithm>

#include <cmath>
#include <limits>

#include <cstdint>

#include <array>
#include <unordered_map>

#include <atomic>

#include <optional>
#include <variant>

#include <ranges>
#include <span>
#endif
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/unique_resource.hpp>
module fyuu_engine:render_graph;
import :render_cache;
import :render_dynamic_geometry;
import :render_pipelines;
import :render_transforms;
import :world_recording;
import fyuu_rhi;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::rendering {
	/** @brief Builds one graph using cached immutable geometry; only cache misses decode, upload or dispatch normals. */
	void Completion::Start() {
		using namespace fyuu_engine;
		using namespace fyuu_rhi::execution;
		/** @brief Renormalize ages on counter wrap while the submission pump exclusively owns the cache. */
		if (++cache->m_submission == 0) {
			for (auto& [geometry, cached] : cache->m_entries) {
				cached.last_use = 0;
			}
			cache->m_submission = 1;
		}
		for (auto const& instance : this->draws) {
			if (std::holds_alternative<MaterialMeshStage>(instance.material.geometry_stage)) {
				if (!cache->m_capabilities.mesh_shader ||
				    (!std::get<MaterialMeshStage>(instance.material.geometry_stage)
				          .task_entry.empty() &&
				     !cache->m_capabilities.task_shader)) {
					throw std::runtime_error{
					    "Selected device does not support the requested Mesh/Task material"
					};
				}
			}
		}
		/** @brief Pending input moves into this construction scope and does not remain in completed observers. */
		auto pending_scheduler = std::move(this->scheduler);
		auto geometry_sources = std::move(this->sources);
		auto draw_instances = std::move(this->draws);
		auto uploads = std::move(this->dynamic_uploads);
		auto render_views = std::move(this->views);
		auto builder = pending_scheduler.schedule();
		std::vector<std::pair<std::size_t, fyuu_rhi::Resource>> buffers;
		std::vector<std::pair<std::size_t, fyuu_rhi::PipelineResourceGroup>> transient_groups;
		std::vector<std::optional<CommandGraphBuilder::Node>> initialization;
		this->bindings.reserve(geometry_sources.size());
		initialization.reserve(geometry_sources.size());
		std::array<bool, 2> layouts{};
		for (auto const& source : geometry_sources) {
			auto const [registry_id, geometry_id] = source;
			auto registry = world::LockRegistry(registry_id);
			auto* geometry = registry ? registry->FindGeometry(geometry_id) : nullptr;
			if (!geometry) {
				throw std::logic_error{"Geometry source belongs to an inactive World"};
			}
			auto found = cache->m_entries.find(source);
			if (found == cache->m_entries.end()) {
				found = cache->m_entries.emplace(
				    source,
				    CachedGeometry{
				        .source = source,
				        .dynamic = geometry->dynamic != nullptr
				    }
				).first;
			}
			auto& cached = found->second;
			cached.last_use = cache->m_submission;
			auto const vertex = builder.RegisterResource();
			this->bindings.push_back({&cached, vertex, !cached.ready});
			std::optional<CommandGraphBuilder::Node> ready;
			if (geometry->dynamic) {
				auto found_upload =
				    std::ranges::find(uploads, source, &DynamicUpload::geometry);
				if (found_upload == uploads.end()) {
					throw std::logic_error{"Dynamic submission has no upload state"};
				}
				ready = this->PrepareDynamicGeometry(
				    geometry,
				    cached,
				    *found_upload,
				    builder,
				    vertex,
				    buffers,
				    transient_groups
				);
			} else if (!cached.ready) {
				std::vector<std::byte> data;
				std::vector<std::uint32_t> indices;
				cached.range = rendering::DecodeGeometry(*geometry, data, indices);
				constexpr auto padding = fyuu_rhi::Resource::MapOffsetAlignment - 1;
				if (data.size() > std::numeric_limits<std::size_t>::max() - padding) {
					throw std::length_error{"Geometry upload size overflows"};
				}
				cached.index_offset = (data.size() + padding) & ~padding;
				auto const index_bytes = std::as_bytes(std::span{indices});
				if (index_bytes.size() >
				    std::numeric_limits<std::size_t>::max() - cached.index_offset) {
					throw std::length_error{"Geometry indices exceed upload storage"};
				}
				auto const upload_bytes = cached.index_offset + index_bytes.size();
				/** @brief The upload ends at the indices; generated normals live in a GPU-only tail written before drawing. */
				auto gpu_bytes = upload_bytes;
				if (cached.range.generate_normals) {
					if (cached.range.index_count >
					    (std::numeric_limits<std::size_t>::max() - gpu_bytes) / sizeof(float[3])) {
						throw std::length_error{"Generated normals exceed GPU buffer storage"};
					}
					cached.range.vertex_offsets[1] = gpu_bytes;
					gpu_bytes += std::size_t(cached.range.index_count) * sizeof(float[3]);
				}
				fyuu_rhi::ResourceFlags upload_flags;
				upload_flags.Add(fyuu_rhi::ResourceFlagBits::HostVisible);
				upload_flags.Add(fyuu_rhi::ResourceFlagBits::CopySRC);
				fyuu_rhi::ResourceFlags vertex_flags;
				vertex_flags.Add(fyuu_rhi::ResourceFlagBits::DeviceLocal);
				vertex_flags.Add(fyuu_rhi::ResourceFlagBits::CopyDST);
				vertex_flags.Add(fyuu_rhi::ResourceFlagBits::VertexBuffer);
				vertex_flags.Add(fyuu_rhi::ResourceFlagBits::IndexBuffer);
				vertex_flags.Add(fyuu_rhi::ResourceFlagBits::StorageBuffer);
				auto upload = cache->m_device.CreateBuffer(upload_bytes, upload_flags);
				{
					auto mapping = upload.Map({0, data.size()});
					mapping.Write(data);
				}
				{
					auto mapping = upload.Map({cached.index_offset, index_bytes.size()});
					mapping.Write(index_bytes);
				}
				cached.buffer = cache->m_device.CreateBuffer(gpu_bytes, vertex_flags);
				cached.bytes = gpu_bytes;
				auto const source_buffer = builder.RegisterResource();
				auto transfer = builder.CreateNode(QueueType::Transfer);
				transfer.Access({source_buffer, AccessMode::Read, ResourceUsage::CopySource, {}})
				    .Access({vertex, AccessMode::Write, ResourceUsage::CopyDestination, {}})
				    .Record(CopyBuffer{source_buffer, vertex, 0, 0, upload_bytes});
				buffers.emplace_back(source_buffer, std::move(upload));
				ready = transfer;
				if (cached.range.generate_normals) {
					if (!this->normal_pipeline) {
						this->normal_pipeline = builder.RegisterPipeline();
					}
					ready = rendering::RecordGeometryNormals(
					    registry.registry->id,
					    geometry,
					    cache->m_device,
					    builder,
					    transfer,
					    vertex,
					    cached.buffer,
					    cached.range,
					    cached.range.vertex_offsets[1],
					    buffers,
					    cache->m_normal_pipeline,
					    *this->normal_pipeline,
					    transient_groups,
					    this->normal_readbacks
					);
				}
			}
			geometry->RecordAutomatically(registry.registry->id);

			initialization.push_back(ready);
		}
		/** @brief Material snapshots outlive placements; prepare each distinct definition and target format once per graph. */
		for (auto const& instance : draw_instances) {
			auto& binding = this->bindings[instance.geometry];
			binding.usage = binding.usage |
			    (std::holds_alternative<MaterialMeshStage>(instance.material.geometry_stage) ?
				     ResourceUsage::Storage :
				     ResourceUsage::VertexBuffer | ResourceUsage::IndexBuffer);
			auto const& range = binding.geometry->range;
			if (!instance.material) {
				layouts[(range.attributes & (1u << 3)) != 0] = true;
				continue;
			}
			if (std::holds_alternative<MaterialMeshStage>(instance.material.geometry_stage)) {

				auto triangles = range.index_count / 3;
				auto width = std::get<MaterialMeshStage>(instance.material.geometry_stage)
				                 .triangles_per_group;
				if (width == 0 || (triangles / width + (triangles % width != 0)) > 65535) {
					throw std::length_error{"Mesh material exceeds the portable X workgroup limit"};
				}
			}
			for (auto input : instance.material.attributes) {
				auto index = static_cast<unsigned>(input);
				if (input != GeometryAttribute::Normal && !(range.attributes & (1u << index))) {
					throw std::invalid_argument{
					    "Geometry lacks an attribute required by its material"
					};
				}
			}
			for (auto const& ticket : this->tickets) {
				auto format = ticket.m_slot->output->descriptor.color_format;
				MaterialKey key{instance.material_hash, format};
				auto& material = CacheMaterial(
				    cache->m_materials,
				    cache->m_textures,
				    key,
				    instance.placement,
				    instance.material,
				    cache->m_submission
				);
				material.last_use = cache->m_submission;
				if (std::ranges::any_of(this->materials, [&](auto const& value) {
					    return value.cached == &material;
				    })) {
					continue;
				}
				this->materials.push_back(PrepareMaterial(
				    material,
				    cache->m_device,
				    format,
				    cache->m_textures,
				    this->materials,
				    this->textures,
				    builder,
				    buffers,
				    initialization
				));
			}
		}
		/** @brief Upload a layout once and retain resource groups with the geometry instead of recreating native heaps every frame. */
		for (auto const& instance : draw_instances) {
			if (std::holds_alternative<MaterialVertexStage>(instance.material.geometry_stage)) {
				continue;
			}
			auto& binding = this->bindings[instance.geometry];
			auto& geometry = *binding.geometry;
			if (!binding.mesh_layout) {
				binding.mesh_layout = builder.RegisterResource();
				if (!geometry.mesh_layout) {
					fyuu_rhi::ResourceFlags flags;
					flags.Add(fyuu_rhi::ResourceFlagBits::DeviceLocal);
					flags.Add(fyuu_rhi::ResourceFlagBits::CopyDST);
					flags.Add(fyuu_rhi::ResourceFlagBits::StorageBuffer);
					geometry.mesh_layout = cache->m_device.CreateBuffer(32, flags);
					geometry.bytes += 32;
				}
				if (!geometry.mesh_layout_ready) {
					std::array<std::uint32_t, 8> layout{};
					for (std::size_t i = 0; i < 7; ++i) {
						auto offset =
						    i == 6 ? geometry.index_offset : geometry.range.vertex_offsets[i];
						if (offset > std::numeric_limits<std::uint32_t>::max()) {
							throw std::length_error{
							    "Mesh geometry byte offsets exceed uint32 addressing"
							};
						}
						layout[i] = static_cast<std::uint32_t>(offset);
					}
					layout[7] = geometry.range.attributes | (1u << 1);
					fyuu_rhi::ResourceFlags flags;
					flags.Add(fyuu_rhi::ResourceFlagBits::HostVisible);
					flags.Add(fyuu_rhi::ResourceFlagBits::CopySRC);
					auto upload = cache->m_device.CreateBuffer(sizeof(layout), flags);
					{
						auto mapping = upload.Map({0, sizeof(layout)});
						mapping.Write(std::as_bytes(std::span{layout}));
					}
					auto source = builder.RegisterResource();
					auto transfer = builder.CreateNode(QueueType::Transfer);
					transfer.Access({source, AccessMode::Read, ResourceUsage::CopySource, {}})
					    .Access(
					        {*binding.mesh_layout,
							 AccessMode::Write,
							 ResourceUsage::CopyDestination,
							 {}}
					    )
					    .Record(CopyBuffer{source, *binding.mesh_layout, 0, 0, sizeof(layout)});
					initialization.push_back(transfer);
					buffers.emplace_back(source, std::move(upload));
				}
			}
			for (auto const& material : this->materials) {
				if (!(material.cached->source == instance.material) ||
				    std::ranges::any_of(this->mesh_groups, [&](auto const& value) {
					    return value.material == material.cached && value.geometry == &geometry;
				    })) {
					continue;
				}
				auto found = std::ranges::find(
				    geometry.mesh_groups,
				    material.cached,
				    &CachedMeshGroup::material
				);
				if (found == geometry.mesh_groups.end()) {
					std::array mesh_bindings{
					    fyuu_rhi::pipeline::ResourceBinding{
					        0,
					        0,
					        fyuu_rhi::pipeline::BindingValue::FromBuffer(geometry.buffer)
					    },
					    fyuu_rhi::pipeline::ResourceBinding{
					        1,
					        0,
					        fyuu_rhi::pipeline::BindingValue::FromBuffer(
					            geometry.mesh_layout,
					            0,
					            32
					        )
					    }
					};
					geometry.mesh_groups.push_back(
					    {material.cached,
						 material.cached->pipeline->CreatePipelineResourceGroup(1, mesh_bindings)}
					);
					found = geometry.mesh_groups.end() - 1;
				}
				this->mesh_groups.push_back(
				    {&geometry,
					 material.cached,
					 static_cast<std::size_t>(found - geometry.mesh_groups.begin()),
					 builder.RegisterResourceGroup()}
				);
			}
		}
		auto& shadow_slot = this->shadow_color;
		auto& shadow_view_slot = this->shadow_color_view;
		auto& shadow_depth_slot = this->shadow_depth;
		auto& shadow_depth_view_slot = this->shadow_depth_view;
		auto& shadow = cache->m_shadow_color;
		auto& shadow_view = cache->m_shadow_color_view;
		auto& cached_shadow_depth = cache->m_shadow_depth;
		auto& cached_shadow_depth_view = cache->m_shadow_depth_view;
		auto& shadow_sampler = cache->m_shadow_sampler;
		Matrix4 world_to_shadow{};
		bool shadow_enabled = false;
		if (std::ranges::any_of(this->materials, [](auto const& material) {
			    return material.cached->receives_shadow;
		    })) {
			using enum fyuu_rhi::ResourceFlagBits;
			auto const& sun = this->direction_to_light;
			shadow_enabled = sun != Vector3{};
			auto const extent = shadow_enabled ? 1024u : 1u;
			/// Creation and the shadow pass clear must agree for the native fast-clear path.
			constexpr fyuu_rhi::ColorClearValue ShadowClear{1, 0, 0, 1};
			fyuu_rhi::ResourceFlags color_flags;
			for (auto bit : {DeviceLocal, Texture2D, TextureView2D, TextureViewAspectAll,
			                 Sample1, RenderAttachment, TextureBinding, R32Float}) {
				color_flags.Add(bit);
			}
			if (!shadow || shadow.GetTextureExtent().width != extent) {
				cache->m_shadow_ready = false;
				shadow_view = {};
				shadow = cache->m_device.CreateTexture(
				    extent,
				    extent,
				    1,
				    1,
				    color_flags,
				    ShadowClear
				);
			}
			if (!shadow_view) {
				shadow_view = shadow.CreateTextureView(0, 1, 0, 1, color_flags);
			}
			shadow_slot = builder.RegisterResource();
			shadow_view_slot = builder.RegisterView();
			Viewport const viewport{0, 0, float(extent), float(extent)};
			bool redraw = !cache->m_shadow_ready || !shadow_enabled;
			if (shadow_enabled) {
				auto eye = render_views.front().camera_position;
				for (std::size_t axis = 0; axis < eye.size(); ++axis) {
					eye[axis] += sun[axis] * 60.0f;
				}
				world_to_shadow = ViewProjection(
				    Camera{eye, this->directional_rotation, OrthographicProjection{64, .1f, 120}},
				    viewport
				);
				/** @brief Snap in light space to 2 m steps. X and Y advance by whole shadow texels. */
				world_to_shadow[3] = std::round(world_to_shadow[3] * 16) / 16;
				world_to_shadow[7] = std::round(world_to_shadow[7] * 16) / 16;
				world_to_shadow[11] = std::round(world_to_shadow[11] * 60) / 60;
				redraw |= world_to_shadow != cache->m_shadow_transform;
				std::size_t count = 0;
				if (!redraw) {
					for (auto const& instance : draw_instances) {
					auto const* geometry = this->bindings[instance.geometry].geometry;
						if (instance.material || geometry->range.index_count == 0) {
							continue;
						}
						auto const& source = geometry->source;
						if (geometry->dynamic || count == cache->m_shadow_casters.size() ||
						    cache->m_shadow_casters[count] != std::pair{source, instance.model}) {
							redraw = true;
							break;
						}
						++count;
					}
					redraw |= count != cache->m_shadow_casters.size();
				}
			}
			if (redraw) {
				cache->m_shadow_ready = false;
				cache->m_shadow_transform = world_to_shadow;
				cache->m_shadow_casters.clear();
				auto pass = builder.CreateNode(QueueType::Graphics);
				pass.Access({*shadow_slot, AccessMode::Write, ResourceUsage::ColorAttachment, {}});
				BeginRendering begin;
				begin.area = {0, 0, extent, extent};
				begin.colors = {{.resource = *shadow_slot, .view = *shadow_view_slot, .clear = ShadowClear}};
				if (shadow_enabled) {
					fyuu_rhi::ResourceFlags depth_flags;
					for (auto bit : {DeviceLocal, Texture2D, TextureView2D, TextureViewAspectAll,
					                 Sample1, RenderAttachment, D32Float}) {
						depth_flags.Add(bit);
					}
					if (!cached_shadow_depth) {
						cached_shadow_depth = cache->m_device.CreateTexture(extent, extent, 1, 1, depth_flags);
					}
					if (!cached_shadow_depth_view) {
						cached_shadow_depth_view = cached_shadow_depth.CreateTextureView(0, 1, 0, 1, depth_flags);
					}
					shadow_depth_slot = builder.RegisterResource();
					shadow_depth_view_slot = builder.RegisterView();
					pass.Access({*shadow_depth_slot, AccessMode::Write, ResourceUsage::DepthStencilAttachment, {}});
					begin.depth_stencil = DepthStencilAttachment{
					    .resource = *shadow_depth_slot,
					    .view = *shadow_depth_view_slot,
					    .depth_store = StoreOperation::Discard
					};
				}
				pass.Record(std::move(begin));
				if (shadow_enabled) {
					for (auto const& ready : initialization) {
						if (ready) {
							pass.DependsOn(*ready);
						}
					}
					if (!cache->m_shadow_pipeline) {
						cache->m_shadow_pipeline = CreateShadowPipeline(cache->m_device);
					}
					this->shadow_pipeline = builder.RegisterPipeline();
					pass.Record(viewport).Record(Scissor{0, 0, extent, extent})
					    .Record(BindPipeline{*this->shadow_pipeline});
					/** @brief Built-in opaque materials cast shadows; custom materials opt in as receivers. */
					for (auto const& instance : draw_instances) {
						if (instance.material) {
							continue;
						}
						auto const& binding = this->bindings[instance.geometry];
						auto const& range = binding.geometry->range;
						if (range.index_count == 0) {
							continue;
						}
						pass.Access({binding.resource, AccessMode::Read,
						             ResourceUsage::VertexBuffer | ResourceUsage::IndexBuffer, {}});
						cache->m_shadow_casters.emplace_back(binding.geometry->source, instance.model);
						auto const matrix = Multiply(world_to_shadow, instance.model);
						auto const bytes = std::as_bytes(std::span{matrix});
						pass.Record(BindVertexBuffer{binding.resource, 0, sizeof(float[3]), range.vertex_offsets[0]})
						    .Record(BindIndexBuffer{binding.resource, IndexType::Uint32, binding.geometry->index_offset})
						    .Record(SetPipelineConstants{.data = {bytes.begin(), bytes.end()}})
						    .Record(DrawIndexed{range.index_count, 1, range.first_index, 0, 0});
					}
				}
				pass.Record(EndRendering{});
				initialization.push_back(pass);
			}
			if (!shadow_sampler) {
				shadow_sampler = cache->m_device.CreateSampler({
				    .address_mode_u = fyuu_rhi::AddressMode::ClampToEdge,
				    .address_mode_v = fyuu_rhi::AddressMode::ClampToEdge,
				    .address_mode_w = fyuu_rhi::AddressMode::ClampToEdge,
				    .mag_filter = fyuu_rhi::FilterMode::Nearest,
				    .min_filter = fyuu_rhi::FilterMode::Nearest,
				    .mipmap_filter = fyuu_rhi::MipmapFilterMode::Nearest,
				    .max_lod = 0
				});
			}
		}
		std::optional<std::size_t> lighting_slot;
		fyuu_rhi::Resource lighting;
		std::vector<std::array<std::size_t, 2>> lighting_groups(this->tickets.size());
		if (layouts[0] || layouts[1] ||
		    std::ranges::any_of(this->materials, [](auto const& material) {
			    return material.cached->world_lighting;
		    })) {
			/** @brief One shared lighting block per submission, padded for constant-buffer binding. */
			std::array<float, 64> constants{};
			std::ranges::copy(this->hemisphere.sky_radiance, constants.begin());
			std::ranges::copy(this->hemisphere.ground_radiance, constants.begin() + 4);
			std::ranges::copy(this->direction_to_light, constants.begin() + 8);
			std::ranges::copy(this->directional_radiance, constants.begin() + 12);
			constants[11] = shadow_enabled ? 1.0f : 0.0f;
			std::ranges::copy(world_to_shadow, constants.begin() + 16);
			fyuu_rhi::ResourceFlags flags;
			flags.Add(fyuu_rhi::ResourceFlagBits::DeviceLocal);
			flags.Add(fyuu_rhi::ResourceFlagBits::UniformBuffer);
			flags.Add(fyuu_rhi::ResourceFlagBits::CopyDST);
			lighting = cache->m_device.CreateBuffer(sizeof(constants), flags);
			fyuu_rhi::ResourceFlags upload_flags;
			upload_flags.Add(fyuu_rhi::ResourceFlagBits::HostVisible);
			upload_flags.Add(fyuu_rhi::ResourceFlagBits::CopySRC);
			auto upload = cache->m_device.CreateBuffer(sizeof(constants), upload_flags);
			{
				auto mapping = upload.Map({0, sizeof(constants)});
				mapping.Write(std::as_bytes(std::span{constants}));
			}
			auto const source = builder.RegisterResource();
			lighting_slot = builder.RegisterResource();
			auto transfer = builder.CreateNode(QueueType::Transfer);
			transfer.Access({source, AccessMode::Read, ResourceUsage::CopySource, {}})
			    .Access({*lighting_slot, AccessMode::Write, ResourceUsage::CopyDestination, {}})
			    .Record(CopyBuffer{source, *lighting_slot, 0, 0, sizeof(constants)});
			initialization.push_back(transfer);
			buffers.emplace_back(source, std::move(upload));
			using namespace fyuu_rhi::pipeline;
			std::array lighting_bindings{
			    ResourceBinding{0, 0, BindingValue::FromBuffer(lighting)},
			    ResourceBinding{1, 0, BindingValue::FromView(shadow_view)},
			    ResourceBinding{2, 0, BindingValue::FromSampler(shadow_sampler)}
			};
			for (auto& material : this->materials) {
				if (material.cached->world_lighting) {
					auto const group = builder.RegisterResourceGroup();
					material.lighting_group = group;
					transient_groups.emplace_back(
					    group, material.cached->pipeline->CreatePipelineResourceGroup(
					        s_world_lighting_space,
					        std::span{lighting_bindings}.first(material.cached->receives_shadow ? 3 : 1)
					    )
					);
				}
			}
		}
		std::vector<CommandGraphBuilder::Node> previous;
		previous.reserve(this->tickets.size());
		for (auto& ticket : this->tickets) {
			PrepareFrame(cache->m_device, ticket, layouts);
			ticket.m_color = builder.RegisterResource();
			ticket.m_depth = builder.RegisterResource();
			ticket.m_color_view = builder.RegisterView();
			ticket.m_depth_view = builder.RegisterView();
			for (std::size_t layout = 0; layout < layouts.size(); ++layout) {
				if (layouts[layout]) {
					ticket.m_pipelines[layout] = builder.RegisterPipeline();
					auto const group = builder.RegisterResourceGroup();
					lighting_groups[previous.size()][layout] = group;
					using namespace fyuu_rhi::pipeline;
					std::array lighting_bindings{
					    ResourceBinding{0, 0, BindingValue::FromBuffer(lighting)}
					};
					transient_groups.emplace_back(
					    group,
					    ticket.m_frame->pipelines[layout].CreatePipelineResourceGroup(0, lighting_bindings)
					);
				}
			}
			auto const& descriptor = ticket.m_slot->output->descriptor;
			auto clear = builder.CreateNode();
			clear.Access({ticket.m_color, AccessMode::Write, ResourceUsage::ColorAttachment, {}})
			    .Access(
			        {ticket.m_depth, AccessMode::Write, ResourceUsage::DepthStencilAttachment, {}}
			    )
			    .Record(
			        BeginRendering{
			            .area = {0, 0, descriptor.width, descriptor.height},
			            .colors =
			                {{.resource = ticket.m_color,
							  .view = ticket.m_color_view,
							  .load = LoadOperation::ClearDefault,
							  .clear = {},
							  .resolve_resource = std::nullopt,
							  .resolve_view = std::nullopt}},
			            .depth_stencil =
			                DepthStencilAttachment{
			                    .resource = ticket.m_depth,
			                    .view = ticket.m_depth_view,
			                    .depth_load = LoadOperation::ClearDefault
			                }
			        }
			    )
			    .Record(EndRendering{});
			previous.push_back(clear);
		}
		for (auto const& item : render_views) {
			auto& ticket = this->tickets[item.ticket];
			auto const& viewport = item.viewport;
			auto const& view_projection = item.view_projection;
			auto draw = builder.CreateNode(QueueType::Graphics, previous[item.ticket]);
			for (auto const& dependency : initialization) {
				if (dependency) {
					draw.DependsOn(*dependency);
				}
			}
			auto const x = static_cast<std::int32_t>(std::floor(viewport.x));
			auto const y = static_cast<std::int32_t>(std::floor(viewport.y));
			auto const width =
			    static_cast<std::uint32_t>(std::ceil(double(viewport.x) + viewport.width) - x);
			auto const height =
			    static_cast<std::uint32_t>(std::ceil(double(viewport.y) + viewport.height) - y);
			draw.Access(
			        {ticket.m_color, AccessMode::ReadWrite, ResourceUsage::ColorAttachment, {}}
			).Access({ticket.m_depth, AccessMode::Write, ResourceUsage::DepthStencilAttachment, {}});
			if (shadow_slot) {
				draw.Access({*shadow_slot, AccessMode::Read, ResourceUsage::Sampled, {}});
			}
			if (lighting_slot) {
				draw.Access({*lighting_slot, AccessMode::Read, ResourceUsage::Uniform, {}});
			}
			for (auto const& binding : this->bindings) {
				draw.Access({binding.resource, AccessMode::Read, binding.usage, {}});
			}
			for (auto const& binding : this->bindings) {
				if (binding.mesh_layout) {
					draw.Access(
					    {*binding.mesh_layout, AccessMode::Read, ResourceUsage::Storage, {}}
					);
				}
			}
			draw.Record(
			        BeginRendering{
			            .area = {x, y, width, height},
			            .colors =
			                {{.resource = ticket.m_color,
							  .view = ticket.m_color_view,
							  .load = LoadOperation::Load,
							  .clear = {},
							  .resolve_resource = std::nullopt,
							  .resolve_view = std::nullopt}},
			            .depth_stencil =
			                DepthStencilAttachment{
			                    .resource = ticket.m_depth,
			                    .view = ticket.m_depth_view
			                }
			        }
			)
			    .Record(Viewport{viewport})
			    .Record(Scissor{x, y, width, height});
			{
				for (auto const& instance : draw_instances) {
					auto const& binding = this->bindings[instance.geometry];
					auto const& range = binding.geometry->range;
					auto const vertex = binding.resource;
					auto const color = (range.attributes & (1u << 3)) != 0;
					auto const layout = std::size_t(color);
					if (instance.material) {
						auto key = MaterialKey{
						    instance.material_hash,
						    ticket.m_slot->output->descriptor.color_format
						};
						auto* cached = FindMaterial(
						    cache->m_materials, key, instance.placement, instance.material
						);
						auto found = std::ranges::find(
						    this->materials,
						    cached,
						    &MaterialBinding::cached
						);
						draw.Record(BindPipeline{found->pipeline});
						if (found->lighting_group) {
							draw.Record(BindResourceGroup{*found->lighting_group, s_world_lighting_space, {}});
						}
						for (auto texture : found->textures) {
							draw.Access({texture, AccessMode::Read, ResourceUsage::Sampled, {}});
						}
						for (auto [space, group] : found->groups) {
							draw.Record(BindResourceGroup{group, space, {}});
						}
						if (std::holds_alternative<MaterialMeshStage>(
						        instance.material.geometry_stage
						    )) {
							auto group = std::ranges::find_if(
							    this->mesh_groups,
							    [&](auto const& value) {
								    return value.material == cached &&
								        value.geometry == binding.geometry;
							    }
							);
							draw.Record(BindResourceGroup{group->group, 1, {}});
						}
						if (std::holds_alternative<MaterialVertexStage>(
						        instance.material.geometry_stage
						    )) {
							constexpr std::array widths{12u, 12u, 8u, 16u, 12u, 4u};
							for (auto input : instance.material.attributes) {
								auto index = static_cast<std::uint32_t>(input);
								draw.Record(
								    BindVertexBuffer{
								        vertex,
								        index,
								        widths[index],
								        range.vertex_offsets[index]
								    }
								);
							}
						}
					} else {
						draw.Record(BindPipeline{*ticket.m_pipelines[layout]})
						    .Record(BindResourceGroup{lighting_groups[item.ticket][layout], 0, {}})
						    .Record(
						        BindVertexBuffer{
						            vertex,
						            0,
						            sizeof(float[3]),
						            range.vertex_offsets[0]
						        }
						    )
						    .Record(
						        BindVertexBuffer{
						            vertex,
						            1,
						            sizeof(float[3]),
						            range.vertex_offsets[1]
						        }
						    );
						if (color) {
							draw.Record(
							    BindVertexBuffer{
							        vertex,
							        3,
							        sizeof(float[4]),
							        range.vertex_offsets[3]
							    }
							);
						}
					}
					if (std::holds_alternative<MaterialVertexStage>(
					        instance.material.geometry_stage
					    )) {
						draw.Record(
						    BindIndexBuffer{
						        vertex,
						        IndexType::Uint32,
						        binding.geometry->index_offset
						    }
						);
					}
					/** @brief Keep MVP and three affine model rows within the portable 128-byte push-constant budget. */
					std::array<float, 28> constants;
					auto const mvp = Multiply(view_projection, instance.model);
					std::ranges::copy(mvp, constants.begin());
					std::ranges::copy(
					    std::span{instance.model}.first<12>(),
					    constants.begin() + 16
					);
					if (std::ranges::any_of(constants, [](float value) {
						    return !std::isfinite(value);
					    })) {
						throw std::overflow_error{
						    "Model-view-projection matrix contains a non-finite value"
						};
					}
					auto bytes = std::as_bytes(std::span{constants});
					SetPipelineConstants push{.data = {bytes.begin(), bytes.end()}};
					if (std::holds_alternative<MaterialVertexStage>(
					        instance.material.geometry_stage
					    )) {
						draw.Record(std::move(push))
						    .Record(DrawIndexed{range.index_count, 1, range.first_index, 0, 0});
					} else {
						auto const triangles_per_group =
						    std::get<MaterialMeshStage>(instance.material.geometry_stage)
						        .triangles_per_group;
						std::array info{
						    range.index_count,
						    range.first_index,
						    triangles_per_group,
						    range.attributes | (1u << 1)
						};
						auto extra = std::as_bytes(std::span{info});
						push.data.insert(push.data.end(), extra.begin(), extra.end());
						auto triangles = range.index_count / 3;
						if (triangles != 0) {
							draw.Record(std::move(push))
							    .Record(
							        DrawMeshTasks{
							            triangles / triangles_per_group +
							                (triangles % triangles_per_group != 0),
							            1,
							            1
							        }
							    );
						}
					}
				}
			}
			draw.Record(EndRendering{});
			previous[item.ticket] = draw;
		}
		for (auto const& view : render_views) {
			if (view.readback.empty()) {
				continue;
			}
			auto const& ticket = this->tickets[view.ticket];
			auto const& descriptor = ticket.m_slot->output->descriptor;
			/** @brief Apply RHI's portable row-pitch contract to the readback allocation. */
			auto const alignment = fyuu_rhi::TextureDataLayout::RowPitchAlignment;
			auto const pitch =
			    (std::size_t(descriptor.width) * 4 + alignment - 1) / alignment * alignment;
			if (pitch > std::numeric_limits<std::uint32_t>::max() ||
			    descriptor.height > std::numeric_limits<std::size_t>::max() / pitch) {
				throw std::length_error{"Output readback layout overflows"};
			}
			fyuu_rhi::ResourceFlags flags;
			flags.Add(fyuu_rhi::ResourceFlagBits::DeviceReadback);
			flags.Add(fyuu_rhi::ResourceFlagBits::CopyDST);
			auto buffer = cache->m_device.CreateBuffer(pitch * descriptor.height, flags);
			auto resource = builder.RegisterResource();
			auto copy = builder.CreateNode(QueueType::Transfer, previous[view.ticket]);
			copy.Access({ticket.m_color, AccessMode::Read, ResourceUsage::CopySource, {}})
			    .Access({resource, AccessMode::Write, ResourceUsage::CopyDestination, {}})
			    .Record(
			        CopyTextureToBuffer{
			            ticket.m_color,
			            resource,
			            {.width = descriptor.width, .height = descriptor.height},
			            {0, static_cast<std::uint32_t>(pitch), descriptor.height}
			        }
			    );
			previous[view.ticket] = copy;
			this->output_readbacks.push_back(
			    {resource, pitch, descriptor.width, descriptor.height, view.readback}
			);
			buffers.emplace_back(resource, std::move(buffer));
		}
		std::size_t presentation = 0;
		for (std::size_t i = 0; i < this->tickets.size(); ++i) {
			auto const& ticket = this->tickets[i];
			auto const& descriptor = ticket.m_slot->output->descriptor;
			if (descriptor.window) {
				builder.CreateNode(QueueType::Present, previous[i])
				    .Access({ticket.m_color, AccessMode::Read, ResourceUsage::PresentationSource, {}})
				    .Record(Present{ticket.m_color, presentation++, 3, descriptor.vertical_sync});
			}
		}
		auto operation = std::move(builder).connect(rendering::Receiver{this});
		for (auto& ticket : this->tickets) {
			operation.BindResource(ticket.m_color, std::move(ticket.m_frame->color));
			operation.BindResource(ticket.m_depth, std::move(ticket.m_frame->depth));
			operation.BindView(ticket.m_color_view, std::move(ticket.m_frame->color_view));
			operation.BindView(ticket.m_depth_view, std::move(ticket.m_frame->depth_view));
			for (std::size_t layout = 0; layout < ticket.m_pipelines.size(); ++layout) {
				if (ticket.m_pipelines[layout]) {
					operation.BindPipeline(
					    *ticket.m_pipelines[layout],
					    std::move(ticket.m_frame->pipelines[layout])
					);
				}
			}
			if (auto const& window = ticket.m_slot->output->descriptor.window) {
				operation.SetPresentationTarget(*window);
			}
		}
		for (auto const& binding : this->bindings) {
			operation.BindResource(binding.resource, std::move(binding.geometry->buffer));
			if (binding.mesh_layout) {
				operation.BindResource(
				    *binding.mesh_layout,
				    std::move(binding.geometry->mesh_layout)
				);
			}
			if (binding.skinning_source) {
				operation.BindResource(
				    *binding.skinning_source,
				    std::move(binding.geometry->skinning_source)
				);
			}
			if (binding.dynamic_source) {
				operation.BindResource(
				    *binding.dynamic_source,
				    std::move(binding.geometry->dynamic_source)
				);
			}
		}
		for (auto const& binding : this->mesh_groups) {
			operation.BindResourceGroup(
			    binding.group,
			    std::move(binding.geometry->mesh_groups[binding.cache_index].group)
			);
		}
		for (auto& material : this->materials) {
			if (material.owns_pipeline_slot) {
				operation.BindPipeline(material.pipeline, std::move(*material.cached->pipeline));
			}
			for (std::size_t i = 0; i < material.groups.size(); ++i) {
				operation.BindResourceGroup(
				    material.groups[i].second,
				    std::move(material.cached->groups[i].second)
				);
			}
		}
		for (auto& texture : this->textures) {
			operation.BindResource(texture.resource, std::move(texture.cached->resource));
		}
		if (shadow_slot) {
			operation.BindResource(*shadow_slot, std::move(shadow));
			operation.BindView(*shadow_view_slot, std::move(shadow_view));
		}
		if (shadow_depth_slot) {
			operation.BindResource(*shadow_depth_slot, std::move(cached_shadow_depth));
			operation.BindView(*shadow_depth_view_slot, std::move(cached_shadow_depth_view));
			operation.BindPipeline(*this->shadow_pipeline, std::move(cache->m_shadow_pipeline));
		}
		if (lighting_slot) {
			operation.BindResource(*lighting_slot, std::move(lighting));
		}
		for (auto& [index, resource] : buffers) {
			operation.BindResource(index, std::move(resource));
		}
		for (std::size_t layout = 0; layout < this->dynamic_pipeline.size(); ++layout) {
			if (this->dynamic_pipeline[layout]) {
				operation.BindPipeline(
				    *this->dynamic_pipeline[layout],
				    std::move(cache->m_dynamic_pipeline[layout])
				);
			}
		}
		if (this->normal_pipeline) {
			operation.BindPipeline(*this->normal_pipeline, std::move(cache->m_normal_pipeline));
		}
		for (auto& [index, group] : transient_groups) {
			operation.BindResourceGroup(index, std::move(group));
		}
		operation.start();
	}

} // namespace fyuu_engine::rendering
