module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cstddef>
#include <random>
#include <cmath>
#include <array>
#include <numbers>
#endif
#include <PerlinNoise.hpp>
module walking_simulator:forest;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import :environment;
import :terrain;

namespace walking_simulator {

	/** @brief Keeps the bark, two canopy detail levels and collision body for one tree. */
	struct MeadowTree {
		fyuu_engine::PlacedStaticGeometry bark;
		fyuu_engine::PlacedStaticGeometry near_canopy;
		fyuu_engine::PlacedStaticGeometry far_canopy;
		fyuu_engine::RigidBody body;
	};

	using Forest = std::array<MeadowTree, 32>;

	/** @brief Keeps branch tips and both canopy detail levels on the same seeded tree shape. */
	struct TreeShape {
		struct Crown {
			fyuu_engine::Vector3 center;
			float radius;
			float height_ratio;
			float phase;
		};
		fyuu_engine::Vector3 elbow;
		fyuu_engine::Vector3 fork;
		std::array<Crown, 6> crowns;
		fyuu_engine::Vector3 leaf_color;
	};

	/** @brief Maps the engine's high 24 bits to a repeatable value in [0, 1). */
	float TreeRandom(std::mt19937& random) {
		return float(random() >> 8) * (1.0f / 16777216.0f);
	}

	/** @brief Varies proportions, lean, fork spacing and foliage within four recognizable silhouettes. */
	TreeShape CreateTreeShape(std::mt19937& random, std::size_t variant) {
		struct Profile {
			float height;
			float spread;
			float crown_height;
			fyuu_engine::Vector3 color;
		};
		static constexpr std::array s_profiles{
		    Profile{3.62f, 1.38f, .55f, {.23f, .46f, .095f}},
		    Profile{4.55f, .88f, .88f, {.17f, .40f, .13f}},
		    Profile{3.29f, 1.65f, .52f, {.36f, .43f, .082f}},
		    Profile{3.95f, 1.22f, .70f, {.26f, .49f, .075f}}
		};
		auto const& profile = s_profiles[variant];
		auto const lean = std::lerp(-.55f, .55f, TreeRandom(random));
		TreeShape shape;
		shape.elbow =
		    {-.45f * lean, std::lerp(-.19f, .19f, TreeRandom(random)), profile.height * .31f};
		shape.fork = {lean, std::lerp(-.32f, .32f, TreeRandom(random)), profile.height * .65f};
		shape.leaf_color = profile.color;
		for (std::size_t i = 0; i < shape.crowns.size(); ++i) {
			auto const angle = 2.399963f * float(i) + std::lerp(-.48f, .48f, TreeRandom(random));
			auto const reach =
			    i == 0 ? .18f : profile.spread * std::lerp(.64f, 1.16f, TreeRandom(random));
			auto const altitude = i == 0 ? 1.0f : std::lerp(.70f, .94f, TreeRandom(random));
			shape.crowns[i] = {
			    {shape.fork[0] + std::cos(angle) * reach,
				 shape.fork[1] + std::sin(angle) * reach,
				 profile.height * altitude},
			    (i == 0 ? .96f : .71f) * std::lerp(.78f, 1.17f, TreeRandom(random)),
			    profile.crown_height * std::lerp(.86f, 1.14f, TreeRandom(random)),
			    angle
			};
		}
		return shape;
	}

