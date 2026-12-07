module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <array>
#include <cstddef>
#include <cstdint>
#endif
#include <PerlinNoise.hpp>
module walking_simulator:terrain;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import :environment;

namespace walking_simulator {

	/** @brief Samples four normalized Perlin octaves in world metres for terrain, colliders and vegetation. */
	float TerrainHeight(siv::BasicPerlinNoise<float> const& perlin, float x, float y) {
		return 5.0f * perlin.normalizedOctave2D(x * .018f, y * .018f, 4, .45f);
	}

	/** @brief Owns the 3-by-3 terrain tiles and their independent collision bodies together. */
	struct TerrainArea {
		std::array<fyuu_engine::PlacedTerrain, 9> tiles;
		std::array<fyuu_engine::RigidBody, 9> bodies;
	};

	/** @brief Builds one square of terrain controls with shared world-space boundary samples. */
	fyuu_engine::Terrain CreateTerrainSource(
	    siv::BasicPerlinNoise<float> const& perlin,
	    std::span<float const, 2> center
	) {
		fyuu_engine::Terrain source;
		source.max_surface_error = .015f;
		source.control_points.reserve(17u * 17u);
		/** @brief Shared boundary samples use identical world coordinates on every neighboring square. */
		for (int row = 0; row <= 16; ++row) {
			for (int column = 0; column <= 16; ++column) {
				float lx = -16 + column * 2.0f, ly = -16 + row * 2.0f;
				source.control_points.push_back(
				    {lx, ly, TerrainHeight(perlin, center[0] + lx, center[1] + ly)}
				);
			}
		}
		return source;
	}

	/** @brief Builds a static terrain collider sampled at one-metre intervals from the same height source. */
	fyuu_engine::RigidBodyDescriptor CreateTerrainCollider(
	    siv::BasicPerlinNoise<float> const& perlin,
	    std::span<float const, 2> center
	) {
		fyuu_engine::RigidBodyDescriptor terrain_body;
		terrain_body.motion = fyuu_engine::PhysicsMotion::Static;
		terrain_body.position = {center[0], center[1], 0};
		terrain_body.friction = .6f;
		auto& mesh = terrain_body.shape.emplace<fyuu_engine::PhysicsMesh>();
		mesh.positions.reserve(33u * 33u);
		mesh.indices.reserve(32u * 32u * 6u);
		for (int row = 0; row <= 32; ++row) {
			for (int column = 0; column <= 32; ++column) {
				float lx = -16.0f + column, ly = -16.0f + row;
				mesh.positions.push_back(
				    {lx, ly, TerrainHeight(perlin, center[0] + lx, center[1] + ly)}
				);
			}
		}
		for (std::uint32_t row = 0; row < 32; ++row) {
			for (std::uint32_t column = 0; column < 32; ++column) {
				auto a = row * 33 + column, b = a + 1, c = a + 33, d = c + 1;
				mesh.indices.insert(mesh.indices.end(), {a, b, d, a, d, c});
			}
		}
		return terrain_body;
	}

	/** @brief Places nine neighboring terrain squares and retains their independent rigid-body handles. */
	TerrainArea CreateTerrain(
	    fyuu_engine::World& world,
	    siv::BasicPerlinNoise<float> const& perlin
	) {
		auto ground = CreateGroundMaterial();
		TerrainArea terrain;
		std::size_t index = 0;
		for (int y = -1; y <= 1; ++y) {
			for (int x = -1; x <= 1; ++x) {
				std::array<float, 2> center{x * 32.0f, y * 32.0f};
				auto tile = world.PlaceTerrain(center, CreateTerrainSource(perlin, center));
				tile.SetMaterial(ground);
				terrain.tiles[index] = std::move(tile);
				terrain.bodies[index] =
				    world.CreateRigidBody(CreateTerrainCollider(perlin, center));
				++index;
			}
		}
		return terrain;
	}

} // namespace walking_simulator
