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

#include <cmath>
#include <limits>

#include <cstdint>
#include <type_traits>

#include <array>

#include <atomic>
#include <mutex>

#include <variant>

#include <filesystem>

#include <span>

#include <coroutine>
#endif
#include <boost/scope/scope_exit.hpp>
#include <boost/scope/unique_resource.hpp>
#include <oneapi/tbb/task_arena.h>
module fyuu_engine;
import :world_archive;
import :world_registry;
import :geometry_catalog;
import :geometry;
import :geometry_stream;
import :dynamic_source;
import :animation_archive;
import :terrain;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace fyuu_engine::world {
	/** @brief Collects retained static placement dependencies. */
	void StaticPlacement::CollectArchiveResources(Registry* registry, ArchiveContext& archive) const {
		if (this->rigid_body) {
			throw std::logic_error{"World archive does not encode active simulation bindings"};
		}
		archive.CollectGeometry(registry, this->geometry);
		archive.CollectMaterial(&this->material);
	}

	/** @brief Collects retained dynamic placement dependencies. */
	void DynamicPlacement::CollectArchiveResources(ArchiveContext& archive) const {
		if (this->rigid_body) {
			throw std::logic_error{"World archive does not encode standalone rigid-body bindings"};
		}
		archive.CollectMaterial(&this->material);
	}

	/** @brief Writes a current static placement. */
	void StaticPlacement::WriteArchive(ArchiveWriter& writer, ArchiveContext& archive) const {
		writer.Integer(this->identity.id);
		writer.Integer(archive.geometry_ids.at(this->geometry));
		auto const archived_transform = transform.load(std::memory_order_acquire);
		writer.Floats(archived_transform.position);
		writer.Floats(archived_transform.rotation);
		writer.Floats(archived_transform.scale);
		writer.Boolean(this->visible.load(std::memory_order_acquire));
		writer.Integer(archive.MaterialID(&this->material));
		this->motion.Serialize(writer, *archive.animations);
	}

	/** @brief Writes a current dynamic placement. */
	void DynamicPlacement::WriteArchive(Registry* registry, ArchiveWriter& writer, ArchiveContext& archive) const {
		writer.Integer(this->identity.id);
		auto* geometry_entry = registry->FindGeometry(geometry);
		if (!geometry_entry || !geometry_entry->dynamic) {
			throw std::logic_error{"Dynamic placement geometry is missing from its World"};
		}
		auto initial = fyuu_engine::world::ReadDynamicSource(geometry_entry->dynamic->initial_source);
		writer.Bytes(initial);
		auto const archived_transform = transform.load(std::memory_order_acquire);
		writer.Floats(archived_transform.position);
		writer.Floats(archived_transform.rotation);
		writer.Floats(archived_transform.scale);
		writer.Boolean(this->visible.load(std::memory_order_acquire));
		writer.Integer(archive.MaterialID(&this->material));
		this->motion.Serialize(writer, *archive.animations);
		this->animation.Serialize(writer, *archive.animations);
	}

	/** @brief Writes a current camera placement. */
	void CameraPlacement::WriteArchive(ArchiveWriter& writer, ArchiveContext& archive) const {
		writer.Integer(this->identity.id);
		writer.Floats(this->position.load(std::memory_order_acquire));
		writer.Floats(this->rotation.load(std::memory_order_acquire));
		auto const camera_projection = projection.load(std::memory_order_acquire);
		writer.Integer(camera_projection.index(), 1);
		std::visit([&](auto const& value) {
			using Projection = std::decay_t<decltype(value)>;
			if constexpr (std::is_same_v<Projection, fyuu_engine::PerspectiveProjection>) {
				writer.Float(value.field_of_view);
				writer.Float(value.near_plane);
				writer.Float(value.far_plane);
			} else if constexpr (std::is_same_v<Projection, fyuu_engine::OrthographicProjection>) {
				writer.Float(value.vertical_size);
				writer.Float(value.near_plane);
				writer.Float(value.far_plane);
			}
		}, camera_projection);
		writer.Boolean(this->active.load(std::memory_order_acquire));
		this->motion.Serialize(writer, *archive.animations);
	}

	/** @brief Writes a current light placement. */
	void LightPlacement::WriteArchive(ArchiveWriter& writer, ArchiveContext& archive) const {
		writer.Integer(this->identity.id);
		writer.Floats(this->position.load(std::memory_order_acquire));
		writer.Floats(this->rotation.load(std::memory_order_acquire));
		auto const light_source = source.load(std::memory_order_acquire);
		writer.Floats(light_source.color);
		writer.Integer(light_source.source.index(), 1);
		std::visit([&](auto const& value) {
			writer.Float(value.intensity);
			if constexpr (requires { value.range; }) {
				writer.Float(value.range);
			}
			if constexpr (requires { value.inner_angle; }) {
				writer.Float(value.inner_angle);
				writer.Float(value.outer_angle);
			}
		}, light_source.source);
		writer.Boolean(this->enabled.load(std::memory_order_acquire));
		this->motion.Serialize(writer, *archive.animations);
	}

	/** @brief Writes a current terrain placement. */
	void TerrainPlacement::WriteArchive(std::uint64_t mesh_id, ArchiveWriter& writer) const {
		writer.Integer(mesh_id);
		writer.Float(this->terrain.max_surface_error);
		writer.Integer(this->terrain.control_points.size());
		for (auto const& point : this->terrain.control_points) {
			writer.Floats(point);
		}
		writer.Integer(this->terrain.constraints.size());
		for (auto const& constraint : this->terrain.constraints) {
			writer.Integer(constraint.point_indices.size());
			for (auto const index : constraint.point_indices) {
				writer.Integer(index, 4);
			}
		}
	}
} // namespace fyuu_engine::world

