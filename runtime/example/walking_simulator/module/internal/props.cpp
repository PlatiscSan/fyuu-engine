module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cmath>
#include <array>
#endif
module walking_simulator:props;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import :terrain;

namespace walking_simulator {

	/** @brief Places a timber windmill as a landmark beyond the meadow path. */
	std::pair<fyuu_engine::PlacedStaticGeometry, fyuu_engine::RigidBody> CreateWindmill(
	    fyuu_engine::World& world,
	    siv::BasicPerlinNoise<float> const& perlin
	) {
		using fyuu_engine::Vector3;
		constexpr std::array triangles{0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4,
		                               1, 2, 6, 1, 6, 5, 2, 3, 7, 2, 7, 6, 3, 0, 4, 3, 4, 7};
		constexpr auto capacity = 23 * triangles.size() + 8 * 9;
		float positions[capacity][3];
		float colors[capacity][4];
		std::size_t count = 0;
		auto Box = [&](Vector3 const& center,
		               Vector3 const& half,
		               float angle,
		               std::array<float, 4> const& color) {
			constexpr float signs[][3]{
			    {-1, -1, -1},
			    {1, -1, -1},
			    {1, 1, -1},
			    {-1, 1, -1},
			    {-1, -1, 1},
			    {1, -1, 1},
			    {1, 1, 1},
			    {-1, 1, 1}
			};
			auto const c = std::cos(angle), sn = std::sin(angle);
			for (auto corner : triangles) {
				auto const x = signs[corner][0] * half[0], z = signs[corner][2] * half[2];
				positions[count][0] = center[0] + c * x + sn * z;
				positions[count][1] = center[1] + signs[corner][1] * half[1];
				positions[count][2] = center[2] - sn * x + c * z;
				std::ranges::copy(color, colors[count++]);
			}
		};
		auto Triangle = [&](Vector3 const& a,
		                    Vector3 const& b,
		                    Vector3 const& c,
		                    std::array<float, 4> const& color) {
			for (auto const& point : {a, b, c}) {
				std::ranges::copy(point, positions[count]);
				std::ranges::copy(color, colors[count++]);
			}
		};
		/** @brief Taper the plaster tower below the tiled roof and expose a timber eave. */
		for (int side = 0; side < 8; ++side) {
			auto const a = std::numbers::pi_v<float> * (side - .5f) / 4;
			auto const b = std::numbers::pi_v<float> * (side + .5f) / 4;
			Vector3 const base_a{1.24f * std::sin(a), 1.24f * std::cos(a), 0};
			Vector3 const base_b{1.24f * std::sin(b), 1.24f * std::cos(b), 0};
			Vector3 const top_a{.85f * std::sin(a), .85f * std::cos(a), 4.35f};
			Vector3 const top_b{.85f * std::sin(b), .85f * std::cos(b), 4.35f};
			auto const tone = .93f + .06f * float(side % 3);
			Triangle(base_a, top_b, base_b, {.93f * tone, .75f * tone, .54f * tone, 1});
			Triangle(base_a, top_a, top_b, {.93f * tone, .75f * tone, .54f * tone, 1});
			Triangle(
			    {1.10f * std::sin(a), 1.10f * std::cos(a), 4.27f},
			    {0, 0, 5.62f},
			    {1.10f * std::sin(b), 1.10f * std::cos(b), 4.27f},
			    {.74f * tone, .34f * tone, .23f * tone, 1}
			);
		}
		Box({0, 1.12f, .78f}, {.35f, .17f, .78f}, 0, {.48f, .26f, .16f, 1});
		Box({0, .99f, 2.55f}, {.21f, .08f, .29f}, 0, {.27f, .33f, .40f, 1});
		Box({0, 1.37f, 4.55f}, {.30f, .46f, .30f}, 0, {.54f, .32f, .18f, 1});
		for (int blade = 0; blade < 4; ++blade) {
			auto const angle = .30f + blade * std::numbers::pi_v<float> / 2;
			auto const dx = std::sin(angle), dz = std::cos(angle);
			auto Panel = [&](float along,
			                 float across,
			                 float depth,
			                 Vector3 const& half,
			                 std::array<float, 4> const& color) {
				Box({dx * along + dz * across, depth, 4.55f + dz * along - dx * across},
				    half,
				    angle,
				    color);
			};
			Panel(1.75f, -.44f, 1.78f, {.055f, .065f, 1.75f}, {.59f, .38f, .24f, 1});
			Panel(2.23f, .44f, 1.78f, {.055f, .065f, 1.17f}, {.59f, .38f, .24f, 1});
			Panel(2.23f, 0, 1.76f, {.40f, .035f, 1.16f}, {1, .92f, .76f, 1});
			Panel(1.09f, 0, 1.78f, {.47f, .060f, .045f}, {.65f, .43f, .27f, 1});
			Panel(3.40f, 0, 1.78f, {.47f, .060f, .045f}, {.65f, .43f, .27f, 1});
		}
		constexpr float x = -6, y = -10;
		auto const ground = TerrainHeight(perlin, x, y);
		auto mesh = world.PlaceStaticGeometry(
		    fyuu_engine::Geometry{
		        {positions, count},
		        {},
		        fyuu_engine::GeometryTopology::TriangleList,
		        {},
		        {colors, count},
		        {},
		        {}
		    },
		    fyuu_engine::Transform{{x, y, ground}}
		);
		fyuu_engine::RigidBodyDescriptor tower;
		tower.motion = fyuu_engine::PhysicsMotion::Static;
		tower.shape = fyuu_engine::PhysicsBox{{1.18f, 1.07f, 2.25f}};
		tower.position = {x, y, ground + 2.25f};
		return {std::move(mesh), world.CreateRigidBody(tower)};
	}

	/** @brief Creates physical walls at the finite walking area boundaries. */
	std::array<fyuu_engine::RigidBody, 4> CreateBoundaries(fyuu_engine::World& world) {
		std::array<fyuu_engine::RigidBody, 4> colliders;

		for (int side = 0; side < 4; ++side) {
			fyuu_engine::RigidBodyDescriptor boundary;
			boundary.motion = fyuu_engine::PhysicsMotion::Static;
			bool along_x = side < 2;
			float coordinate = side % 2 == 0 ? -45.5f : 45.5f;
			boundary.shape = fyuu_engine::PhysicsBox{
			    along_x ? fyuu_engine::Vector3{.5f, 46, 12} : fyuu_engine::Vector3{46, .5f, 12}
			};
			boundary.position = along_x ? fyuu_engine::Vector3{coordinate, 0, 0} :
			                              fyuu_engine::Vector3{0, coordinate, 0};
			colliders[side] = world.CreateRigidBody(boundary);
		}
		return colliders;
	}

} // namespace walking_simulator
