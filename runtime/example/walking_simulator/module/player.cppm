module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <utility>

#include <algorithm>

#include <cmath>

#include <array>

#include <numbers>
#endif
#include <PerlinNoise.hpp>
export module walking_simulator:player;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import :terrain;

namespace walking_simulator {

	/** @brief Movement in the player's local frame and absolute look angles in radians. */
	export struct WalkingInput {
		float forward = 0;
		float sideways = 0;
		bool hurry = false;
		float yaw = 0;
		float pitch = .14f;
	};

	/** @brief Owns the player's rigid body, camera and traveled distance. */
	export struct Walker {
		fyuu_engine::RigidBody body;
		fyuu_engine::PlacedCamera camera;
		fyuu_engine::Vector3 position;
		float walked = 0;
	};

	inline constexpr float s_player_eye_height = .8f;

	/** @brief Creates the same player capsule at spawn and after changing the scene origin. */
	fyuu_engine::RigidBody CreateWalkerBody(
	    fyuu_engine::World& world,
	    fyuu_engine::Vector3 const& position,
	    fyuu_engine::Vector3 const& velocity
	) {
		fyuu_engine::RigidBodyDescriptor descriptor;
		descriptor.shape = fyuu_engine::PhysicsCapsule{.3f, .6f};
		descriptor.position = position;
		descriptor.linear_velocity = velocity;
		descriptor.mass = 75;
		descriptor.friction = 0;
		descriptor.lock_rotation = true;
		return world.CreateRigidBody(descriptor);
	}

	/** @brief Creates the player capsule and a Z-up first-person camera in the same World. */
	export Walker CreateWalker(fyuu_engine::World& world, TerrainNoise const& perlin) {
		/** @brief Camera local +Y becomes world +Z; local forward +Z faces world -Y. */
		constexpr float spawn_x = 3.5f, spawn_y = 12;
		float const feet = TerrainHeight(perlin, spawn_x, spawn_y) + .95f;
		fyuu_engine::Vector3 const position{spawn_x, spawn_y, feet + s_player_eye_height};
		auto camera = world.PlaceCamera(
		    fyuu_engine::Camera{
		        position,
		        {.70710678f, 0, 0, .70710678f},
		        fyuu_engine::PerspectiveProjection{1.1f, .08f, 180}
		    }
		);
		camera.Activate();
		return Walker{
		    .body = CreateWalkerBody(world, {spawn_x, spawn_y, feet}, {}),
		    .camera = std::move(camera),
		    .position = position
		};
	}

	/** @brief Moves the player into a new local world while keeping the camera and velocity. */
	export void MoveWalker(
	    Walker& walker, fyuu_engine::World& world, std::array<float, 2> const& origin_shift
	) {
		auto position = walker.body.GetTransform().position;
		auto const velocity = walker.body.GetLinearVelocity();
		position[0] -= origin_shift[0];
		position[1] -= origin_shift[1];
		auto camera = walker.camera.GetCamera();
		camera.position = {position[0], position[1], position[2] + s_player_eye_height};
		walker.body = CreateWalkerBody(world, position, velocity);
		walker.camera = world.PlaceCamera(camera);
		walker.camera.Activate();
		walker.position = camera.position;
	}

	/** @brief Applies walking velocity and refreshes the camera from completed physics snapshots. */
	export void UpdateWalker(Walker& walker, WalkingInput const& input) {
		auto const length = std::max(1.0f, std::hypot(input.forward, input.sideways));
		auto const speed = (input.hurry ? 5.0f : 2.5f) / length;
		auto const sin_yaw = std::sin(input.yaw), cos_yaw = std::cos(input.yaw);
		auto velocity = walker.body.GetLinearVelocity();
		velocity[0] = speed * (sin_yaw * input.forward + cos_yaw * input.sideways);
		velocity[1] = speed * (-cos_yaw * input.forward + sin_yaw * input.sideways);
		walker.body.SetLinearVelocity(velocity);
		auto const position = walker.body.GetTransform().position;
		walker.walked += std::hypot(position[0] - walker.position[0], position[1] - walker.position[1]);
		walker.position = {position[0], position[1], position[2] + s_player_eye_height};
		/// @brief Compose world-Z yaw and camera-local X pitch for the Z-up world.
		auto const half_tilt = (.5f * std::numbers::pi_v<float> + input.pitch) * .5f;
		auto const sin_tilt = std::sin(half_tilt), cos_tilt = std::cos(half_tilt);
		auto const sin_half_yaw = std::sin(input.yaw * .5f), cos_half_yaw = std::cos(input.yaw * .5f);
		walker.camera.SetPosition(walker.position);
		walker.camera.SetRotation(fyuu_engine::Quaternion{
		    sin_tilt * cos_half_yaw, sin_tilt * sin_half_yaw,
		    cos_tilt * sin_half_yaw, cos_tilt * cos_half_yaw
		});
	}

} // namespace walking_simulator