namespace fyuu_engine {
	WorldSerialization::WorldSerialization(World const* world, std::span<std::byte const> editor_data) : m_world{world}, m_editor_data{editor_data.begin(), editor_data.end()} {
	}
	WorldSerialization::WorldSerialization(WorldSerialization&& other) :
	    m_world{[&]() {
		    if (other.m_started) {
			    throw std::logic_error{"Cannot move a started World serialization"};
		    }
		    return std::exchange(other.m_world, nullptr);
	    }()}, m_editor_data{std::move(other.m_editor_data)} {
	}
	bool WorldSerialization::await_ready() const noexcept {
		return false;
	}
	void WorldSerialization::await_suspend(std::coroutine_handle<> Continuation) {
		if (!m_world || m_started) {
			throw std::logic_error{"World serialization is empty or already awaited"};
		}
		m_started = true;
		oneapi::tbb::this_task_arena::enqueue([this, Continuation]() noexcept {
			try {
				m_result = m_world->SerializeBytes(m_editor_data);
			} catch (...) {
				m_error = std::current_exception();
			}
			m_completed = true;
			/** @brief Resumption may destroy this operation; no member is accessed afterwards. */
			Continuation.resume();
		});
	}
	std::vector<std::byte> WorldSerialization::await_resume() {
		if (!m_completed || m_consumed) {
			throw std::logic_error{"World serialization is incomplete or already consumed"};
		}
		m_consumed = true;
		if (m_error) {
			std::rethrow_exception(m_error);
		}
		return std::move(m_result);
	}
	void PlacedDynamicGeometry::SetGeometry(DynamicGeometryDescriptor const& descriptor) {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto* current = registry->FindGeometry(component->geometry);
			    if (!current || !current->dynamic ||
			        descriptor.vertex_capacity != current->dynamic->vertex_capacity ||
			        descriptor.index_capacity != current->dynamic->index_capacity) {
				    throw std::invalid_argument{"Replacement geometry must preserve capacities"};
			    }
			    auto& catalog = registry->entities.ctx().get<world::GeometryCatalog>();
			    component->geometry = world::CreateDynamicGeometry(catalog, descriptor);
		    }
		);
	}

	void PlacedDynamicGeometry::RestoreInitialGeometry() {
		world::WithPlacement<world::DynamicPlacement>(
		    m_registry_id, m_entity, [](world::Registry* registry, auto* component) {
			    auto* current = registry->FindGeometry(component->geometry);
			    if (!current || !current->dynamic) {
				    throw std::logic_error{"Dynamic placement geometry is missing from its World"};
			    }
			    auto bytes = world::ReadDynamicSource(current->dynamic->initial_source);
			    world::ArchiveReader initial{bytes};
			    auto geometry = initial.ReadGeometry();
			    auto const vertex_capacity = initial.Integer();
			    auto const index_capacity = initial.Integer();
			    auto const count = initial.Count(4);
			    std::vector<std::uint32_t> indices;
			    indices.reserve(count);
			    for (std::size_t index = 0; index < count; ++index) {
				    indices.push_back(static_cast<std::uint32_t>(initial.Integer(4)));
			    }
			    initial.End();
			    if (vertex_capacity > std::numeric_limits<std::size_t>::max() ||
			        index_capacity > std::numeric_limits<std::size_t>::max()) {
				    throw std::length_error{"Dynamic creation capacity exceeds platform limits"};
			    }
			    DynamicGeometryDescriptor const descriptor{
			        geometry.View(), indices, static_cast<std::size_t>(vertex_capacity),
			        static_cast<std::size_t>(index_capacity)
			    };
			    auto& catalog = registry->entities.ctx().get<world::GeometryCatalog>();
			    component->geometry = world::CreateDynamicGeometry(catalog, descriptor);
		    }
		);
	}
	PlacedStaticGeometry PlacedStaticGeometry::ReadArchive(
	    World* world, world::ArchiveReader& reader, world::ArchiveContext& archive
	) {
		auto const id = archive.ReadPlacementID(reader);
		auto const geometry = reader.Integer();
		if (geometry >= archive.loaded_geometries.size()) {
			throw std::invalid_argument{"Invalid World geometry reference"};
		}
		Transform transform;
		transform.position = reader.Floats<3>();
		transform.rotation = reader.Floats<4>();
		transform.scale = reader.Floats<3>();
		auto const visible = reader.Boolean();
		auto const* material = archive.ReadMaterialReference(reader);
		auto object = world->PlaceStaticGeometry(archive.loaded_geometries[static_cast<std::size_t>(geometry)].View(), transform);
		world::WithPlacement<world::StaticPlacement>(
		    object.m_registry_id, object.m_entity, [id](world::Registry*, auto* component) {
			    component->identity.id = id;
		    }
		);
		object.SetTransformAnimation(AnimationBinding::Deserialize(reader, *archive.animations));
		object.SetVisible(visible);
		if (material) {
			object.SetMaterial(*material);
		}
		return object;
	}
	PlacedDynamicGeometry PlacedDynamicGeometry::ReadArchive(
	    World* world, world::ArchiveReader& reader, world::ArchiveContext& archive
	) {
		auto const id = archive.ReadPlacementID(reader);
		world::ArchiveReader initial{reader.Bytes()};
		auto geometry = initial.ReadGeometry();
		auto const vertex_capacity = initial.Integer();
		auto const index_capacity = initial.Integer();
		auto const count = initial.Count(4);
		std::vector<std::uint32_t> indices;
		indices.reserve(count);
		for (std::size_t index = 0; index < count; ++index) {
			indices.push_back(static_cast<std::uint32_t>(initial.Integer(4)));
		}
		initial.End();
		if (vertex_capacity > std::numeric_limits<std::size_t>::max() ||
		    index_capacity > std::numeric_limits<std::size_t>::max()) {
			throw std::length_error{"Archived dynamic capacity exceeds platform limits"};
		}
		DynamicGeometryDescriptor descriptor{
		    geometry.View(), indices, static_cast<std::size_t>(vertex_capacity), static_cast<std::size_t>(index_capacity)
		};
		Transform transform;
		transform.position = reader.Floats<3>();
		transform.rotation = reader.Floats<4>();
		transform.scale = reader.Floats<3>();
		auto const visible = reader.Boolean();
		auto const* material = archive.ReadMaterialReference(reader);
		auto object = world->PlaceDynamicGeometry(descriptor, transform);
		world::WithPlacement<world::DynamicPlacement>(
		    object.m_registry_id, object.m_entity, [id](world::Registry*, auto* component) {
			    component->identity.id = id;
		    }
		);
		object.SetTransformAnimation(AnimationBinding::Deserialize(reader, *archive.animations));
		if (auto binding = AnimationBinding::Deserialize(reader, *archive.animations)) {
			object.SetAnimation(binding);
		}
		object.SetVisible(visible);
		if (material) {
			object.SetMaterial(*material);
		}
		return object;
	}
	PlacedCamera PlacedCamera::ReadArchive(
	    World* world, world::ArchiveReader& reader, world::ArchiveContext& archive
	) {
		auto const id = archive.ReadCameraID(reader);
		Camera value;
		value.position = reader.Floats<3>();
		value.rotation = reader.Floats<4>();
		switch (reader.Integer(1)) {
			case 0:
				break;
			case 1:
				value.projection = PerspectiveProjection{reader.Float(), reader.Float(), reader.Float()};
				break;
			case 2:
				value.projection = OrthographicProjection{reader.Float(), reader.Float(), reader.Float()};
				break;
			default:
				throw std::invalid_argument{"Invalid World camera projection"};
		}
		auto const active = reader.Boolean();
		auto camera = world->PlaceCamera(value);
		world::WithPlacement<world::CameraPlacement>(
		    camera.m_registry_id, camera.m_entity, [id](world::Registry*, auto* component) {
			    component->identity.id = id;
		    }
		);
		camera.SetTransformAnimation(AnimationBinding::Deserialize(reader, *archive.animations));
		if (active) {
			camera.Activate();
		}
		return camera;
	}
	PlacedLight PlacedLight::ReadArchive(
	    World* world, world::ArchiveReader& reader, world::ArchiveContext& archive
	) {
		auto const id = archive.ReadPlacementID(reader);
		auto const position = reader.Floats<3>();
		auto const rotation = reader.Floats<4>();
		LightSource source;
		source.color = reader.Floats<3>();
		switch (reader.Integer(1)) {
			case 0:
				source.source = DirectionalEmission{reader.Float()};
				break;
			case 1:
				source.source = PointEmission{reader.Float(), reader.Float()};
				break;
			case 2:
				source.source = SpotEmission{reader.Float(), reader.Float(), reader.Float(), reader.Float()};
				break;
			default:
				throw std::invalid_argument{"Invalid World light type"};
		}
		auto const enabled = reader.Boolean();
		auto light = world->PlaceLight(source, position, rotation);
		world::WithPlacement<world::LightPlacement>(
		    light.m_registry_id, light.m_entity, [id](world::Registry*, auto* component) {
			    component->identity.id = id;
		    }
		);
		light.SetTransformAnimation(AnimationBinding::Deserialize(reader, *archive.animations));
		light.SetEnabled(enabled);
		return light;
	}
	PlacedTerrain PlacedTerrain::ReadArchive(
	    World* world,
	    world::ArchiveReader& reader,
	    world::ArchiveContext& archive,
	    std::vector<PlacedStaticGeometry>& objects
	) {
		auto const id = reader.Integer();
		Terrain source;
		source.max_surface_error = reader.Float();
		auto const points = reader.Count(12);
		source.control_points.reserve(points);
		for (std::size_t index = 0; index < points; ++index) {
			source.control_points.push_back(reader.Floats<3>());
		}
		auto const constraints = reader.Count(8);
		source.constraints.reserve(constraints);
		for (std::size_t index = 0; index < constraints; ++index) {
			TerrainConstraint constraint;
			auto const count = reader.Count(4);
			constraint.point_indices.reserve(count);
			for (std::size_t point = 0; point < count; ++point) {
				constraint.point_indices.push_back(static_cast<std::uint32_t>(reader.Integer(4)));
			}
			source.constraints.push_back(std::move(constraint));
		}
		auto object = std::find_if(objects.begin(), objects.end(), [id](auto const& value) {
			return value.GetID() == id;
		});
		if (object == objects.end() || archive.registry_id == 0 ||
		    object->m_registry_id != archive.registry_id) {
			throw std::invalid_argument{"Invalid terrain mesh reference"};
		}
		auto const pose = object->GetTransform();
		if (pose.position[2] != 0 || pose.rotation != Quaternion{0, 0, 0, 1} ||
		    pose.scale != Vector3{1, 1, 1} || object->GetTransformAnimation()) {
			throw std::invalid_argument{"Terrain archive must preserve its fixed center and orientation"};
		}
		auto const chunk_size = world->GetChunkSize();
		for (std::size_t axis = 0; axis < 2; ++axis) {
			auto const quotient = double(pose.position[axis]) / chunk_size;
			if (std::abs(quotient - std::round(quotient)) > 1e-6) {
				throw std::invalid_argument{"Invalid terrain center"};
			}
		}
		world::TerrainMesh::Validate(source, chunk_size);
		world::WithPlacement<world::StaticPlacement>(
		    object->m_registry_id, object->m_entity, [&](world::Registry* registry, auto* component) {
			    registry->entities.emplace<world::TerrainPlacement>(
			        component->identity.entity,
			        world::TerrainPlacement{.terrain = std::move(source), .size = chunk_size}
			    );
		    }
		);
		PlacedTerrain result{archive.registry_id, object->m_entity};
		object->m_entity = 0;
		object->m_has_component = false;
		object->m_registry_id = 0;
		objects.erase(object);
		return result;
	}
	WorldSerialization World::Serialize(std::span<std::byte const> editor_data) const {
		if (!IsValid()) {
			throw std::logic_error{"World is empty or moved from"};
		}
		return WorldSerialization{this, editor_data};
	}
	std::vector<std::byte> World::SerializeBytes(std::span<std::byte const> editor_data) const {
		if (!IsValid()) {
			throw std::logic_error{"World is empty or moved from"};
		}
		return WithRegistry([&](world::Registry* registry) {
		world::ArchiveWriter writer;
		AnimationArchive animations{*m_updates};
		world::ArchiveContext archive{
			.animations = &animations,
			.registry_id = registry ? registry->id : 0
		};
		/** @brief The exact format revision is independent of native codec and structure ABI. */
		writer.Integer(0x444c525759555946ULL);
		writer.Integer(10, 4);
		writer.Floats(GetGravity());
		auto const& environment = GetEnvironment();
		writer.Boolean(std::holds_alternative<ImageEnvironment>(environment.lighting));
		std::visit([&](auto const& value) {
			if constexpr (std::is_same_v<std::decay_t<decltype(value)>, HemisphereEnvironment>) {
				writer.Floats(value.sky_radiance);
				writer.Floats(value.ground_radiance);
			} else {
				writer.WriteTexture(value.radiance);
				writer.Float(value.intensity);
				writer.Float(value.rotation);
			}
		}, environment.lighting);
		writer.Float(GetChunkSize());
		std::vector<world::StaticPlacement const*> objects;
		std::vector<world::DynamicPlacement const*> dynamic_objects;
		std::vector<world::CameraPlacement const*> cameras;
		std::vector<world::LightPlacement const*> lights;
		std::vector<std::pair<world::TerrainPlacement const*, world::StaticPlacement const*>> terrains;
		std::unique_lock<std::mutex> placements;
		if (registry) {
			placements = std::unique_lock{registry->placement_mutex};
			auto const& entities = registry->entities;
			entities.view<world::DynamicPlacement>().each([&](auto const& value) {
				if (registry->IsCurrent(value.identity)) {
					value.CollectArchiveResources(archive);
					dynamic_objects.push_back(&value);
				}
			});
			entities.view<world::StaticPlacement>().each([&](auto const& value) {
				if (registry->IsCurrent(value.identity)) {
					value.CollectArchiveResources(registry, archive);
					objects.push_back(&value);
				}
			});
			entities.view<world::CameraPlacement>().each([&](auto const& value) {
				if (registry->IsCurrent(value.identity)) {
					cameras.push_back(&value);
				}
			});
			entities.view<world::LightPlacement>().each([&](auto const& value) {
				if (registry->IsCurrent(value.identity)) {
					lights.push_back(&value);
				}
			});
			entities.view<world::TerrainPlacement, world::StaticPlacement>().each([&](auto const& terrain, auto const& mesh) {
				if (registry->IsCurrent(mesh.identity)) {
					terrains.emplace_back(&terrain, &mesh);
				}
			});
		}
		writer.Integer(archive.geometry_entries.size());
		for (auto* entry : archive.geometry_entries) {
			entry->ReadPayload([&](world::GeometryPayload const& payload) {
				auto key = payload.Key(entry->identity);
				writer.Integer(key.identity.count);
				writer.Integer(static_cast<unsigned>(key.identity.topology), 4);
				writer.Integer(key.identity.attributes, 1);
				for (std::size_t stream = 0; stream < key.streams.size(); ++stream) {
					if ((key.identity.attributes & (1u << stream)) == 0) {
						continue;
					}
					/** @brief Decode each source once; indices expand only the exported order. */
					auto bytes = DecodeGeometryStream(key.streams[stream]);
					auto const width = world::GeometryWidths[stream];
					for (std::size_t corner = 0; corner < key.identity.count; ++corner) {
						auto const index = std::visit([corner](auto const& order) -> std::size_t {
							if constexpr (std::is_same_v<std::decay_t<decltype(order)>, std::monostate>) {
								return corner;
							} else {
								return order[corner];
							}
						}, key.indices);
						for (std::size_t offset = 0; offset < width; offset += sizeof(float)) {
							float value;
							std::memcpy(&value, bytes.data() + index * width + offset, sizeof(float));
							writer.Float(value);
						}
					}
				}
			});
		}
		writer.Integer(archive.materials.size());
		for (auto const* material : archive.materials) {
			writer.WriteMaterial(*material);
		}
		writer.Integer(objects.size());
		for (auto const* object : objects) {
			object->WriteArchive(writer, archive);
		}
		writer.Integer(dynamic_objects.size());
		for (auto const* object : dynamic_objects) {
			object->WriteArchive(registry, writer, archive);
		}
		writer.Integer(cameras.size());
		for (auto const* camera : cameras) {
			camera->WriteArchive(writer, archive);
		}
		writer.Integer(lights.size());
		for (auto const* light : lights) {
			light->WriteArchive(writer, archive);
		}
		writer.Integer(terrains.size());
		for (auto const& [terrain, mesh] : terrains) {
			terrain->WriteArchive(mesh->identity.id, writer);
		}
		writer.Bytes(editor_data);
		return std::move(writer).Finish();
		});
	}
	WorldInstance World::Deserialize(
	    UpdateWorker& updates,
	    std::filesystem::path const& record_directory,
	    std::span<std::byte const> bytes,
	    bool read_editor_data
	) {
		world::ArchiveReader reader{bytes};
		AnimationArchive animations{updates};
		world::ArchiveContext archive{.animations = &animations};
		if (reader.Integer() != 0x444c525759555946ULL || reader.Integer(4) != 10) {
			throw std::invalid_argument{"Unsupported World archive format"};
		}
		auto const gravity = reader.Floats<3>();
		Environment environment;
		if (reader.Boolean()) {
			ImageEnvironment image;
			image.radiance = reader.ReadTexture();
			image.intensity = reader.Float();
			image.rotation = reader.Float();
			environment.lighting = std::move(image);
		} else {
			environment.lighting = HemisphereEnvironment{reader.Floats<3>(), reader.Floats<3>()};
		}
		auto const chunk_size = reader.Float();
		WorldInstance result{
		    World{updates, record_directory, gravity, environment, chunk_size}, {}, {}, {}, {}, {}, {}
		};
		auto const geometry_count = reader.Count(13);
		archive.loaded_geometries.reserve(geometry_count);
		for (std::size_t index = 0; index < geometry_count; ++index) {
			archive.loaded_geometries.push_back(reader.ReadGeometry());
		}
		auto const material_count = reader.Count();
		archive.loaded_materials.reserve(material_count);
		for (std::size_t index = 0; index < material_count; ++index) {
			auto material = reader.ReadMaterial();
			if (!material) {
				throw std::invalid_argument{"Empty archived material table entry"};
			}
			archive.loaded_materials.push_back(std::move(material));
		}
		auto const objects = reader.Count(57);
		result.objects.reserve(objects);
		for (std::size_t index = 0; index < objects; ++index) {
			result.objects.push_back(PlacedStaticGeometry::ReadArchive(&result.world, reader, archive));
		}
		auto const dynamic_objects = reader.Count(57);
		result.dynamic_objects.reserve(dynamic_objects);
		for (std::size_t index = 0; index < dynamic_objects; ++index) {
			result.dynamic_objects.push_back(PlacedDynamicGeometry::ReadArchive(&result.world, reader, archive));
		}
		auto const cameras = reader.Count(38);
		result.cameras.reserve(cameras);
		for (std::size_t index = 0; index < cameras; ++index) {
			result.cameras.push_back(PlacedCamera::ReadArchive(&result.world, reader, archive));
		}
		auto const lights = reader.Count(46);
		result.lights.reserve(lights);
		for (std::size_t index = 0; index < lights; ++index) {
			result.lights.push_back(PlacedLight::ReadArchive(&result.world, reader, archive));
		}
		result.world.WithRegistry([&](world::Registry* registry) {
			if (registry) {
				archive.registry_id = registry->id;
				registry->next_camera_id.store(archive.max_camera_id + 1, std::memory_order_release);
				registry->next_placement_id.store(archive.max_placement_id + 1, std::memory_order_release);
			}
		});
		auto const terrains = reader.Count(28);
		result.terrains.reserve(terrains);
		for (std::size_t index = 0; index < terrains; ++index) {
			result.terrains.push_back(PlacedTerrain::ReadArchive(&result.world, reader, archive, result.objects));
		}
		auto const editor_data = reader.Bytes();
		if (read_editor_data) {
			result.editor_data.assign(editor_data.begin(), editor_data.end());
		}
		reader.End();
		animations.Start();
		return result;
	}
} // namespace fyuu_engine