	/** @brief Builds closed branch tubes with a shared cross section at each bend. */
	auto CreateTreeBark(TreeShape const& shape) {
		using fyuu_engine::Vector3;
		constexpr int sides = 6;
		constexpr auto tube_vertices = 2 * sides * 6 + 2 * (sides - 2) * 3;
		constexpr auto vertices =
		    (1 + std::tuple_size_v<decltype(TreeShape::crowns)>)*tube_vertices;
		struct Bark {
			float positions[vertices][3];
			float colors[vertices][4];
		};
		Bark bark;
		std::size_t vertex = 0;
		auto Triangle = [&](Vector3 const& a, Vector3 const& b, Vector3 const& c, float tint) {
			std::array const color{.49f * tint, .34f * tint, .23f * tint, 1.0f};
			for (auto const& p : {a, b, c}) {
				std::ranges::copy(p, bark.positions[vertex]);
				std::ranges::copy(color, bark.colors[vertex++]);
			}
		};
		auto Branch = [&](std::array<Vector3, 3> const& centers,
		                  std::array<float, 3> const& radii) {
			std::array<std::array<Vector3, sides>, 3> rings;
			for (std::size_t ring = 0; ring < rings.size(); ++ring) {
				auto const& from = centers[ring == 2 ? 1 : 0];
				auto const& to = centers[ring == 0 ? 1 : 2];
				auto const dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
				auto const length = std::hypot(dx, dy, dz);
				auto const x = dx / length, y = dy / length, z = dz / length;
				/** @brief Use the upward tangent to orient the rings without a twist at vertical bends. */
				auto const scale = 1 / (1 + z);
				Vector3 const across{1 - x * x * scale, -x * y * scale, -x};
				Vector3 const up{-x * y * scale, 1 - y * y * scale, -y};
				for (int side = 0; side < sides; ++side) {
					auto const angle = 2 * std::numbers::pi_v<float> * side / sides;
					auto const u = radii[ring] * std::cos(angle), v = radii[ring] * std::sin(angle);
					for (std::size_t axis = 0; axis < across.size(); ++axis) {
						rings[ring][side][axis] =
						    centers[ring][axis] + across[axis] * u + up[axis] * v;
					}
				}
			}
			for (std::size_t ring = 1; ring < rings.size(); ++ring) {
				for (int side = 0; side < sides; ++side) {
					auto const next = (side + 1) % sides;
					auto const& a = rings[ring - 1][side];
					auto const& b = rings[ring - 1][next];
					auto const& c = rings[ring][side];
					auto const& d = rings[ring][next];
					auto const tint = .93f + .06f * float(side % 3);
					Triangle(a, b, c, tint);
					Triangle(b, d, c, tint);
				}
			}
			for (int side = 1; side + 1 < sides; ++side) {
				Triangle(rings.front()[0], rings.front()[side + 1], rings.front()[side], .93f);
				Triangle(rings.back()[0], rings.back()[side], rings.back()[side + 1], 1);
			}
		};
		Branch({Vector3{0, 0, -.08f}, shape.elbow, shape.fork}, {.22f, .16f, .075f});
		for (std::size_t i = 0; i < shape.crowns.size(); ++i) {
			auto const& tip = shape.crowns[i].center;
			Vector3 start{}, fork{};
			for (std::size_t axis = 0; axis < start.size(); ++axis) {
				start[axis] =
				    std::lerp(shape.elbow[axis], shape.fork[axis], .23f + .13f * float(i));
				fork[axis] = std::lerp(start[axis], tip[axis], axis == 2 ? .65f : .47f);
			}
			Branch({start, fork, tip}, {.078f, .061f, .018f});
		}
		return bark;
	}

	/** @brief Distributes leaf-cluster cards over flattened crowns with smoothly varying radial normals. */
	template <std::size_t CardsPerCrown> auto CreateTreeCanopy(TreeShape const& shape) {
		using fyuu_engine::Vector3;
		constexpr auto vertices =
		    std::tuple_size_v<decltype(TreeShape::crowns)> * CardsPerCrown * 6;
		struct Canopy {
			float positions[vertices][3];
			float normals[vertices][3];
			float uv[vertices][2];
			float colors[vertices][4];
		};
		Canopy canopy;
		std::size_t vertex = 0;
		for (auto const& crown : shape.crowns) {
			auto const& center = crown.center;
			auto const spread = crown.radius;
			for (std::size_t card = 0; card < CardsPerCrown; ++card) {
				auto const azimuth = 2.399963f * float(card) + crown.phase;
				auto const height = 1 - 2 * (float(card) + .5f) / float(CardsPerCrown);
				auto const horizontal = std::sqrt(1 - height * height);
				float const dx = std::cos(azimuth), dy = std::sin(azimuth);
				Vector3 const origin{
				    center[0] + spread * dx * horizontal,
				    center[1] + spread * dy * horizontal,
				    center[2] + crown.height_ratio * spread * height
				};
				Vector3 const right{-dy, dx, 0};
				auto const tilt = .54f * std::sin(azimuth * 2.4f);
				Vector3 const up{dx * tilt, dy * tilt, std::sqrt(1 - tilt * tilt)};
				float const half_width =
				    (CardsPerCrown < 10 ? .65f : .44f) + .10f * float(card % 3) / 2;
				float const tint = .91f + .16f * height + .06f * std::sin(azimuth * 3.7f);
				std::array const color{
				    shape.leaf_color[0] * tint,
				    shape.leaf_color[1] * tint,
				    shape.leaf_color[2] * tint,
				    1.0f
				};
				for (
				    auto uv : std::array<std::array<float, 2>, 6>{
				        {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}
				    }
				) {
					auto const u = (uv[0] * 2 - 1) * half_width;
					auto const v = (uv[1] * 2 - 1) * half_width * .76f;
					for (int axis = 0; axis < 3; ++axis) {
						canopy.positions[vertex][axis] =
						    origin[axis] + right[axis] * u + up[axis] * v;
					}
					auto const& p = canopy.positions[vertex];
					Vector3 normal{
					    p[0] - center[0] + .16f * p[0],
					    p[1] - center[1] + .16f * p[1],
					    (p[2] - center[2]) * 1.7f + .28f
					};
					auto const length = std::hypot(normal[0], normal[1], normal[2]);
					for (int axis = 0; axis < 3; ++axis) {
						canopy.normals[vertex][axis] = normal[axis] / length;
					}
					std::ranges::copy(uv, canopy.uv[vertex]);
					std::ranges::copy(color, canopy.colors[vertex++]);
				}
			}
		}
		return canopy;
	}

