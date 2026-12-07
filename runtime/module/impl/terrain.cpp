module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <stdexcept>
#include <utility>

#include <vector>

#include <functional>

#include <cmath>

#include <cstdint>

#include <array>

#include <atomic>

#include <span>
#endif
#include <oneapi/tbb/parallel_for.h>
module fyuu_engine;
import :terrain;
import :world_registry;
import :geometry;
import :geometry_catalog;
import :material_layout;
#if defined(__cpp_lib_modules)
import std;
#endif

namespace {
	/** @brief Rejects nonfinite, misaligned or unrepresentable world-space square centers. */
	void ValidateCenter(std::span<float const, 2> center, float size) {
		for (auto value : center) {
			auto quotient = double(value) / size;
			if (!std::isfinite(value) || std::abs(quotient - std::round(quotient)) > 1e-6 ||
			    value + size / 2 == value || value - size / 2 == value) {
				throw std::invalid_argument{"Terrain center must identify a finite square in the World partition"};
			}
		}
	}
	/** @brief Borrows the generated scalar streams as native position and UV elements. */
	fyuu_engine::Geometry TerrainGeometry(fyuu_engine::world::TerrainMesh const& mesh) {
		auto positions = mesh.Positions();
		auto uv = mesh.UV();
		fyuu_engine::Geometry geometry;
		geometry.model_positions = {reinterpret_cast<float const(*)[3]>(positions.data()), positions.size() / 3};
		geometry.uv = {reinterpret_cast<float const(*)[2]>(uv.data()), uv.size() / 2};
		return geometry;
	}
}

namespace fyuu_engine {
	PlacedTerrain::PlacedTerrain() noexcept = default;
	PlacedTerrain::PlacedTerrain(World* world, std::uint64_t registry_id, std::span<float const, 2> center, Terrain const& terrain) :
	    PlacedTerrain{world, registry_id, center, Terrain{terrain}} {}
	PlacedTerrain::PlacedTerrain(
	    World* world, std::uint64_t registry_id, std::span<float const, 2> center, Terrain&& terrain
	) :
	    m_registry_id{registry_id},
	    m_entity{[&] {
		    auto const size = world->GetChunkSize();
		    ValidateCenter(center, size);
		    world::TerrainMesh mesh{terrain, size};
		    Transform transform;
		    transform.position = {center[0], center[1], 0};
		    world::TerrainPlacement authoring{.terrain = std::move(terrain), .size = size};
		    auto registry = world::LockRegistry(registry_id);
		    return static_cast<std::uint64_t>(
		        registry->CreateStatic(TerrainGeometry(mesh), transform, &authoring)
		    );
	    }()},
	    m_has_component{true} {}

	PlacedTerrain::PlacedTerrain(std::uint64_t registry_id, std::uint64_t entity) noexcept :
	    m_registry_id{registry_id}, m_entity{entity},
	    m_has_component{true} {}

	PlacedTerrain::PlacedTerrain(PlacedTerrain&& other) noexcept :
	    m_registry_id{std::exchange(other.m_registry_id, 0)},
	    m_entity{std::exchange(other.m_entity, 0)},
	    m_has_component{std::exchange(other.m_has_component, false)} {}

	PlacedTerrain& PlacedTerrain::operator=(PlacedTerrain&& other) noexcept {
		if (this != &other) {
			Unregister();
			m_registry_id = std::exchange(other.m_registry_id, 0);
			m_entity = std::exchange(other.m_entity, 0);
			m_has_component = std::exchange(other.m_has_component, false);
		}
		return *this;
	}

	PlacedTerrain::~PlacedTerrain() noexcept {
		Unregister();
	}

	void PlacedTerrain::Unregister() noexcept {
		if (m_has_component) {
			auto const entity = std::exchange(m_entity, 0);
			m_has_component = false;
			if (auto registry = world::LockRegistry(m_registry_id)) {
				registry->Remove(static_cast<world::WorldEntity>(entity));
			}
			m_registry_id = 0;
		}
	}

	std::uint64_t PlacedTerrain::GetID() const noexcept {
		return world::WithPlacement<world::StaticPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component ? component->identity.id : 0;
		    }
		);
	}

	std::array<float, 2> PlacedTerrain::GetCenter() const {
		return world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    auto const position = component->ReadTransform().position;
			    return std::array{position[0], position[1]};
		    }
		);
	}

	Terrain PlacedTerrain::GetTerrain() const {
		return world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry* registry, auto const* component) {
			    return registry->entities.get<world::TerrainPlacement>(component->identity.entity).terrain;
		    }
		);
	}

	void PlacedTerrain::SetTerrain(Terrain const& terrain) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry* registry, auto* component) {
			    auto& authoring =
			        registry->entities.get<world::TerrainPlacement>(component->identity.entity);
			    Terrain replacement{terrain};
			    world::TerrainMesh mesh{replacement, authoring.size};
			    auto const geometry = TerrainGeometry(mesh);
			    auto& catalog = registry->entities.ctx().get<world::GeometryCatalog>();
			    component->geometry = world::AcquireGeometry(catalog, &geometry);
			    authoring.terrain = std::move(replacement);
		    }
		);
	}

	void PlacedTerrain::SetVisible(bool value) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [value](world::Registry*, auto* component) {
			    component->visible.store(value, std::memory_order_release);
		    }
		);
	}

	bool PlacedTerrain::IsVisible() const noexcept {
		return world::WithPlacement<world::StaticPlacement, false>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component && component->visible.load();
		    }
		);
	}

	void PlacedTerrain::SetMaterial(MaterialDescriptor const& material) {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [&](world::Registry*, auto* component) {
			    component->material_hash =
			        StoreMaterial(component->material, material, component->material_hash);
		    }
		);
	}

	void PlacedTerrain::ClearMaterial() {
		world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto* component) {
			    component->material = {};
			    component->material_hash = 0;
		    }
		);
	}

	MaterialDescriptor PlacedTerrain::GetMaterial() const {
		return world::WithPlacement<world::StaticPlacement>(
		    m_registry_id, m_entity, [](world::Registry*, auto const* component) {
			    return component->material;
		    }
		);
	}

	PlacedTerrain World::PlaceTerrain(std::span<float const, 2> center, Terrain const& terrain) {
		if (!IsValid()) {
			throw std::logic_error{"World is empty after ownership transfer"};
		}
		return WithRegistryOrCreate([&](world::Registry* registry) {
			return PlacedTerrain{this, registry->id, center, terrain};
		});
	}
	PlacedTerrain World::PlaceTerrain(std::span<float const, 2> center, TerrainGenerationOptions const& options) {
		auto size = GetChunkSize();
		ValidateCenter(center, size);
		auto terrain = world::GenerateTerrain(center, size, options);
		return WithRegistryOrCreate([&](world::Registry* registry) {
			return PlacedTerrain{this, registry->id, center, std::move(terrain)};
		});
	}
	namespace world {
		/** @brief Runs one patch index once, parallelizing only when the patch count justifies it. */
		void TerrainMesh::RunPatchLoop(
		    std::size_t count,
		    std::function<void(std::size_t)> const& Body
		) const {
			if (count < 1024) {
				for (std::size_t index = 0; index < count; ++index) {
					Body(index);
				}
			} else {
				oneapi::tbb::parallel_for(std::size_t{0}, count, Body);
			}
		}
	} // namespace world
} // namespace fyuu_engine
