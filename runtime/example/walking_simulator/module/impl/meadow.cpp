module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstdint>
#endif
#include <PerlinNoise.hpp>
module walking_simulator;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import fyuu_rhi;
import :terrain;
import :meadow;
import :environment;
import :forest;
import :grass;
import :props;

namespace walking_simulator {

	Meadow::Meadow(fyuu_rhi::Backend backend, std::uint32_t seed) :
	    m_seed(seed), m_ground(CreateGroundMaterial()),
	    m_grass(CreateGrassMaterial(SelectGrassMeshThreads(backend))),
	    m_forest(CreateForestAssets(seed)) {
	}

	void Meadow::Stream(
	    fyuu_engine::World& world,
	    TerrainNoise const& noise,
	    ChunkCoordinate origin,
	    ChunkCoordinate center
	) {
		if (m_center == center) {
			return;
		}
		auto Slot = [](std::int64_t coordinate) {
			return (coordinate % s_window_width + s_window_width) % s_window_width;
		};
		for (int y = -s_terrain_radius; y <= s_terrain_radius; ++y) {
			for (int x = -s_terrain_radius; x <= s_terrain_radius; ++x) {
				ChunkCoordinate const coordinate{center[0] + x, center[1] + y};
				auto& tile = m_tiles[Slot(coordinate[1]) * s_window_width + Slot(coordinate[0])];
				if (tile.coordinate != coordinate) {
					auto const heights = SampleChunk(noise, coordinate);
					LoadChunkTerrain(tile.terrain, world, noise, coordinate, origin, heights, m_ground);
					tile.trees = PlantChunk(world, noise, coordinate, origin, m_seed, m_forest);
					tile.grass.reset();
					tile.windmill.reset();
					if (coordinate == ChunkCoordinate{}) {
						tile.windmill.emplace(CreateWindmill(world, noise, origin));
					}
					tile.coordinate = coordinate;
				}
				if (x >= -s_grass_radius && x <= s_grass_radius &&
				    y >= -s_grass_radius && y <= s_grass_radius) {
					if (!tile.grass) {
						tile.grass.emplace(CreateGrassTile(
						    world, coordinate, origin, SampleChunk(noise, coordinate), m_grass
						));
					}
				} else {
					tile.grass.reset();
				}
			}
		}
		m_center = center;
	}

	void Meadow::Clear() {
		m_tiles = {};
		m_center.reset();
	}

	void Meadow::CullGrass(fyuu_engine::Camera const& camera, float aspect) {
		for (auto& tile : m_tiles) {
			if (tile.grass) {
				UpdateGrass(*tile.grass, camera, aspect);
			}
		}
	}

} // namespace walking_simulator
