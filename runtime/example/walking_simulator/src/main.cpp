#include <version>
#include <cstdlib>
#if !defined(__cpp_lib_modules)
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>

#include <algorithm>

#include <string>

#include <cmath>

#include <cstdio>

#include <cstdint>

#include <array>

#include <random>

#include <optional>
#include <string_view>

#include <filesystem>

#include <numbers>

#include <print>
#endif
#include <CLI/CLI.hpp>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_system.h>
#if defined(__APPLE__)
#include <SDL3/SDL_metal.h>
#endif
#include <boost/scope/scope_exit.hpp>
#include <frozen/map.h>
#include <frozen/unordered_map.h>
#include <PerlinNoise.hpp>
#if defined(__cpp_lib_modules)
import std;
#endif
import fyuu_engine;
import walking_simulator;

namespace {

	/** @brief Maps command-line backend names to RHI backends. */
	constexpr frozen::map<std::string_view, fyuu_engine::RenderBackend, 6> s_backends{
	    {"auto", fyuu_engine::RenderBackend::Unknown},
	    {"vulkan", fyuu_engine::RenderBackend::Vulkan},
	    {"opengl", fyuu_engine::RenderBackend::OpenGL},
	    {"d3d12", fyuu_engine::RenderBackend::DirectX12},
	    {"metal", fyuu_engine::RenderBackend::Metal},
	    {"webgpu", fyuu_engine::RenderBackend::WebGPU}
	};

	/** @brief Options for the walking simulator executable. */
	struct Options {
		std::uint32_t seed = std::random_device{}();
		fyuu_engine::RenderBackend backend = fyuu_engine::RenderBackend::Unknown;
		std::uint64_t frame_limit = 0;
		bool vsync = false;
	};

#if defined(__APPLE__)
	/** @brief Gets the presentation layer owned by the SDL Metal view. */
	fyuu_engine::PlatformHandle NativeWindowFromSDL(SDL_MetalView view) {
		auto layer = static_cast<fyuu_engine::PlatformHandle>(SDL_Metal_GetLayer(view));
		if (!layer) {
			throw std::runtime_error{"SDL did not provide a Metal layer"};
		}
		return layer;
	}
#else
	/** @brief Gets the native presentation target for the current SDL video driver. */
	fyuu_engine::PlatformHandle NativeWindowFromSDL(SDL_Window* window) {
		auto const properties = SDL_GetWindowProperties(window);
		if (!properties) {
			throw std::runtime_error{SDL_GetError()};
		}
#if defined(_WIN32)
		auto handle = static_cast<fyuu_engine::PlatformHandle>(
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr)
		);
		if (!handle) {
			throw std::runtime_error{"SDL did not provide a Win32 window handle"};
		}
		return handle;
#elif defined(__ANDROID__)
		auto handle = static_cast<fyuu_engine::PlatformHandle>(
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr)
		);
		if (!handle) {
			throw std::runtime_error{"SDL did not provide an Android native window"};
		}
		return handle;
