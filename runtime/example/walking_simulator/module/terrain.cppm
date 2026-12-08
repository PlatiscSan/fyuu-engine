module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <cmath>

#include <cstdint>

#include <array>

#include <span>
#endif
#include <PerlinNoise.hpp>
export module walking_simulator:terrain;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;

namespace walking_simulator {

	export inline constexpr int s_chunk_size = 32;
	inline constexpr int s_chunk_half = s_chunk_size / 2;
	inline constexpr int s_chunk_samples = s_chunk_size + 1;

	export using ChunkCoordinate = std::array<std::int64_t, 2>;
	export using TerrainNoise = siv::BasicPerlinNoise<double>;
	using ChunkHeights = std::array<float, s_chunk_samples * s_chunk_samples>;

	/** @brief Identifies the square owning a position relative to the current scene origin. */
	export ChunkCoordinate ChunkAt(fyuu_engine::Vector3 const& position) {
		return {
		    static_cast<std::int64_t>(std::floor((position[0] + s_chunk_half) / s_chunk_size)),
		    static_cast<std::int64_t>(std::floor((position[1] + s_chunk_half) / s_chunk_size))
		};
	}

	/** @brief Converts an absolute tile index into the small coordinates used by rendering and physics. */
	export std::array<float, 2> LocalChunkCenter(ChunkCoordinate chunk, ChunkCoordinate origin) {
		return {
		    static_cast<float>(chunk[0] - origin[0]) * s_chunk_size,
		    static_cast<float>(chunk[1] - origin[1]) * s_chunk_size
		};
	}

	/** @brief Samples broad hills and finer relief from the same seeded height field. */
	float TerrainHeight(TerrainNoise const& noise, double x, double y) {
		constexpr double permutation_period = 256;
		auto Octaves = [&](double frequency, int octaves) {
			return noise.normalizedOctave2D(
			    std::remainder(x * frequency, permutation_period),
			    std::remainder(y * frequency, permutation_period),
			    octaves,
			    .45
			);
		};
		return static_cast<float>(5 * Octaves(.018, 4) + 7 * Octaves(.00217, 2));
	}

	/** @brief Includes the shared edge of each neighboring tile in the sampled grid. */
	ChunkHeights SampleChunk(TerrainNoise const& noise, ChunkCoordinate chunk) {
		ChunkHeights heights;
		for (int y = 0; y < s_chunk_samples; ++y) {
			for (int x = 0; x < s_chunk_samples; ++x) {
				heights[y * s_chunk_samples + x] = TerrainHeight(
				    noise,
				    double(chunk[0]) * s_chunk_size + (x - s_chunk_half),
				    double(chunk[1]) * s_chunk_size + (y - s_chunk_half)
				);
			}
		}
		return heights;
	}

	/** @brief Reuses one rendering allocation while its collision mesh follows the tile it represents. */
	struct TerrainChunk {
		fyuu_engine::PlacedDynamicGeometry surface;
		fyuu_engine::RigidBody collider;
	};

	/** @brief Updates both terrain consumers from the same vertices and triangle indices. */
	void LoadChunkTerrain(
	    TerrainChunk& terrain,
	    fyuu_engine::World& world,
	    TerrainNoise const& noise,
	    ChunkCoordinate chunk,
	    ChunkCoordinate origin,
	    ChunkHeights const& heights,
	    fyuu_engine::MaterialDescriptor const& material
	) {
		static constexpr auto s_indices = [] {
			std::array<std::uint32_t, s_chunk_size * s_chunk_size * 6> indices{};
			std::size_t cursor = 0;
			for (std::uint32_t y = 0; y < s_chunk_size; ++y) {
				for (std::uint32_t x = 0; x < s_chunk_size; ++x) {
					auto const a = y * s_chunk_samples + x;
					auto const b = a + 1, c = a + s_chunk_samples, d = c + 1;
					for (auto const vertex : {a, b, d, a, d, c}) {
						indices[cursor++] = vertex;
					}
				}
			}
			return indices;
		}();
		constexpr auto vertex_count = s_chunk_samples * s_chunk_samples;
		std::array<float[3], vertex_count> positions, normals;
		std::array<float[2], vertex_count> appearance;
		auto const center = LocalChunkCenter(chunk, origin);
		fyuu_engine::RigidBodyDescriptor body;
		body.motion = fyuu_engine::PhysicsMotion::Static;
		body.position = {center[0], center[1], 0};
		body.friction = .6f;
		auto& mesh = body.shape.emplace<fyuu_engine::PhysicsMesh>();
		mesh.positions.reserve(heights.size());
		mesh.indices.assign(s_indices.begin(), s_indices.end());
		for (int y = 0; y < s_chunk_samples; ++y) {
			for (int x = 0; x < s_chunk_samples; ++x) {
				auto const index = y * s_chunk_samples + x;
				float const lx = float(x - s_chunk_half), ly = float(y - s_chunk_half);
				double const wx = double(chunk[0]) * s_chunk_size + lx;
				double const wy = double(chunk[1]) * s_chunk_size + ly;
				positions[index][0] = lx;
				positions[index][1] = ly;
				positions[index][2] = heights[index];
				mesh.positions.push_back({lx, ly, heights[index]});
				/** @brief Centered differences give neighboring tiles the same edge normals. */
				float const dx = TerrainHeight(noise, wx - 1, wy) - TerrainHeight(noise, wx + 1, wy);
				float const dy = TerrainHeight(noise, wx, wy - 1) - TerrainHeight(noise, wx, wy + 1);
				float const length = std::sqrt(dx * dx + dy * dy + 4);
				normals[index][0] = dx / length;
				normals[index][1] = dy / length;
				normals[index][2] = 2 / length;
				appearance[index][0] = static_cast<float>(wx);
				appearance[index][1] = static_cast<float>(wy);
			}
		}
		if (terrain.surface.GetID() == 0) {
			terrain.surface = world.PlaceDynamicGeometry(
			    {
			        .geometry = {.model_positions = positions, .model_normals = normals, .uv = appearance},
			        .indices = s_indices,
			        .index_capacity = s_indices.size()
			    },
			    {body.position}
			);
			terrain.surface.SetMaterial(material);
		} else {
			using fyuu_engine::GeometryAttribute;
			terrain.surface.UpdateVertices(GeometryAttribute::Position, std::as_bytes(std::span{positions}));
			terrain.surface.UpdateVertices(GeometryAttribute::Normal, std::as_bytes(std::span{normals}));
			terrain.surface.UpdateVertices(GeometryAttribute::UV, std::as_bytes(std::span{appearance}));
			terrain.surface.SetPosition(body.position);
		}
		terrain.collider = world.CreateRigidBody(body);
	}

} // namespace walking_simulator
