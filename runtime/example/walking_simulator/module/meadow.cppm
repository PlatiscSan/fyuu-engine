module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <utility>

#include <vector>

#include <cstdint>

#include <array>

#include <optional>
#endif
#include <PerlinNoise.hpp>
export module walking_simulator:meadow;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import fyuu_rhi;
import :terrain;

namespace walking_simulator {

	inline constexpr int s_bark_sides = 6;
	inline constexpr std::size_t s_crowns_per_tree = 6;
	inline constexpr std::size_t s_near_canopy_cards = 16, s_far_canopy_cards = 7;

	/** @brief One bark tube per crown and one for the trunk. */
	struct TreeBark {
		static constexpr auto s_tube_vertices = 2 * s_bark_sides * 6 + 2 * (s_bark_sides - 2) * 3;
		static constexpr auto s_vertices = (1 + s_crowns_per_tree) * s_tube_vertices;
		float positions[s_vertices][3];
		float colors[s_vertices][4];
	};

	template <std::size_t CardsPerCrown> struct TreeCanopy {
		static constexpr auto s_vertices = s_crowns_per_tree * CardsPerCrown * 6;
		float positions[s_vertices][3];
		float normals[s_vertices][3];
		float uv[s_vertices][2];
		float colors[s_vertices][4];
	};

	struct TreeMeshes {
		TreeBark bark;
		TreeCanopy<s_near_canopy_cards> near;
		TreeCanopy<s_far_canopy_cards> far;
	};

	/** @brief Shares a small library of immutable tree silhouettes across streamed chunks. */
	struct ForestAssets {
		std::array<TreeMeshes, 4> variants;
		fyuu_engine::MaterialDescriptor near_material;
		fyuu_engine::MaterialDescriptor far_material;
	};

	struct MeadowTree {
		fyuu_engine::PlacedStaticGeometry bark;
		fyuu_engine::PlacedStaticGeometry near_canopy;
		fyuu_engine::PlacedStaticGeometry far_canopy;
		fyuu_engine::RigidBody body;
	};

	/** @brief A streamed blade patch shares the chunk's height texture with its neighbors. */
	struct GrassPatch {
		fyuu_engine::PlacedStaticGeometry geometry;
		float minimum_height;
		float maximum_height;
	};

	inline constexpr int s_grass_patch_edge = 8;
	inline constexpr int s_patches_per_edge = s_chunk_size / s_grass_patch_edge;
	using GrassTile = std::array<GrassPatch, s_patches_per_edge * s_patches_per_edge>;

	/** @brief Gives each resident tile ownership of its visuals and collision shapes. */
	struct MeadowTile {
		std::optional<ChunkCoordinate> coordinate;
		TerrainChunk terrain;
		std::vector<MeadowTree> trees;
		std::optional<GrassTile> grass;
		std::optional<std::pair<fyuu_engine::PlacedStaticGeometry, fyuu_engine::RigidBody>> windmill;
	};

	/** @brief Streams a fixed window of tiles across the seeded world. */
	export class Meadow {
		static constexpr int s_terrain_radius = 2;
		static constexpr int s_grass_radius = 1;
		static constexpr int s_window_width = 2 * s_terrain_radius + 1;

		std::uint32_t m_seed;
		fyuu_engine::MaterialDescriptor m_ground;
		fyuu_engine::MaterialDescriptor m_grass;
		ForestAssets m_forest;
		std::array<MeadowTile, s_window_width * s_window_width> m_tiles;
		std::optional<ChunkCoordinate> m_center;

	public:
		Meadow(fyuu_rhi::Backend backend, std::uint32_t seed);
		/** @brief Recycles outgoing slots and creates only the tiles entering the resident window. */
		void Stream(
		    fyuu_engine::World& world,
		    TerrainNoise const& noise,
		    ChunkCoordinate origin,
		    ChunkCoordinate center
		);
		/** @brief Retires all local placements before switching the scene origin. */
		void Clear();
		/** @brief Culls patches using the camera that will be submitted for rendering. */
		void CullGrass(fyuu_engine::Camera const& camera, float aspect);
	};

	/** @brief Creates a camera-centered sky whose sun follows the world's directional light. */
	export fyuu_engine::PlacedStaticGeometry CreateSky(fyuu_engine::World& world);
	/** @brief Returns the sun's ray rotation for the given fraction of its daylight orbit. */
	export fyuu_engine::Quaternion SunRotation(float cycle_fraction);

} // namespace walking_simulator