#elif defined(__linux__)
		if (auto* display = SDL_GetPointerProperty(
		        properties,
		        SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER,
		        nullptr
		    )) {
			auto* surface = SDL_GetPointerProperty(
			    properties,
			    SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER,
			    nullptr
			);
			if (!surface) {
				throw std::runtime_error{"SDL did not provide a Wayland surface"};
			}
			return fyuu_engine::WaylandPlatformHandle{
			    static_cast<decltype(fyuu_engine::WaylandPlatformHandle::display)>(display),
			    static_cast<decltype(fyuu_engine::WaylandPlatformHandle::surface)>(surface)
			};
		}
		auto* display =
		    SDL_GetPointerProperty(properties, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
		auto const handle = SDL_GetNumberProperty(properties, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
		if (!display || !handle) {
			throw std::runtime_error{"SDL did not provide an X11 or Wayland window"};
		}
		return fyuu_engine::X11PlatformHandle{
		    static_cast<decltype(fyuu_engine::X11PlatformHandle::display)>(display),
		    static_cast<decltype(fyuu_engine::X11PlatformHandle::window)>(handle)
		};
#else
#error The walking simulator requires an SDL presentation target supported by RHI.
#endif
	}
#endif

	/** @brief Tracks mouse capture and the fingers assigned to walking and looking. */
	struct Controls {
		std::optional<SDL_FingerID> movement_finger;
		std::optional<SDL_FingerID> look_finger;
		std::array<float, 2> touch_origin{};
		walking_simulator::WalkingInput input;
		bool captured = false;
	};

	/** @brief Applies a look delta while keeping the pitch in the first-person range. */
	void AdjustLook(walking_simulator::WalkingInput& input, float yaw, float pitch) {
		constexpr float max_pitch = 1.4f;
		input.yaw = std::remainder(input.yaw + yaw, 2 * std::numbers::pi_v<float>);
		input.pitch = std::clamp(input.pitch + pitch, -max_pitch, max_pitch);
	}

	/** @brief Keeps the tracked capture state in sync with SDL's relative mouse mode. */
	void SetMouseCapture(SDL_Window* window, Controls& controls, bool captured) {
		if (!SDL_SetWindowRelativeMouseMode(window, captured)) {
			throw std::runtime_error{SDL_GetError()};
		}
		controls.captured = captured;
	}

	bool StopProcessing(SDL_Window*, Controls&, SDL_Event const&) {
		return false;
	}

	/** @brief Releases mouse capture on Escape, or exits if the cursor is already free. */
	bool OnKeyDown(SDL_Window* window, Controls& controls, SDL_Event const& event) {
		if (event.key.key != SDLK_ESCAPE) {
			return true;
		}
		if (!controls.captured) {
			return false;
		}
		SetMouseCapture(window, controls, false);
		return true;
	}

	bool OnMouseButtonDown(SDL_Window* window, Controls& controls, SDL_Event const& event) {
		if (event.button.button == SDL_BUTTON_LEFT && event.button.which != SDL_TOUCH_MOUSEID) {
			SetMouseCapture(window, controls, true);
		}
		return true;
	}

	bool OnMouseMotion(SDL_Window*, Controls& controls, SDL_Event const& event) {
		if (controls.captured && event.motion.which != SDL_TOUCH_MOUSEID) {
			constexpr float mouse_radians_per_pixel = .0025f;
			AdjustLook(
			    controls.input,
			    event.motion.xrel * mouse_radians_per_pixel,
			    event.motion.yrel * mouse_radians_per_pixel
			);
		}
		return true;
	}

	bool OnFingerDown(SDL_Window*, Controls& controls, SDL_Event const& event) {
		auto const& finger = event.tfinger;
		if (finger.x < .5f && !controls.movement_finger) {
			controls.movement_finger = finger.fingerID;
			controls.touch_origin = {finger.x, finger.y};
		} else if (!controls.look_finger) {
			controls.look_finger = finger.fingerID;
		}
		return true;
	}

	bool OnFingerMotion(SDL_Window*, Controls& controls, SDL_Event const& event) {
		auto const& finger = event.tfinger;
		if (controls.movement_finger == finger.fingerID) {
			constexpr float full_stride_drag = .12f;
			controls.input.sideways =
			    std::clamp((finger.x - controls.touch_origin[0]) / full_stride_drag, -1.0f, 1.0f);
			controls.input.forward =
			    std::clamp((controls.touch_origin[1] - finger.y) / full_stride_drag, -1.0f, 1.0f);
		} else if (controls.look_finger == finger.fingerID) {
			constexpr float touch_radians_per_screen = 3.5f;
			AdjustLook(
			    controls.input,
			    finger.dx * touch_radians_per_screen,
			    finger.dy * touch_radians_per_screen
			);
		}
		return true;
	}

	bool OnFingerRelease(SDL_Window*, Controls& controls, SDL_Event const& event) {
		if (controls.movement_finger == event.tfinger.fingerID) {
			controls.movement_finger.reset();
			controls.input.forward = controls.input.sideways = 0;
		}
		if (controls.look_finger == event.tfinger.fingerID) {
			controls.look_finger.reset();
		}
		return true;
	}

	/** @brief Clears held input when the window or application loses focus. */
	bool ResetControls(SDL_Window* window, Controls& controls, SDL_Event const&) {
		SetMouseCapture(window, controls, false);
		controls.movement_finger.reset();
		controls.look_finger.reset();
		controls.input.forward = controls.input.sideways = 0;
		return true;
	}

	using EventHandler = bool (*)(SDL_Window*, Controls&, SDL_Event const&);
	constexpr auto s_event_handlers = frozen::make_unordered_map<Uint32, EventHandler>(
	    {{SDL_EVENT_QUIT, StopProcessing},
		 {SDL_EVENT_WINDOW_CLOSE_REQUESTED, StopProcessing},
		 {SDL_EVENT_KEY_DOWN, OnKeyDown},
		 {SDL_EVENT_MOUSE_BUTTON_DOWN, OnMouseButtonDown},
		 {SDL_EVENT_MOUSE_MOTION, OnMouseMotion},
		 {SDL_EVENT_FINGER_DOWN, OnFingerDown},
		 {SDL_EVENT_FINGER_MOTION, OnFingerMotion},
		 {SDL_EVENT_FINGER_UP, OnFingerRelease},
		 {SDL_EVENT_FINGER_CANCELED, OnFingerRelease},
		 {SDL_EVENT_WINDOW_FOCUS_LOST, ResetControls},
		 {SDL_EVENT_WILL_ENTER_BACKGROUND, ResetControls}}
	);

	/** @brief Polls window events and accumulates controls for the next frame. */
	bool ProcessEvents(SDL_Window* window, Controls& controls) {
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			auto const handler = s_event_handlers.find(event.type);
			if (handler != s_event_handlers.end() && !handler->second(window, controls, event)) {
				return false;
			}
		}
		return true;
	}

	/** @brief Combines keyboard and touch movement for the next simulation update. */
	walking_simulator::WalkingInput ReadInput(
	    SDL_Window* window,
	    Controls const& controls,
	    bool auto_walk
	) {
		auto const* keys = SDL_GetKeyboardState(nullptr);
		auto input = controls.input;
		input.forward += static_cast<float>(keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) -
		    static_cast<float>(keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]);
		input.sideways += static_cast<float>(keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) -
		    static_cast<float>(keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]);
		input.hurry = keys[SDL_SCANCODE_LSHIFT];
		if (auto_walk) {
			input.forward = 1;
		} else if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS)) {
			input.forward = input.sideways = 0;
		}
		return input;
	}

} // namespace

