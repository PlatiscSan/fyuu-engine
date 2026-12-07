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
	using Matrix4 = std::array<float, 16>; /**<
	 * \~english
	 * Row-major matrix applied to column vectors.
	 * \~chinese
	 * 作用于列向量的行主序矩阵。
	 * \~
	 */
	/**
	 * \~english
	 * @brief Preserves an ordered polyline during terrain interpolation; slopes may differ across it.
	 * \~chinese
	 * @brief 地形插值时保留一条有序折线，允许其两侧具有不同坡度。
	 * \~
	 */
	struct TerrainConstraint {
		std::vector<std::uint32_t> point_indices; /**<
		 * \~english
		 * Zero-based indices into Terrain::control_points.
		 * \~chinese
		 * Terrain::control_points 中从零编号的索引。
		 * \~
		 */
	};
	/**
	 * \~english
	 * @brief Defines a constrained cubic terrain surface; unspecified boundary heights are zero.
	 * \~chinese
	 * @brief 定义受约束的三次地形曲面。未指定的边界高度为零。
	 * \~
	 */
	struct Terrain {
		std::vector<Vector3> control_points; /**<
		 * \~english
		 * Local XY coordinates and world-space Z heights.
		 * \~chinese
		 * 局部 XY 坐标及世界空间 Z 高度。
		 * \~
		 */
		std::vector<TerrainConstraint> constraints; /**<
		 * \~english
		 * Non-crossing polylines that interpolation must preserve.
		 * \~chinese
		 * 插值须保留的互不相交的折线。
		 * \~
		 */
		float max_surface_error = 0.01f; /**<
		 * \~english
		 * Positive world-unit vertical deviation allowed when tessellating the cubic surface.
		 * \~chinese
		 * 剖分三次曲面时允许的正垂直偏差，以世界空间单位表示。
		 * \~
		 */
	};
	/**
	 * \~english
	 * @brief Generates a reproducible continuous surface using world-space coordinates.
	 * \~chinese
	 * @brief 根据世界空间坐标生成可复现的连续曲面。
	 * \~
	 */
	struct TerrainGenerationOptions {
		std::uint64_t seed = 0; /**<
		 * \~english
		 * Equal seeds and settings produce matching neighboring boundaries.
		 * \~chinese
		 * 相同种子和设置产生一致的相邻分块边界。
		 * \~
		 */
		float amplitude = 8.0f; /**<
		 * \~english
		 * Nonnegative maximum absolute height.
		 * \~chinese
		 * 非负的最大绝对高度。
		 * \~
		 */
		float wavelength = 64.0f; /**<
		 * \~english
		 * Positive world-space feature length.
		 * \~chinese
		 * 正的世界空间特征长度。
		 * \~
		 */
		float max_surface_error = 0.01f; /**<
		 * \~english
		 * Positive bound on vertical deviation from the generated surface.
		 * \~chinese
		 * 生成曲面的正垂直偏差上限。
		 * \~
		 */
	};
	/**
	 * \~english
	 * @brief Primitive connectivity of an expanded geometry stream.
	 * \~chinese
	 * @brief 展开后的几何数据流的图元连接方式。
	 * \~
	 */
	enum class GeometryTopology { TriangleList, TriangleStrip, TriangleFan };
	/**
	 * \~english
	 * @brief Borrows geometry attributes only for the duration of placement creation.
	 * @note Positions, normals and tangents are expressed in model space.
	 * Missing normals are generated on the GPU; only static geometry reads them back for persistent caching.
	 * \~chinese
	 * @brief 仅在创建放置对象期间借用几何属性。
	 * @note 位置、法线和切线使用模型空间。GPU 会生成缺失的法线。只有静态几何会回读法线以持久缓存。
	 * \~
	 */
	struct Geometry {
		std::span<float const[3]> model_positions;
		std::span<float const[3]> model_normals;
		GeometryTopology topology = GeometryTopology::TriangleList;
		std::span<float const[2]> uv;
		std::span<float const[4]> colors;
		std::span<float const[3]> model_tangents;
		std::span<float const> bitangent_signs;
		/**
		 * \~english
		 * @brief Validates topology, stream shape, finite values and tangent-space constraints.
		 * \~chinese
		 * @brief 校验拓扑、数据流结构、有限数值和切线空间约束。
		 * \~
		 */
		void Validate(bool indexed = false) const;
	};
	/**
	 * \~english
	 * @brief Attribute selected for a dynamic vertex-stream update; widths follow Geometry's fields.
	 * \~chinese
	 * @brief 选择要更新的动态顶点流属性，分量数与 Geometry 字段一致。
	 * \~
	 */
	enum class GeometryAttribute { Position, Normal, UV, Color, Tangent, BitangentSign };
	/**
	 * \~english
	 * @brief Initial dynamic streams and optional indices with fixed allocation limits.
	 * @note Zero vertex_capacity selects the initial vertex count. Zero index_capacity creates non-indexed geometry.
	 * \~chinese
	 * @brief 包含初始动态顶点流和可选索引，分配上限固定。
	 * @note vertex_capacity 为零时使用初始顶点数。index_capacity 为零时创建无索引几何。
	 * \~
	 */
	struct DynamicGeometryDescriptor {
		Geometry geometry;
		std::span<std::uint32_t const> indices;
		std::size_t vertex_capacity = 0;
		std::size_t index_capacity = 0;
	};
	/**
	 * \~english
	 * @brief World-space translation, unit quaternion and local-axis scale.
	 * \~chinese
	 * @brief 世界空间平移、单位四元数和局部轴缩放。
	 * \~
	 */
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
	/**
	 * \~english
	 * @brief Camera pose and one active projection model.
	 * \~chinese
	 * @brief 相机位姿及当前投影模型。
	 * \~
	 */
	struct Camera {
		Vector3 position{};
		Quaternion rotation{0, 0, 0, 1};
		CameraProjection projection;
	};
	/**
	 * \~english
	 * @brief Emits parallel rays along the placed light's local +Z axis.
	 * \~chinese
	 * @brief 沿放置光源的局部 +Z 轴发射平行光线。
	 * \~
	 */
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
	/**
	 * \~english
	 * @brief Linear RGB color and typed light emission parameters.
	 * \~chinese
	 * @brief 线性 RGB 颜色和类型化发光参数。
	 * \~
	 */
	struct LightSource {
		Vector3 color{1, 1, 1};
		std::variant<DirectionalEmission, PointEmission, SpotEmission> source;
	};
} // namespace fyuu_engine
