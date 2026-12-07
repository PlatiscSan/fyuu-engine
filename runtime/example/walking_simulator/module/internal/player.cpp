module;
#include <version>
#if !defined(__cpp_lib_modules)
#include <cmath>
#include <cstdint>
#include <array>
#endif
#include <SDL3/SDL.h>
#include <PerlinNoise.hpp>
module walking_simulator:player;
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import :terrain;

namespace walking_simulator {

	/** @brief Host-independent movement intentions in the player's local horizontal frame. */
	struct WalkingInput {
		float forward = 0;
		float sideways = 0;
		bool hurry = false;
	};

	/** @brief SDL touch gesture state shared by mobile and desktop touchscreens. */
	struct TouchControls {
		SDL_FingerID movement_finger = 0;
		SDL_FingerID look_finger = 0;
		bool moving = false;
		bool looking = false;
		std::array<float, 2> origin{};
		WalkingInput walking;
	};

	/** @brief Owns the player's rigid body, camera and first-person input state. */
	struct Walker {
		fyuu_engine::RigidBody body;
		fyuu_engine::PlacedCamera camera;
		fyuu_engine::Vector3 position;
		float yaw = 0;
		float pitch = 0;
		bool captured = false;
		float walked = 0;
		TouchControls touch{};
	};

	/** @brief Creates the player capsule and a Z-up first-person camera in the same World. */
	Walker CreateWalker(fyuu_engine::World& world, siv::BasicPerlinNoise<float> const& perlin) {
		/** @brief Camera local +Y becomes world +Z; local forward +Z faces world -Y. */
		std::array<float, 3> position{
		    3.5f,
		    12,
		    TerrainHeight(perlin, 3.5f, 12) + 1.7f
		};
		auto camera = world.PlaceCamera(
		    fyuu_engine::Camera{
		        position,
		        {.70710678f, 0, 0, .70710678f},
		        fyuu_engine::PerspectiveProjection{1.1f, .08f, 180}
		    }
		);
		camera.Activate();
		fyuu_engine::RigidBodyDescriptor player_descriptor;
		player_descriptor.shape = fyuu_engine::PhysicsCapsule{.3f, .6f};
		player_descriptor.position = {
		    position[0],
		    position[1],
		    TerrainHeight(perlin, position[0], position[1]) + .95f
		};
		player_descriptor.mass = 75;
		player_descriptor.friction = 0;
		player_descriptor.lock_rotation = true;
		return Walker{
		    .body = world.CreateRigidBody(player_descriptor),
		    .camera = std::move(camera),
		    .position = position,
		    .pitch = .14f
		};
	}

	/** @brief Converts SDL finger gestures into walking intentions and camera look angles. */
	void ProcessTouch(Walker& walker, SDL_TouchFingerEvent const& event) {
		auto& touch = walker.touch;
		if (event.type == SDL_EVENT_FINGER_DOWN) {
			if (event.x < .5f && !touch.moving) {
				touch.movement_finger = event.fingerID;
				touch.origin = {event.x, event.y};
				touch.moving = true;
			} else if (!touch.looking) {
				touch.look_finger = event.fingerID;
				touch.looking = true;
			}
		} else if (event.type == SDL_EVENT_FINGER_MOTION) {
			if (touch.moving && event.fingerID == touch.movement_finger) {
				touch.walking.sideways =
				    std::clamp((event.x - touch.origin[0]) / .12f, -1.0f, 1.0f);
				touch.walking.forward = std::clamp((touch.origin[1] - event.y) / .12f, -1.0f, 1.0f);
			} else if (touch.looking && event.fingerID == touch.look_finger) {
				walker.yaw = std::remainder(walker.yaw + event.dx * 3.5f, 6.2831853f);
				walker.pitch = std::clamp(walker.pitch + event.dy * 3.5f, -1.4f, 1.4f);
			}
		} else {
			if (touch.moving && event.fingerID == touch.movement_finger) {
				touch.moving = false;
				touch.walking = {};
			}
			if (touch.looking && event.fingerID == touch.look_finger) {
				touch.looking = false;
			}
		}
	}

	/** @brief Samples desktop walking controls while preserving automated smoke-run behavior. */
	WalkingInput ReadWalkingInput(
	    SDL_Window* window,
	    Walker const& walker,
	    std::uint64_t frame_limit
	) {
		auto const* keys = SDL_GetKeyboardState(nullptr);
		float forward = static_cast<float>(keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) -
		    static_cast<float>(keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]);
		float sideways = static_cast<float>(keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) -
		    static_cast<float>(keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]);
		forward += walker.touch.walking.forward;
		sideways += walker.touch.walking.sideways;
		if (frame_limit != 0) {
			/** @brief Automated runs walk forward so smoke testing also exercises camera updates. */
			forward = 1;
		}
		if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) && frame_limit == 0) {
			forward = sideways = 0;
		}
		return {forward, sideways, keys[SDL_SCANCODE_LSHIFT]};
	}

	/** @brief Submits walking velocity and updates the camera from completed physics snapshots. */
	void UpdateWalker(Walker& walker, WalkingInput const& input) {
		float forward = input.forward, sideways = input.sideways;
		float length = std::max(1.0f, std::hypot(forward, sideways));
		float speed = input.hurry ? 5.0f : 2.5f;
		/** @brief Preserve gravity's vertical velocity while issuing horizontal movement to the fixed-step worker. */
		auto velocity = walker.body.GetLinearVelocity();
		velocity[0] =
		    speed / length * (std::sin(walker.yaw) * forward + std::cos(walker.yaw) * sideways);
		velocity[1] =
		    speed / length * (-std::cos(walker.yaw) * forward + std::sin(walker.yaw) * sideways);
		walker.body.SetLinearVelocity(velocity);
		auto physical_position = walker.body.GetTransform().position;
		walker.walked += std::hypot(
		    physical_position[0] - walker.position[0],
		    physical_position[1] - walker.position[1]
		);
		walker.position = {physical_position[0], physical_position[1], physical_position[2] + .8f};
		/** @brief Compose world-Z yaw with the camera's local-X pitch; quaternion fields are XYZW. */
		float half_tilt = (.5f * 3.14159265f + walker.pitch) * .5f;
		std::array<float, 4> rotation{
		    std::sin(half_tilt) * std::cos(walker.yaw * .5f),
		    std::sin(half_tilt) * std::sin(walker.yaw * .5f),
		    std::cos(half_tilt) * std::sin(walker.yaw * .5f),
		    std::cos(half_tilt) * std::cos(walker.yaw * .5f)
		};
		walker.camera.SetPosition(walker.position);
		walker.camera.SetRotation(rotation);
	}

} // namespace walking_simulator