/** @brief Runs the walking simulator and reports failures through the process exit status. */
int main(int argc, char** argv) {
	CLI::App arguments{"Walking Simulator"};
	Options options;
	arguments.add_flag("--vsync", options.vsync, "Enable vertical sync");
	arguments.add_option("--frames", options.frame_limit, "Exit after this many frames");
	arguments.add_option("--seed", options.seed, "Terrain seed (uint32); omitted selects a random seed");
	arguments.add_option_function<std::string>(
	    "--backend",
	    [&options](std::string_view name) {
		    auto selected = s_backends.find(CLI::ignore_case(std::string{name}));
		    if (selected == s_backends.end()) {
			    throw CLI::ValidationError{
			        "--backend",
			        "Expected auto, vulkan, opengl, d3d12, metal or webgpu"
			    };
		    }
		    options.backend = selected->second;
	    },
	    "Rendering backend: auto, vulkan, opengl, d3d12, metal, webgpu"
	);
	CLI11_PARSE(arguments, argc, argv);
	try {
		std::println("Terrain seed={}", options.seed);
		if (!SDL_Init(SDL_INIT_VIDEO)) {
			throw std::runtime_error{SDL_GetError()};
		}
		boost::scope::scope_exit QuitSDL{[]() noexcept {
			SDL_Quit();
		}};
		SDL_WindowFlags window_flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__APPLE__)
		window_flags |= SDL_WINDOW_METAL;
#endif
		constexpr int initial_width = 960, initial_height = 640;
		std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{
		    SDL_CreateWindow(
		        "Walking Simulator | WASD: walk | Shift: hurry | Click: look | Esc: release / exit",
		        initial_width,
		        initial_height,
		        window_flags
		    ),
		    &SDL_DestroyWindow
		};
		if (!window || !SDL_SyncWindow(window.get())) {
			throw std::runtime_error{SDL_GetError()};
		}
#if defined(__APPLE__)
		std::unique_ptr<void, decltype(&SDL_Metal_DestroyView)> metal_view{
		    SDL_Metal_CreateView(window.get()),
		    &SDL_Metal_DestroyView
		};
		if (!metal_view) {
			throw std::runtime_error{SDL_GetError()};
		}
		auto const native_window = NativeWindowFromSDL(metal_view.get());
#else
		auto const native_window = NativeWindowFromSDL(window.get());
#endif
		int width = 0, height = 0;
		if (!SDL_GetWindowSizeInPixels(window.get(), &width, &height) || width <= 0 ||
		    height <= 0) {
			throw std::runtime_error{"SDL window has no drawable pixel extent"};
		}
#if defined(__ANDROID__)
		auto const* cache_path = SDL_GetAndroidCachePath();
		auto const* storage_path = SDL_GetAndroidInternalStoragePath();
		if (!cache_path || !*cache_path || !storage_path || !*storage_path) {
			throw std::runtime_error{SDL_GetError()};
		}
		auto const log_directory = std::filesystem::path{storage_path} / "log";
#else
		std::filesystem::path const log_directory{"log"};
#endif
		std::array const log_channels{
		    fyuu_engine::LogChannelOptions{fyuu_engine::LogSource::Log, log_directory / "Log.log"},
		    fyuu_engine::LogChannelOptions{
		        fyuu_engine::LogSource::Runtime,
		        log_directory / "Runtime.log"
		    },
		    fyuu_engine::LogChannelOptions{fyuu_engine::LogSource::RHI, log_directory / "RHI.log"}
		};
		fyuu_engine::LogOptions logging{
		    {fyuu_engine::ConfigurationType::Log, nullptr},
		    log_channels
		};
		fyuu_engine::RuntimeDescriptor engine_descriptor;
		engine_descriptor.application_name = "Walking Simulator";
		engine_descriptor.subsystems =
		    fyuu_engine::Subsystem::Log | fyuu_engine::Subsystem::Physics;
		engine_descriptor.next = &logging;
#if defined(__ANDROID__)
		engine_descriptor.cache_root = cache_path;
#endif
		Controls controls;
		fyuu_engine::host::Application host(
		    window,
		    [&window, &controls]() {
			    return ProcessEvents(window.get(), controls);
		    },
		    engine_descriptor
		);
		auto& runtime = host.GetRuntime();
		auto renderer = runtime.CreateRenderer(options.backend);
		fyuu_engine::Vector3 const gravity{0, 0, -9.81f};
		auto world = runtime.CreateWorld(
		    gravity,
		    fyuu_engine::Environment{fyuu_engine::HemisphereEnvironment{
		        .sky_radiance = {.53f, .65f, .82f},
		        .ground_radiance = {.47f, .40f, .29f}
		    }},
		    walking_simulator::s_chunk_size
		);
		constexpr fyuu_engine::LightSource sunlight{
		    .color = {1.0f, .88f, .72f}, .source = fyuu_engine::DirectionalEmission{1.25f}
		};
		auto sun = world.PlaceLight(sunlight);
		auto sky = walking_simulator::CreateSky(world);
		walking_simulator::TerrainNoise const terrain_noise(options.seed);
		walking_simulator::ChunkCoordinate origin{};
		walking_simulator::Meadow meadow(renderer.GetBackend(), options.seed);
		auto walker = walking_simulator::CreateWalker(world, terrain_noise);
		constexpr std::uint32_t frame_slots = 2;
		fyuu_engine::RenderOutputDescriptor descriptor{
		    .width = static_cast<std::uint32_t>(width),
		    .height = static_cast<std::uint32_t>(height),
		    .window = native_window,
		    .frames_in_flight = frame_slots,
		    .vertical_sync = options.vsync,
		    .clear = {.58f, .70f, .79f, 1}
		};
		auto output = renderer.CreateOutput(descriptor);
		meadow.Stream(world, terrain_noise, origin, origin);
		std::array<fyuu_engine::RenderOperation, frame_slots> pending;
		std::uint64_t submitted = 0, completed = 0;
		constexpr std::uint64_t sun_cycle_ms = 120 * SDL_MS_PER_SECOND;
		auto const sun_started_at = SDL_GetTicks();
		while (!host.StopRequested() || completed != submitted) {
			bool const running = host.PumpEvents();
			while (completed != submitted) {
				auto& oldest = pending[completed % frame_slots];
				if (!oldest.await_ready()) {
					break;
				}
				if (oldest.await_resume().rendered_views != 1) {
					throw std::runtime_error{"The game frame did not render its camera"};
				}
				oldest = {};
				++completed;
			}
			bool const frames_pending = completed != submitted;
			if (!running || submitted - completed == frame_slots) {
				if (frames_pending) {
					SDL_Delay(1);
				}
				continue;
			}
			if (!SDL_GetWindowSizeInPixels(window.get(), &width, &height)) {
				throw std::runtime_error{SDL_GetError()};
			}
			if (width <= 0 || height <= 0 ||
			    (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_MINIMIZED)) {
				walker.body.SetLinearVelocity(
				    fyuu_engine::Vector3{0, 0, walker.body.GetLinearVelocity()[2]}
				);
				SDL_Delay(10);
				continue;
			}
			auto const output_width = static_cast<std::uint32_t>(width);
			auto const output_height = static_cast<std::uint32_t>(height);
			if (descriptor.width != output_width || descriptor.height != output_height) {
				if (frames_pending) {
					SDL_Delay(1);
					continue;
				}
				descriptor.width = output_width;
				descriptor.height = output_height;
				output = renderer.CreateOutput(descriptor);
			}

			walking_simulator::UpdateWalker(
			    walker,
			    ReadInput(window.get(), controls, options.frame_limit != 0)
			);
			auto const local_chunk = walking_simulator::ChunkAt(walker.position);
			constexpr int recenter_distance = 3;
			if (std::abs(local_chunk[0]) >= recenter_distance ||
			    std::abs(local_chunk[1]) >= recenter_distance) {
				if (frames_pending) {
					SDL_Delay(1);
					continue;
				}
				origin[0] += local_chunk[0];
				origin[1] += local_chunk[1];
				auto scene = runtime.CreateWorld(
				    gravity,
				    world.GetEnvironment(),
				    walking_simulator::s_chunk_size
				);
				meadow.Clear();
				meadow.Stream(scene, terrain_noise, origin, origin);
				walking_simulator::MoveWalker(
				    walker,
				    scene,
				    walking_simulator::LocalChunkCenter(local_chunk, {})
				);
				sun = scene.PlaceLight(sunlight);
				sky = walking_simulator::CreateSky(scene);
				world = std::move(scene);
			} else {
				meadow.Stream(
				    world,
				    terrain_noise,
				    origin,
				    {origin[0] + local_chunk[0], origin[1] + local_chunk[1]}
				);
			}
			auto const sun_elapsed = (SDL_GetTicks() - sun_started_at) % sun_cycle_ms;
			sun.SetRotation(walking_simulator::SunRotation(float(sun_elapsed) / float(sun_cycle_ms)));
			sky.SetPosition(walker.position);
			meadow.CullGrass(walker.camera.GetCamera(), float(width) / float(height));
			std::array views{fyuu_engine::RenderView{
			    .camera_id = walker.camera.GetID(),
			    .output_id = output.get(),
			    .viewport = {0, 0, float(width), float(height)},
			    .readback = {}
			}};
			pending[submitted % frame_slots] = renderer.Render(world, views);
			++submitted;
			if (options.frame_limit != 0 && submitted == options.frame_limit) {
				host.RequestStop();
			}
		}
		std::println("Completed {} walking frames; distance={:.2f}m", completed, walker.walked);
		return EXIT_SUCCESS;
	} catch (std::exception const& error) {
		std::println(stderr, "Error: {}", error.what());
		return EXIT_FAILURE;
	}
}