	/** @brief Places a shared branch mesh and two shared canopy meshes across the meadow. */
	Forest CreateForest(
	    fyuu_engine::World& world,
	    siv::BasicPerlinNoise<float> const& perlin,
	    std::uint32_t seed
	) {
		std::mt19937 random{seed};
		struct TreeMeshes {
			decltype(CreateTreeBark(std::declval<TreeShape const&>())) bark;
			decltype(CreateTreeCanopy<16>(std::declval<TreeShape const&>())) near;
			decltype(CreateTreeCanopy<7>(std::declval<TreeShape const&>())) far;
		};
		std::array<TreeMeshes, 4> variants;
		for (std::size_t i = 0; i < variants.size(); ++i) {
			auto const shape = CreateTreeShape(random, i);
			variants[i] =
			    {CreateTreeBark(shape), CreateTreeCanopy<16>(shape), CreateTreeCanopy<7>(shape)};
		}
		auto const near_material = CreateCanopyMaterial(false);
		auto const far_material = CreateCanopyMaterial(true);
		constexpr auto topology = fyuu_engine::GeometryTopology::TriangleList;
		Forest trees;
		std::size_t index = 0;
		for (int y = -3; y <= 3; ++y) {
			for (int x = -3; x <= 3; ++x) {
				if (x == 0 || y == 0 || (x == 1 && y > 0) || (x == -1 && y == -1)) {
					continue;
				}
				auto const cx = x * 8.0f + std::lerp(-2.8f, 2.8f, TreeRandom(random));
				auto const cy = y * 8.0f + std::lerp(-2.6f, 2.6f, TreeRandom(random));
				auto const ground = TerrainHeight(perlin, cx, cy) - .04f;
				auto const scale = std::lerp(.71f, 1.38f, TreeRandom(random));
				auto const half_angle = std::numbers::pi_v<float> * TreeRandom(random);
				auto const& [bark, near, far] = variants[random() % variants.size()];
				fyuu_engine::Transform const transform{
				    {cx, cy, ground},
				    {0, 0, std::sin(half_angle), std::cos(half_angle)},
				    {scale, scale, scale}
				};
				auto& tree = trees[index++];
				tree.bark = world.PlaceStaticGeometry(
				    {bark.positions, {}, topology, {}, bark.colors, {}, {}},
				    transform
				);
				tree.near_canopy = world.PlaceStaticGeometry(
				    {near.positions, near.normals, topology, near.uv, near.colors, {}, {}},
				    transform
				);
				tree.far_canopy = world.PlaceStaticGeometry(
				    {far.positions, far.normals, topology, far.uv, far.colors, {}, {}},
				    transform
				);
				tree.near_canopy.SetMaterial(near_material);
				tree.far_canopy.SetMaterial(far_material);
				fyuu_engine::RigidBodyDescriptor trunk;
				trunk.motion = fyuu_engine::PhysicsMotion::Static;
				trunk.shape = fyuu_engine::PhysicsBox{{.19f * scale, .19f * scale, .75f * scale}};
				trunk.position = {cx, cy, ground + .75f * scale};
				tree.body = world.CreateRigidBody(trunk);
			}
		}
		return trees;
	}

} // namespace walking_simulator
