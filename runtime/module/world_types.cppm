module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>

#include <vector>

#include <cstdint>

#include <array>

#include <variant>

#include <span>
#endif
export module fyuu_engine:world_types;
#if defined(__cpp_lib_modules)
import std;
#endif

export namespace fyuu_engine {
	using Vector3 = std::array<float, 3>;
	using Quaternion = std::array<float, 4>;
	using Matrix4 = std::array<float, 16>; ///< Row-major matrix applied to column vectors.
	/** @brief Preserves an ordered polyline during terrain interpolation; slopes may differ across it. */
	struct TerrainConstraint {
		std::vector<std::uint32_t> point_indices; ///< Zero-based indices into Terrain::control_points.
	};
	/** @brief Defines a constrained cubic terrain surface; unspecified boundary heights are zero. */
	struct Terrain {
		std::vector<Vector3> control_points; ///< Local XY coordinates and world-space Z heights.
		std::vector<TerrainConstraint> constraints; ///< Non-crossing polylines that interpolation must preserve.
		float max_surface_error = 0.01f; ///< Positive world-unit vertical deviation allowed when tessellating the cubic surface.
	};
	/** @brief Generates a reproducible continuous surface using world-space coordinates. */
	struct TerrainGenerationOptions {
		std::uint64_t seed = 0; ///< Equal seeds and settings produce matching neighboring boundaries.
		float amplitude = 8.0f; ///< Nonnegative maximum absolute height.
		float wavelength = 64.0f; ///< Positive world-space feature length.
		float max_surface_error = 0.01f; ///< Positive bound on vertical deviation from the generated surface.
	};
	/** @brief Primitive connectivity of an expanded geometry stream. */
	enum class GeometryTopology { TriangleList, TriangleStrip, TriangleFan };
	/** @brief Borrows geometry attributes only for the duration of placement creation.
	 * @note Positions, normals and tangents are expressed in model space.
	 * Missing normals are generated on the GPU; only static geometry reads them back for persistent caching.
	 */
	struct Geometry {
		std::span<float const[3]> model_positions;
		std::span<float const[3]> model_normals;
		GeometryTopology topology = GeometryTopology::TriangleList;
		std::span<float const[2]> uv;
		std::span<float const[4]> colors;
		std::span<float const[3]> model_tangents;
		std::span<float const> bitangent_signs;
		/** @brief Validates topology, stream shape, finite values and tangent-space constraints. */
		void Validate(bool indexed = false) const;
	};
	/** @brief Attribute selected for a dynamic vertex-stream update; widths follow Geometry's fields. */
	enum class GeometryAttribute { Position, Normal, UV, Color, Tangent, BitangentSign };
	/** @brief Initial dynamic streams and optional indices with fixed allocation limits.
	 * @note Zero vertex_capacity selects the initial vertex count. Zero index_capacity creates non-indexed geometry.
	 */
	struct DynamicGeometryDescriptor {
		Geometry geometry;
		std::span<std::uint32_t const> indices;
		std::size_t vertex_capacity = 0;
		std::size_t index_capacity = 0;
	};
	/** @brief World-space translation, unit quaternion and local-axis scale. */
	struct Transform {
		Vector3 position{};
		Quaternion rotation{0, 0, 0, 1};
		Vector3 scale{1, 1, 1};
	};
	struct PerspectiveProjection {
		float field_of_view = 1;
		float near_plane = 0.1f;
		float far_plane = 1000;
	};
	struct OrthographicProjection {
		float vertical_size = 10;
		float near_plane = 0.1f;
		float far_plane = 1000;
	};
	using CameraProjection =
	    std::variant<std::monostate, PerspectiveProjection, OrthographicProjection>;
	/** @brief Camera pose and one active projection model. */
	struct Camera {
		Vector3 position{};
		Quaternion rotation{0, 0, 0, 1};
		CameraProjection projection;
	};
	/** @brief Emits parallel rays along the placed light's local +Z axis. */
	struct DirectionalEmission {
		float intensity = 1;
	};
	struct PointEmission {
		float intensity = 1;
		float range = 1;
	};
	struct SpotEmission {
		float intensity = 1;
		float range = 1;
		float inner_angle = 0;
		float outer_angle = 0.5f;
	};
	/** @brief Linear RGB color and typed light emission parameters. */
	struct LightSource {
		Vector3 color{1, 1, 1};
		std::variant<DirectionalEmission, PointEmission, SpotEmission> source;
	};
} // namespace fyuu_engine
